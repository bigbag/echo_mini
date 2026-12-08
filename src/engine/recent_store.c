#include "engine/recent_store.h"

#include "core/hash.h"
#include "core/path.h"
#include "core/resident.h"
#include "hal/storage.h"

const char RECENT_STORE_PATH[] = "/.echo/recent.bin";

enum {
    HEADER_BYTES = 16,
    LEGACY_BANK_BYTES = 2048,
    LEGACY_ENTRY_BYTES = PLAYER_PATH_CAPACITY + 4,
    ENTRY_BYTES = 2 * PLAYER_PATH_CAPACITY + 6
};

_Static_assert(HEADER_BYTES + RECENT_CAPACITY * ENTRY_BYTES <= RECENT_BANK_BYTES - 4,
               "Recent entries fit in one bank");

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void write_u32(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; i++) {
        p[i] = (uint8_t)(n >> (8 * i));
    }
}

static size_t folder_length(const char *path)
{
    const char *name = path_name(path);
    return name != path ? (size_t)(name - path - 1) : 0;
}

bool recent_same_folder(const char *left, const char *right)
{
    size_t length = folder_length(left);
    return length == folder_length(right) && __builtin_memcmp(left, right, length) == 0;
}

static bool valid_path(const char *path)
{
    const char *end = __builtin_memchr(path, 0, PLAYER_PATH_CAPACITY);
    return end && end > path + 1 && path[0] == '/' && end[-1] != '/';
}

static bool valid_bank(const uint8_t *bytes, uint32_t size, uint32_t version)
{
    uint32_t count = read_u32(bytes + 12);
    uint32_t stride = version == 1 ? LEGACY_ENTRY_BYTES : ENTRY_BYTES;
    if (__builtin_memcmp(bytes, "ERCT", 4) || read_u32(bytes + 4) != version ||
        count > RECENT_CAPACITY ||
        read_u32(bytes + size - 4) != hash_update(HASH_START, bytes, size - 4)) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        const char *path = (const char *)bytes + HEADER_BYTES + i * stride;
        if (!valid_path(path)) {
            return false;
        }
        if (version == 2 &&
            !__builtin_memchr(path + PLAYER_PATH_CAPACITY, 0, PLAYER_PATH_CAPACITY)) {
            return false;
        }
        for (uint32_t j = 0; j < i; j++) {
            if (recent_same_folder(path, (const char *)bytes + HEADER_BYTES + j * stride)) {
                return false;
            }
        }
    }
    return true;
}

ECHO_STARTUP_CODE void recent_store_load(RecentStore *store)
{
    *store = (RecentStore){0};
    HalFile file;
    if (!hal_file_open(&file, RECENT_STORE_PATH)) {
        return;
    }
    uint8_t bytes[RECENT_BANK_BYTES];
    bool found = false;
    for (uint32_t version = 2; version >= 1 && !found; version--) {
        uint32_t size = version == 2 ? RECENT_BANK_BYTES : LEGACY_BANK_BYTES;
        uint32_t stride = version == 2 ? ENTRY_BYTES : LEGACY_ENTRY_BYTES;
        for (uint8_t bank = 0; bank < 2; bank++) {
            if (!hal_file_read(file, (uint32_t)bank * size, bytes, size) ||
                !valid_bank(bytes, size, version)) {
                continue;
            }
            uint32_t sequence = read_u32(bytes + 8);
            if (found && (int32_t)(sequence - store->sequence) <= 0) {
                continue;
            }
            store->sequence = sequence;
            store->bank = version == 2 ? bank : 0;
            store->count = (uint8_t)read_u32(bytes + 12);
            for (uint8_t i = 0; i < store->count; i++) {
                const uint8_t *entry = bytes + HEADER_BYTES + i * stride;
                RecentEntry *out = &store->entries[i];
                *out = (RecentEntry){0};
                __builtin_memcpy(out->path, entry, PLAYER_PATH_CAPACITY);
                if (version == 2) {
                    __builtin_memcpy(out->source, entry + PLAYER_PATH_CAPACITY,
                                     PLAYER_PATH_CAPACITY);
                    out->position_ms = read_u32(entry + 2 * PLAYER_PATH_CAPACITY);
                    out->entry = (uint16_t)(entry[2 * PLAYER_PATH_CAPACITY + 4] |
                                            entry[2 * PLAYER_PATH_CAPACITY + 5] << 8);
                } else {
                    out->position_ms = read_u32(entry + PLAYER_PATH_CAPACITY);
                }
            }
            found = true;
        }
    }
    hal_file_close(&file);
}

void recent_store_put(RecentStore *store, const PlaybackLocation *location)
{
    if (!valid_path(location->path)) {
        return;
    }
    uint8_t at = 0;
    while (at < store->count && !recent_same_folder(store->entries[at].path, location->path)) {
        at++;
    }
    if (at == 0 && store->count && path_equal(store->entries[0].path, location->path) &&
        path_equal(store->entries[0].source, location->source) &&
        store->entries[0].position_ms == location->position_ms &&
        store->entries[0].entry == location->entry) {
        return;
    }
    if (at == store->count && store->count < RECENT_CAPACITY) {
        store->count++;
    }
    if (at >= RECENT_CAPACITY) {
        at = RECENT_CAPACITY - 1;
    }
    __builtin_memmove(store->entries + 1, store->entries, (size_t)at * sizeof *location);
    store->entries[0] = *location;
    store->dirty = true;
}

static bool save(RecentStore *store, uint32_t now_ms)
{
    uint8_t bytes[RECENT_BANK_BYTES] = {0};
    __builtin_memcpy(bytes, "ERCT", 4);
    write_u32(bytes + 4, 2);
    write_u32(bytes + 8, store->sequence + 1);
    write_u32(bytes + 12, store->count);
    for (uint8_t i = 0; i < store->count; i++) {
        uint8_t *entry = bytes + HEADER_BYTES + i * ENTRY_BYTES;
        const RecentEntry *in = &store->entries[i];
        __builtin_memcpy(entry, in->path, PLAYER_PATH_CAPACITY);
        __builtin_memcpy(entry + PLAYER_PATH_CAPACITY, in->source, PLAYER_PATH_CAPACITY);
        write_u32(entry + 2 * PLAYER_PATH_CAPACITY, in->position_ms);
        entry[2 * PLAYER_PATH_CAPACITY + 4] = (uint8_t)in->entry;
        entry[2 * PLAYER_PATH_CAPACITY + 5] = (uint8_t)(in->entry >> 8);
    }
    write_u32(bytes + RECENT_BANK_BYTES - 4, hash_update(HASH_START, bytes, RECENT_BANK_BYTES - 4));
    uint8_t bank = store->bank ^ 1;
    store->last_attempt_ms = now_ms;
    store->failed = !hal_file_write_at(RECENT_STORE_PATH, (uint32_t)bank * RECENT_BANK_BYTES, bytes,
                                       sizeof bytes);
    if (store->failed) {
        return false;
    }
    store->bank = bank;
    store->sequence++;
    store->last_save_ms = now_ms;
    store->dirty = false;
    return true;
}

static void record(RecentStore *store, PlayerStatus status)
{
    if (!status.has_track || status.state == PLAYER_IDLE || !status.file) {
        store->following = false;
        return;
    }
    if (!store->following || store->track != status.track) {
        PlaybackLocation location = {0};
        __builtin_memcpy(location.path, status.file->path, sizeof location.path);
        if (status.source) {
            __builtin_memcpy(location.source, status.source, sizeof location.source);
        }
        store->base_ms = audio_cd_frames_ms(status.file->range.start_cd_frame);
        location.position_ms = store->base_ms + status.position_ms;
        location.entry = status.entry;
        recent_store_put(store, &location);
        store->following = true;
        store->track = status.track;
    } else if (store->count &&
               store->entries[0].position_ms != store->base_ms + status.position_ms) {
        store->entries[0].position_ms = store->base_ms + status.position_ms;
        store->dirty = true;
    }
}

void recent_store_follow(RecentStore *store, PlayerStatus status, uint32_t now_ms)
{
    record(store, status);
    bool paused = status.state != PLAYER_PLAYING && store->last_state == PLAYER_PLAYING;
    bool due = store->failed ? now_ms - store->last_attempt_ms >= RECENT_RETRY_MS
                             : paused || now_ms - store->last_save_ms >= RECENT_SAVE_INTERVAL_MS;
    if (store->dirty && due) {
        (void)save(store, now_ms);
    }
    store->last_state = status.state;
}

bool recent_store_flush(RecentStore *store, PlayerStatus status, uint32_t now_ms)
{
    record(store, status);
    return !store->dirty || save(store, now_ms);
}
