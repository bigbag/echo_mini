#include "engine/recent_store.h"

#include "core/hash.h"
#include "core/path.h"
#include "core/resident.h"
#include "hal/audio.h"
#include "hal/storage.h"

const char RECENT_STORE_PATH[] = "/.echo/recent.bin";

enum {
    HEADER_BYTES = 16,
    ENTRY_BYTES = PLAYER_PATH_CAPACITY + 4,
    CHECKSUM_OFFSET = RECENT_BANK_BYTES - 4
};

_Static_assert(HEADER_BYTES + RECENT_CAPACITY * ENTRY_BYTES <= CHECKSUM_OFFSET,
               "Recent entries fit in one bank");

static uint32_t read_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

static void write_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned index = 0; index < 4; index++) {
        bytes[index] = (uint8_t)(value >> (8 * index));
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
    size_t length = 0;
    while (length < PLAYER_PATH_CAPACITY && path[length] != '\0') {
        length++;
    }
    return length > 1 && length < PLAYER_PATH_CAPACITY && path[0] == '/' && path[length - 1] != '/';
}

static bool valid_bank(const uint8_t *bytes)
{
    if (__builtin_memcmp(bytes, "ERCT", 4) != 0 || read_u32(bytes + 4) != 1 ||
        read_u32(bytes + 12) > RECENT_CAPACITY ||
        read_u32(bytes + CHECKSUM_OFFSET) != hash_update(HASH_START, bytes, CHECKSUM_OFFSET)) {
        return false;
    }
    for (uint32_t index = 0; index < read_u32(bytes + 12); index++) {
        const char *path = (const char *)bytes + HEADER_BYTES + index * ENTRY_BYTES;
        if (!valid_path(path)) {
            return false;
        }
        for (uint32_t previous = 0; previous < index; previous++) {
            const char *other = (const char *)bytes + HEADER_BYTES + previous * ENTRY_BYTES;
            if (recent_same_folder(path, other)) {
                return false;
            }
        }
    }
    return true;
}

ECHO_STARTUP_CODE void recent_store_load(RecentStore *store, const Library *library)
{
    *store = (RecentStore){.library = library, .bank = 1};
    HalFile file;
    if (!hal_file_open(&file, RECENT_STORE_PATH)) {
        return;
    }
    uint8_t bytes[RECENT_BANK_BYTES];
    bool found = false;
    for (uint8_t bank = 0; bank < 2; bank++) {
        if (!hal_file_read(file, (uint32_t)bank * RECENT_BANK_BYTES, bytes, sizeof bytes) ||
            !valid_bank(bytes)) {
            continue;
        }
        uint32_t sequence = read_u32(bytes + 8);
        uint32_t difference = sequence - store->sequence;
        if (found && (difference == 0 || difference >= UINT32_C(0x80000000))) {
            continue;
        }
        store->count = (uint8_t)read_u32(bytes + 12);
        store->sequence = sequence;
        store->bank = bank;
        for (uint8_t index = 0; index < store->count; index++) {
            const uint8_t *entry = bytes + HEADER_BYTES + index * ENTRY_BYTES;
            __builtin_memcpy(store->entries[index].path, entry, PLAYER_PATH_CAPACITY);
            store->entries[index].position_ms = read_u32(entry + PLAYER_PATH_CAPACITY);
        }
        found = true;
    }
    hal_file_close(&file);
}

void recent_store_put(RecentStore *store, const char *path, uint32_t position_ms)
{
    size_t length = path_length(path);
    if (length < 2 || length >= PLAYER_PATH_CAPACITY || path[0] != '/' || path[length - 1] == '/') {
        return;
    }
    uint8_t at = 0;
    while (at < store->count && !recent_same_folder(store->entries[at].path, path)) {
        at++;
    }
    if (at == 0 && store->count > 0 && path_equal(store->entries[0].path, path) &&
        store->entries[0].position_ms == position_ms) {
        return;
    }
    RecentEntry entry = {.position_ms = position_ms};
    __builtin_memcpy(entry.path, path, length + 1);
    if (at == store->count && store->count < RECENT_CAPACITY) {
        store->count++;
    }
    if (at >= RECENT_CAPACITY) {
        at = RECENT_CAPACITY - 1;
    }
    __builtin_memmove(store->entries + 1, store->entries, (size_t)at * sizeof entry);
    store->entries[0] = entry;
    store->dirty = true;
}

static bool save(RecentStore *store, uint32_t now_ms)
{
    uint8_t bytes[RECENT_BANK_BYTES] = {0};
    __builtin_memcpy(bytes, "ERCT", 4);
    write_u32(bytes + 4, 1);
    write_u32(bytes + 8, store->sequence + 1);
    write_u32(bytes + 12, store->count);
    for (uint8_t index = 0; index < store->count; index++) {
        uint8_t *entry = bytes + HEADER_BYTES + index * ENTRY_BYTES;
        __builtin_memcpy(entry, store->entries[index].path, PLAYER_PATH_CAPACITY);
        write_u32(entry + PLAYER_PATH_CAPACITY, store->entries[index].position_ms);
    }
    write_u32(bytes + CHECKSUM_OFFSET, hash_update(HASH_START, bytes, CHECKSUM_OFFSET));
    uint8_t bank = (uint8_t)(store->bank ^ 1);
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
    if (!status.has_track || status.state == PLAYER_IDLE) {
        store->following = false;
        return;
    }
    if (!store->following || store->track != status.track) {
        LibraryTrack track;
        char path[PLAYER_PATH_CAPACITY] = "/";
        if (!library_read_track(store->library, status.track, &track) ||
            !library_read_string(store->library, track.path, path + 1, sizeof path - 1)) {
            store->following = false;
            return;
        }
        store->base_ms = audio_cd_frames_ms(track.range.start_cd_frame);
        recent_store_put(store, path, store->base_ms + status.position_ms);
        store->following = true;
        store->track = status.track;
    } else if (store->count > 0 &&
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
