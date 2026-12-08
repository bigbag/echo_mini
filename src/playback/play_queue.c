#include "playback/play_queue.h"

#include <stddef.h>
#include <string.h>

#include "core/utf8.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "library/cue_reader.h"
#include "library/playlist_reader.h"
#include "library/sort_key.h"
#include "playback/media_memory.h"

enum {
    SOURCE_FOLDER,
    SOURCE_CUE,
    SOURCE_PLAYLIST
};

static bool read_file(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    hal_audio_service();
    return hal_file_read(*(HalFile *)context, offset, buffer, length);
}

static void copy_text(char *out, size_t capacity, const char *text)
{
    size_t n = strlen(text);
    if (n >= capacity) {
        n = utf8_complete_length(text, capacity - 1);
    }
    memcpy(out, text, n);
    out[n] = 0;
}

static bool parent_path(const char *path, char *out)
{
    if (!path || path[0] != '/' || strlen(path) >= PLAYER_PATH_CAPACITY) {
        return false;
    }
    const char *slash = strrchr(path, '/');
    if (!slash || !slash[1]) {
        return false;
    }
    size_t n = slash == path ? 1 : (size_t)(slash - path);
    memcpy(out, path, n);
    out[n] = 0;
    return true;
}

static bool join_path(const char *folder, const char *name, char *out)
{
    size_t n = strlen(folder), m = strlen(name);
    bool slash = n != 1;
    if (!m || n + slash + m >= PLAYER_PATH_CAPACITY) {
        return false;
    }
    memcpy(out, folder, n);
    if (slash) {
        out[n++] = '/';
    }
    memcpy(out + n, name, m + 1);
    return true;
}

static bool internal_path(const char *path)
{
    return strncmp(path, "/:internal", 10) == 0 && (path[10] == '/' || path[10] == 0);
}

static bool valid_path(const char *path)
{
    if (!path || path[0] != '/' || !path[1] || strlen(path) >= PLAYER_PATH_CAPACITY) {
        return false;
    }
    const char *part = path + 1;
    while (*part) {
        const char *end = part;
        while (*end && *end != '/') {
            if (*end == '\\' || (*end == ':' && !(part == path + 1 && internal_path(path)))) {
                return false;
            }
            end++;
        }
        size_t n = (size_t)(end - part);
        if (!n || (n == 1 && part[0] == '.') || (n == 2 && part[0] == '.' && part[1] == '.')) {
            return false;
        }
        if (!*end) {
            return true;
        }
        part = end + 1;
    }
    return false;
}

static bool resolve(const char *source, const char *reference, bool cue, char *out)
{
    if (!reference[0] || !parent_path(source, out)) {
        return false;
    }
    bool internal = internal_path(source);
    if (reference[0] == '/' || reference[0] == '\\') {
        if (cue) {
            return false;
        }
        if (internal) {
            if (strncmp(reference, "/:internal/", 11) != 0) {
                return false;
            }
            memcpy(out, "/:internal", 11);
            reference += 11;
        } else {
            out[0] = '/';
            out[1] = 0;
            while (*reference == '/' || *reference == '\\') {
                reference++;
            }
        }
    }
    size_t floor = internal ? 10 : 1;
    size_t length = strlen(out);
    const char *part = reference;
    while (*part) {
        while (*part == '/' || *part == '\\') {
            part++;
        }
        const char *end = part;
        while (*end && *end != '/' && *end != '\\') {
            if (*end == ':') {
                return false;
            }
            end++;
        }
        size_t n = (size_t)(end - part);
        if (!n) {
            break;
        }
        if (n == 1 && part[0] == '.') {
            part = end;
            continue;
        }
        if (n == 2 && part[0] == '.' && part[1] == '.') {
            if (length <= floor) {
                return false;
            }
            while (length > floor && out[length - 1] != '/') {
                length--;
            }
            if (length > floor) {
                length--;
            }
        } else {
            if (length + (length != 1) + n >= PLAYER_PATH_CAPACITY) {
                return false;
            }
            if (length != 1) {
                out[length++] = '/';
            }
            memcpy(out + length, part, n);
            length += n;
        }
        out[length] = 0;
        part = end;
    }
    return length > floor && internal_path(out) == internal;
}

typedef struct FolderKey {
    char name[PLAYER_PATH_CAPACITY];
    char title[FILE_TRACK_TEXT_CAPACITY];
    uint32_t modified;
    uint8_t disc, number;
} FolderKey;

enum {
    FOLDER_WINDOW = 4
};

typedef struct QueueCache {
    struct {
        char source[PLAYER_PATH_CAPACITY];
        FolderOrder order;
        uint16_t count, first;
        bool mixed, reverse, valid;
        unsigned used;
        FolderKey rows[FOLDER_WINDOW];
    } folder_page;
    struct {
        PlaylistReader reader;
        char source[PLAYER_PATH_CAPACITY];
        uint32_t size, next;
        bool valid;
    } playlist_resume;
    CueReader cue_reader;
    CueTrack cue_track;
    struct {
        char source[PLAYER_PATH_CAPACITY];
        uint32_t size;
        uint16_t next;
        bool valid;
    } cue_resume;
} QueueCache;

typedef struct MediaLayout {
    uint8_t pixels[MEDIA_MEMORY_PIXELS];
    QueueCache cache;
} MediaLayout;

static union {
    uint64_t alignment;
    uint8_t bytes[MEDIA_MEMORY_WORKSPACE];
    MediaLayout layout;
} media;

_Static_assert(offsetof(MediaLayout, cache) == MEDIA_MEMORY_PIXELS, "pixel boundary");
_Static_assert(sizeof(MediaLayout) <= MEDIA_MEMORY_WORKSPACE, "queue cache exceeds media memory");
_Static_assert(sizeof(((QueueCache *)0)->folder_page) <=
                   sizeof(((MediaDecodeState *)0)->saved_page),
               "folder page backup too small");

#define folder_page (media.layout.cache.folder_page)
#define playlist_resume (media.layout.cache.playlist_resume)
#define cue_reader (media.layout.cache.cue_reader)
#define cue_track (media.layout.cache.cue_track)
#define cue_resume (media.layout.cache.cue_resume)

static bool queue_cache_valid;
static bool image_decoding;

const void *media_memory_pixels(void)
{
    return media.bytes;
}

void *media_memory_decode_begin(MediaDecodeState *state)
{
    if (image_decoding) {
        return NULL;
    }
    state->folder_valid = queue_cache_valid && folder_page.valid;
    if (state->folder_valid) {
        memcpy(state->saved_page, &folder_page, sizeof folder_page);
    }
    image_decoding = true;
    queue_cache_valid = false;
    return media.bytes;
}

void media_memory_decode_end(MediaDecodeState *state)
{
    if (state->folder_valid) {
        memcpy(&folder_page, state->saved_page, sizeof folder_page);
        playlist_resume.valid = false;
        cue_resume.valid = false;
        queue_cache_valid = true;
    }
    image_decoding = false;
}

static bool queue_cache_acquire(void)
{
    if (image_decoding) {
        return false;
    }
    if (!queue_cache_valid) {
        folder_page.valid = false;
        playlist_resume.valid = false;
        cue_resume.valid = false;
        queue_cache_valid = true;
    }
    return true;
}

static uint16_t folder_page_position(unsigned row)
{
    return folder_page.reverse ? (uint16_t)(folder_page.first - row)
                               : (uint16_t)(folder_page.first + row);
}

static bool folder_page_matches(const PlayQueue *queue)
{
    return folder_page.valid && folder_page.count == queue->count &&
           folder_page.order == queue->folder_order && folder_page.mixed == queue->mixed_albums &&
           path_equal(folder_page.source, queue->source);
}

static void folder_key(FolderKey *key, const FileTrack *track)
{
    copy_text(key->name, sizeof key->name, path_name(track->path));
    copy_text(key->title, sizeof key->title, track->title);
    key->modified = track->modified;
    key->disc = track->disc;
    key->number = track->number;
}

static int compare(const PlayQueue *queue, const FolderKey *a, const FolderKey *b)
{
    bool tags = queue->folder_order == FOLDER_ORDER_TAGS ||
                (queue->folder_order == FOLDER_ORDER_AUTO && !queue->mixed_albums);
    if (tags && a->disc != b->disc) {
        return a->disc < b->disc ? -1 : 1;
    }
    if (tags && a->number != b->number) {
        return a->number < b->number ? -1 : 1;
    }
    if (queue->folder_order == FOLDER_ORDER_TITLE) {
        int order = sort_key_compare(a->title, b->title);
        if (order) {
            return order;
        }
    }
    if (queue->folder_order == FOLDER_ORDER_NEWEST && a->modified != b->modified) {
        return a->modified > b->modified ? -1 : 1;
    }
    return file_name_compare(a->name, b->name);
}

static bool directory_track(const PlayQueue *queue, const HalDirEntry *entry, FileTrack *track,
                            bool *available)
{
    char path[PLAYER_PATH_CAPACITY];
    if (entry->directory || entry->hidden || entry->name[0] == '.' ||
        !file_track_audio_name(entry->name) || !join_path(queue->source, entry->name, path)) {
        return false;
    }
    bool opened = false;
    if (queue->folder_order == FOLDER_ORDER_NAMES || queue->folder_order == FOLDER_ORDER_NEWEST) {
        *track = (FileTrack){0};
        copy_text(track->path, sizeof track->path, path);
    } else {
        opened = file_track_read(path, track);
    }
    if (available) {
        *available = opened;
    }
    track->modified = entry->modified;
    return true;
}

static bool folder_raw_find(const PlayQueue *queue, const char *anchor, uint16_t wanted,
                            FileTrack *track, uint16_t *position)
{
    HalDir dir;
    HalDirEntry entry;
    if (!hal_dir_open(&dir, queue->source)) {
        return false;
    }
    uint32_t index = 0;
    bool found = false;
    while (hal_dir_next(&dir, &entry)) {
        hal_audio_service();
        char path[PLAYER_PATH_CAPACITY];
        if (entry.directory || entry.hidden || entry.name[0] == '.' ||
            !file_track_audio_name(entry.name) || !join_path(queue->source, entry.name, path)) {
            continue;
        }
        if (index >= UINT16_MAX) {
            break;
        }
        if (anchor ? path_equal(path, anchor) : index == wanted) {
            found = !track || file_track_read(path, track);
            if (found && track) {
                track->modified = entry.modified;
            }
            if (found && position) {
                *position = (uint16_t)index;
            }
            break;
        }
        index++;
    }
    hal_dir_close(&dir);
    return found;
}

static bool folder_scan(PlayQueue *queue, const char *anchor, uint16_t *rank)
{
    HalDir dir;
    HalDirEntry entry;
    FileTrack item;
    FolderKey item_key, selected_key;
    bool found = false, have_album = false;
    char album[FILE_TRACK_TEXT_CAPACITY], artist[FILE_TRACK_TEXT_CAPACITY];
    uint32_t count = 0;
    if (!hal_dir_open(&dir, queue->source)) {
        return false;
    }
    while (hal_dir_next(&dir, &entry)) {
        hal_audio_service();
        bool available;
        if (!directory_track(queue, &entry, &item, &available)) {
            continue;
        }
        if (++count > UINT16_MAX) {
            hal_dir_close(&dir);
            return false;
        }
        if (queue->folder_order == FOLDER_ORDER_AUTO) {
            if (!have_album) {
                copy_text(album, sizeof album, item.album);
                copy_text(artist, sizeof artist, item.album_artist);
                have_album = true;
            } else if (sort_key_compare(album, item.album) ||
                       sort_key_compare(artist, item.album_artist)) {
                queue->mixed_albums = true;
            }
        }
        if (path_equal(item.path, anchor)) {
            if (available) {
                queue->current = item;
                found = true;
            } else if (file_track_read(item.path, &queue->current)) {
                queue->current.modified = item.modified;
                found = true;
            }
            if (found) {
                folder_key(&selected_key, &item);
            }
        }
    }
    hal_dir_close(&dir);
    if (!found || !hal_dir_open(&dir, queue->source)) {
        return false;
    }
    uint32_t before = 0;
    while (hal_dir_next(&dir, &entry)) {
        hal_audio_service();
        if (directory_track(queue, &entry, &item, NULL)) {
            folder_key(&item_key, &item);
            if (compare(queue, &item_key, &selected_key) < 0) {
                before++;
            }
        }
    }
    hal_dir_close(&dir);
    queue->count = (uint16_t)count;
    *rank = (uint16_t)before;
    return true;
}

static bool folder_at(const PlayQueue *queue, uint16_t position, FileTrack *out)
{
    if (position == queue->current_entry) {
        *out = queue->current;
        return true;
    }
    FolderKey pivot, item_key;
    FileTrack item;
    folder_key(&pivot, &queue->current);
    uint16_t pivot_position = queue->current_entry;
    if (folder_page_matches(queue)) {
        for (unsigned i = 0; i < folder_page.used; i++) {
            uint16_t at = folder_page_position(i);
            if (at == position) {
                char path[PLAYER_PATH_CAPACITY];
                if (!join_path(queue->source, folder_page.rows[i].name, path) ||
                    !file_track_read(path, out)) {
                    return false;
                }
                out->modified = folder_page.rows[i].modified;
                return true;
            }
            unsigned distance = at > position ? at - position : position - at;
            unsigned best =
                pivot_position > position ? pivot_position - position : position - pivot_position;
            if (distance < best) {
                pivot = folder_page.rows[i];
                pivot_position = at;
            }
        }
    }
    unsigned distance =
        pivot_position > position ? pivot_position - position : position - pivot_position;
    unsigned last_distance = (unsigned)queue->count - 1u - position;
    bool have_pivot = distance <= position && distance <= last_distance;
    bool reverse = have_pivot ? position < pivot_position : last_distance < position;
    if (!have_pivot) {
        pivot_position = reverse ? (uint16_t)(queue->count - 1) : 0;
    }
    do {
        HalDir dir;
        HalDirEntry entry;
        unsigned used = 0;
        folder_page.valid = false;
        if (!hal_dir_open(&dir, queue->source)) {
            return false;
        }
        while (hal_dir_next(&dir, &entry)) {
            hal_audio_service();
            if (!directory_track(queue, &entry, &item, NULL)) {
                continue;
            }
            folder_key(&item_key, &item);
            if (have_pivot && (reverse ? compare(queue, &item_key, &pivot) >= 0
                                       : compare(queue, &item_key, &pivot) <= 0)) {
                continue;
            }
            unsigned at = 0;
            while (at < used && (reverse ? compare(queue, &folder_page.rows[at], &item_key) > 0
                                         : compare(queue, &folder_page.rows[at], &item_key) < 0)) {
                at++;
            }
            if (at == FOLDER_WINDOW) {
                continue;
            }
            if (used < FOLDER_WINDOW) {
                used++;
            }
            for (unsigned i = used - 1; i > at; i--) {
                folder_page.rows[i] = folder_page.rows[i - 1];
            }
            folder_page.rows[at] = item_key;
        }
        hal_dir_close(&dir);
        if (!used) {
            return false;
        }
        copy_text(folder_page.source, sizeof folder_page.source, queue->source);
        folder_page.order = queue->folder_order;
        folder_page.count = queue->count;
        folder_page.mixed = queue->mixed_albums;
        folder_page.reverse = reverse;
        folder_page.first = have_pivot
                                ? (uint16_t)(reverse ? pivot_position - 1 : pivot_position + 1)
                                : pivot_position;
        folder_page.used = used;
        folder_page.valid = true;
        for (unsigned i = 0; i < used; i++) {
            if (folder_page_position(i) == position) {
                char path[PLAYER_PATH_CAPACITY];
                if (!join_path(queue->source, folder_page.rows[i].name, path) ||
                    !file_track_read(path, out)) {
                    return false;
                }
                out->modified = folder_page.rows[i].modified;
                return true;
            }
        }
        pivot = folder_page.rows[used - 1];
        pivot_position = folder_page_position(used - 1);
        have_pivot = true;
    } while (pivot_position != position);
    return false;
}

static bool playlist_at(const PlayQueue *queue, uint16_t wanted, FileTrack *out, uint16_t *count)
{
    HalFile file;
    if (!hal_file_open(&file, queue->source)) {
        return false;
    }
    PlaylistReader reader;
    ByteSource source = {.read = read_file, .context = &file};
    bool ok = playlist_reader_open(&reader, source, file.size), found = false;
    char text[PLAYLIST_ENTRY_CAPACITY], path[PLAYER_PATH_CAPACITY];
    uint32_t n = 0;
    while (ok && playlist_reader_next(&reader, text, sizeof text)) {
        hal_audio_service();
        if (!resolve(queue->source, text, false, path) || !file_track_audio_name(path)) {
            continue;
        }
        if (n == wanted && out) {
            found = file_track_read(path, out);
        }
        if (++n > UINT16_MAX) {
            ok = false;
        }
    }
    hal_file_close(&file);
    *count = (uint16_t)n;
    return ok && (out ? found : n > 0);
}

static bool playlist_selected(const PlayQueue *queue, uint16_t wanted, FileTrack *out)
{
    HalFile file;
    if (!hal_file_open(&file, queue->source)) {
        return false;
    }
    ByteSource source = {.read = read_file, .context = &file};
    if (!playlist_resume.valid || playlist_resume.size != file.size ||
        wanted < playlist_resume.next || !path_equal(playlist_resume.source, queue->source)) {
        playlist_resume.valid = false;
        if (!playlist_reader_open(&playlist_resume.reader, source, file.size)) {
            hal_file_close(&file);
            return false;
        }
        copy_text(playlist_resume.source, sizeof playlist_resume.source, queue->source);
        playlist_resume.size = file.size;
        playlist_resume.next = 0;
        playlist_resume.valid = true;
    }
    playlist_resume.reader.source = source;
    char text[PLAYLIST_ENTRY_CAPACITY], path[PLAYER_PATH_CAPACITY];
    bool found = false;
    while (playlist_reader_next(&playlist_resume.reader, text, sizeof text)) {
        hal_audio_service();
        if (!resolve(queue->source, text, false, path) || !file_track_audio_name(path)) {
            continue;
        }
        if (playlist_resume.next++ == wanted) {
            found = true;
            break;
        }
    }
    hal_file_close(&file);
    if (!found) {
        playlist_resume.valid = false;
        return false;
    }
    return file_track_read(path, out);
}

static uint32_t folded_hash(const char *path)
{
    char folded[SORT_KEY_CAPACITY];
    size_t length = case_fold_make(path, strlen(path), folded, sizeof folded);
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < length; i++) {
        hash = (hash ^ (unsigned char)folded[i]) * 16777619u;
    }
    return hash;
}

static bool cue_same_path(CueReader *reader, CueTrack *cue, ByteSource source, uint32_t size,
                          const char *sheet, uint32_t first, uint32_t second, bool *same)
{
    if (cue_reader_open(reader, source, size) != CUE_TRACK) {
        return false;
    }
    char path[PLAYER_PATH_CAPACITY], folded[SORT_KEY_CAPACITY], other[SORT_KEY_CAPACITY];
    size_t first_length = 0;
    for (uint32_t i = 0; i <= second; i++) {
        if (cue_reader_next(reader, cue) != CUE_TRACK || !resolve(sheet, cue->file, true, path)) {
            return false;
        }
        if (i == first) {
            first_length = case_fold_make(path, strlen(path), folded, sizeof folded);
        } else if (i == second) {
            size_t length = case_fold_make(path, strlen(path), other, sizeof other);
            *same = length == first_length && memcmp(folded, other, length) == 0;
        }
    }
    return true;
}

static void cue_apply(const CueTrack *cue, FileTrack *track)
{
    track->range = (AudioRange){cue->start, cue->end};
    track->chapters = 0;
    uint32_t start_ms = audio_cd_frames_ms(cue->start);
    if (cue->end) {
        track->duration_ms = audio_cd_frames_ms(cue->end) - start_ms;
    } else if (track->duration_ms > start_ms) {
        track->duration_ms -= start_ms;
    } else {
        track->duration_ms = 0;
    }
    track->number = cue->number;
    if (cue->title[0]) {
        copy_text(track->title, sizeof track->title, cue->title);
    } else {
        track->title[0] = (char)('0' + cue->number / 10);
        track->title[1] = (char)('0' + cue->number % 10);
        track->title[2] = 0;
    }
    if (cue->performer[0]) {
        copy_text(track->artist, sizeof track->artist, cue->performer);
    }
    if (cue->album[0]) {
        copy_text(track->album, sizeof track->album, cue->album);
    }
    if (cue->album_performer[0]) {
        copy_text(track->album_artist, sizeof track->album_artist, cue->album_performer);
    }
}

static bool cue_at(const PlayQueue *queue, uint16_t wanted, FileTrack *out, uint16_t *count)
{
    HalFile file;
    if (!hal_file_open(&file, queue->source)) {
        return false;
    }
    CueReader *reader = &cue_reader;
    CueTrack *cue = &cue_track;
    ByteSource source = {.read = read_file, .context = &file};
    CueResult result = cue_reader_open(reader, source, file.size);
    bool found = false;
    uint32_t n = 0;
    uint32_t hashes[99], starts[99];
    char path[PLAYER_PATH_CAPACITY];
    while (result == CUE_TRACK && (result = cue_reader_next(reader, cue)) == CUE_TRACK) {
        hal_audio_service();
        FileTrack track;
        if (!resolve(queue->source, cue->file, true, path) || !file_track_read(path, &track) ||
            (track.duration_ms &&
             (uint64_t)cue->start * 1000 >= (uint64_t)track.duration_ms * 75)) {
            result = CUE_INVALID;
            break;
        }
        hashes[n] = folded_hash(path);
        starts[n] = cue->start;
        if (n == wanted) {
            cue_apply(cue, &track);
            *out = track;
            found = true;
        }
        if (++n > UINT16_MAX) {
            result = CUE_INVALID;
            break;
        }
    }
    if (result == CUE_END) {
        for (uint32_t i = 0; i < n && result == CUE_END; i++) {
            for (uint32_t j = i + 1; j < n; j++) {
                if (hashes[i] == hashes[j] && starts[i] >= starts[j]) {
                    bool same = false;
                    if (!cue_same_path(reader, cue, source, file.size, queue->source, i, j,
                                       &same) ||
                        same) {
                        result = CUE_INVALID;
                        break;
                    }
                }
            }
        }
    }
    hal_file_close(&file);
    *count = (uint16_t)n;
    return result == CUE_END && found;
}

static bool cue_selected(const PlayQueue *queue, uint16_t wanted, FileTrack *out)
{
    HalFile file;
    if (!hal_file_open(&file, queue->source)) {
        return false;
    }
    ByteSource source = {.read = read_file, .context = &file};
    if (!cue_resume.valid || cue_resume.size != file.size || wanted < cue_resume.next ||
        !path_equal(cue_resume.source, queue->source)) {
        cue_resume.valid = false;
        if (cue_reader_open(&cue_reader, source, file.size) != CUE_TRACK) {
            hal_file_close(&file);
            return false;
        }
        copy_text(cue_resume.source, sizeof cue_resume.source, queue->source);
        cue_resume.size = file.size;
        cue_resume.next = 0;
        cue_resume.valid = true;
    }
    cue_reader.source = source;
    while (cue_resume.next <= wanted) {
        hal_audio_service();
        if (cue_reader_next(&cue_reader, &cue_track) != CUE_TRACK) {
            cue_resume.valid = false;
            hal_file_close(&file);
            return false;
        }
        cue_resume.next++;
    }
    char path[PLAYER_PATH_CAPACITY];
    bool resolved = resolve(queue->source, cue_track.file, true, path);
    hal_file_close(&file);
    if (!resolved || !file_track_read(path, out) ||
        (out->duration_ms && (uint64_t)cue_track.start * 1000 >= (uint64_t)out->duration_ms * 75)) {
        return false;
    }
    cue_apply(&cue_track, out);
    return true;
}

static uint16_t source_position(const PlayQueue *queue, uint16_t position)
{
    return queue->shuffle == SHUFFLE_OFF
               ? position
               : (uint16_t)permutation_at(
                     &queue->order, ((uint32_t)position + queue->shuffle_offset) % queue->count);
}

bool play_queue_set_shuffle(PlayQueue *queue, ShuffleMode shuffle, uint32_t seed)
{
    if (!queue || !queue->count || shuffle > SHUFFLE_RETIRED_ALBUMS || !queue_cache_acquire()) {
        return false;
    }
    folder_page.valid = false;
    ShuffleMode next = shuffle == SHUFFLE_RETIRED_ALBUMS ? SHUFFLE_SONGS : shuffle;
    if (queue->source_kind == SOURCE_FOLDER &&
        (queue->shuffle == SHUFFLE_OFF) != (next == SHUFFLE_OFF)) {
        uint16_t entry;
        if (next == SHUFFLE_OFF) {
            char anchor[PLAYER_PATH_CAPACITY];
            copy_text(anchor, sizeof anchor, queue->current.path);
            bool mixed = queue->mixed_albums;
            queue->mixed_albums = false;
            if (!folder_scan(queue, anchor, &entry)) {
                queue->mixed_albums = mixed;
                return false;
            }
        } else if (!folder_raw_find(queue, queue->current.path, 0, NULL, &entry)) {
            return false;
        }
        queue->current_entry = entry;
    }
    queue->shuffle = next;
    queue->seed = seed;
    queue->order = permutation_make(queue->count, seed);
    queue->shuffle_offset = 0;
    if (queue->shuffle == SHUFFLE_OFF) {
        queue->cursor.position = queue->current_entry;
        return true;
    }
    for (uint32_t i = 0; i < queue->count; i++) {
        if (permutation_at(&queue->order, i) == queue->current_entry) {
            queue->shuffle_offset = (uint16_t)i;
            queue->cursor.position = 0;
            return true;
        }
    }
    return false;
}

bool play_queue_open(PlayQueue *queue, const char *path, uint16_t entry, FolderOrder folder_order,
                     ShuffleMode shuffle, uint32_t seed)
{
    if (!queue || !valid_path(path) || folder_order > FOLDER_ORDER_NEWEST ||
        shuffle > SHUFFLE_RETIRED_ALBUMS || !queue_cache_acquire()) {
        return false;
    }
    folder_page.valid = false;
    cue_resume.valid = false;
    playlist_resume.valid = false;
    char requested[PLAYER_PATH_CAPACITY];
    copy_text(requested, sizeof requested, path);
    path = requested;
    *queue = (PlayQueue){.folder_order = folder_order};
    if (file_track_cue_name(path) || file_track_list_name(path)) {
        copy_text(queue->source, sizeof queue->source, path);
        queue->source_kind = file_track_cue_name(path) ? SOURCE_CUE : SOURCE_PLAYLIST;
        bool ok = file_track_cue_name(path)
                      ? cue_at(queue, entry, &queue->current, &queue->count)
                      : playlist_at(queue, entry, &queue->current, &queue->count);
        if (!ok) {
            return false;
        }
        queue->current_entry = entry;
    } else {
        if (!file_track_audio_name(path) || !parent_path(path, queue->source) ||
            !folder_scan(queue, path, &queue->current_entry)) {
            return false;
        }
    }
    return play_queue_set_shuffle(queue, shuffle, seed);
}

bool play_queue_browse(PlayQueue *queue, const char *path)
{
    if (!queue || !valid_path(path) || !queue_cache_acquire()) {
        return false;
    }
    if (file_track_cue_name(path)) {
        return play_queue_open(queue, path, 0, FOLDER_ORDER_AUTO, SHUFFLE_OFF, 0);
    }
    if (!file_track_list_name(path)) {
        return false;
    }
    char requested[PLAYER_PATH_CAPACITY];
    copy_text(requested, sizeof requested, path);
    folder_page.valid = false;
    cue_resume.valid = false;
    playlist_resume.valid = false;
    *queue = (PlayQueue){.source_kind = SOURCE_PLAYLIST};
    copy_text(queue->source, sizeof queue->source, requested);
    return playlist_at(queue, 0, NULL, &queue->count);
}

const FileTrack *play_queue_current(const PlayQueue *queue)
{
    return queue && queue->count && queue->current.path[0] ? &queue->current : NULL;
}

bool play_queue_track_at(const PlayQueue *queue, PlayQueueCursor cursor, FileTrack *out)
{
    if (!out) {
        return false;
    }
    if (!queue || cursor.position >= queue->count) {
        *out = (FileTrack){0};
        return false;
    }
    if (!queue_cache_acquire()) {
        *out = (FileTrack){0};
        return false;
    }
    uint16_t position = source_position(queue, cursor.position);
    if (position == queue->current_entry && queue->current.path[0]) {
        *out = queue->current;
        return true;
    }
    *out = (FileTrack){0};
    if (queue->source_kind == SOURCE_CUE) {
        return cue_selected(queue, position, out);
    }
    if (queue->source_kind == SOURCE_PLAYLIST) {
        return playlist_selected(queue, position, out);
    }
    return queue->shuffle == SHUFFLE_OFF ? folder_at(queue, position, out)
                                         : folder_raw_find(queue, NULL, position, out, NULL);
}

bool play_queue_step(const PlayQueue *queue, PlayQueueCursor from, int direction, bool wrap,
                     PlayQueueCursor *out)
{
    if (!queue || !out || !queue->count || from.position >= queue->count || !direction) {
        return false;
    }
    if (direction > 0) {
        if (from.position + 1u < queue->count) {
            out->position = from.position + 1;
        } else if (wrap) {
            out->position = 0;
        } else {
            return false;
        }
    } else {
        if (from.position) {
            out->position = from.position - 1;
        } else if (wrap) {
            out->position = queue->count - 1;
        } else {
            return false;
        }
    }
    return true;
}

bool play_queue_neighbor(const PlayQueue *queue, int direction, bool wrap, PlayQueueCursor *out)
{
    return queue && play_queue_step(queue, queue->cursor, direction, wrap, out);
}

bool play_queue_upcoming(const PlayQueue *queue, RepeatMode repeat, PlayQueueCursor *out)
{
    if (!queue || !out || !queue->count) {
        return false;
    }
    if (repeat == REPEAT_ONE) {
        *out = queue->cursor;
        return true;
    }
    return play_queue_neighbor(queue, 1, repeat == REPEAT_ALL, out);
}

bool play_queue_commit(PlayQueue *queue, PlayQueueCursor cursor, const FileTrack *track)
{
    if (!queue || !track || cursor.position >= queue->count) {
        return false;
    }
    queue->current = *track;
    queue->current_entry = source_position(queue, cursor.position);
    queue->cursor = cursor;
    return true;
}

bool play_queue_move_to(PlayQueue *queue, PlayQueueCursor cursor)
{
    FileTrack track;
    if (!play_queue_track_at(queue, cursor, &track)) {
        return false;
    }
    return play_queue_commit(queue, cursor, &track);
}

PlayQueuePlace play_queue_place(const PlayQueue *queue)
{
    return queue && queue->count ? (PlayQueuePlace){queue->cursor.position + 1, queue->count}
                                 : (PlayQueuePlace){0};
}
