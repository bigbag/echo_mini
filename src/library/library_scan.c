#include "library/library_scan.h"
#include "core/path.h"

#include <stddef.h>
#include <stdint.h>

#include <string.h>

#include "library/cue_reader.h"
#include "library/library.h"
#include "library/playlist_reader.h"
#include "library/track_fields.h"
#include "library/track_tags.h"

enum {
    LISTING_SHARE = 8,
    MINIMUM_LISTING = 16 * 1024,
    MAXIMUM_LISTING = 96 * 1024,
    ALIGNMENT = 8,
    RESUME_BYTES = (2 + SCAN_NAME_CAPACITY + 3) & ~3,
    NO_RESUME = 0xFFFF,
    MINIMUM_BATCH = 2,
    ENTRY_OVERHEAD = 8
};

typedef struct Level {
    uint32_t start;
    uint32_t first;
    uint32_t count;
    uint32_t next;
    uint32_t path_length;
    bool partial;
} Level;

typedef struct ScanState {
    LibraryBuilder builder;
    TrackTags tags;
    TrackFields fields;
    ScanEntry entry;
    Level levels[SCAN_MAX_DEPTH];
    uint32_t depth;
    char path[SCAN_PATH_CAPACITY + 2];
    uint32_t path_length;
    uint8_t *listing;
    uint32_t listing_size;
    uint32_t listing_used;
    uint32_t playlist_floor;
    uint32_t playlist_count;
    PlaylistReader playlist;
    char entry_text[PLAYLIST_ENTRY_CAPACITY];
    char playlist_name[SCAN_NAME_CAPACITY];
    char cutoff[SCAN_NAME_CAPACITY];
    CueReader cue;
    CueTrack cue_track;
    char cue_file[SCAN_PATH_CAPACITY + 2];
} ScanState;

typedef struct Listing {
    uint32_t *offsets;
    uint32_t *scratch;
} Listing;

static uint32_t text_length(const char *text)
{
    uint32_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static const char *entry_name(const ScanState *state, uint32_t offset)
{
    return (const char *)state->listing + offset + 5;
}

static bool entry_is_directory(const ScanState *state, uint32_t offset)
{
    return state->listing[offset] != 0;
}

static int compare_texts(const char *left, const char *right)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)*a - (int)*b;
}

static int compare_names(const ScanState *state, uint32_t left, uint32_t right)
{
    return compare_texts(entry_name(state, left), entry_name(state, right));
}

static void merge_names(const ScanState *state, const uint32_t *from, uint32_t *to, uint32_t start,
                        uint32_t middle, uint32_t end)
{
    uint32_t left = start;
    uint32_t right = middle;
    for (uint32_t out = start; out < end; out++) {
        bool take_left =
            left < middle && (right >= end || compare_names(state, from[left], from[right]) <= 0);
        to[out] = take_left ? from[left++] : from[right++];
    }
}

static void sort_names(const ScanState *state, uint32_t *items, uint32_t *scratch, uint32_t count)
{
    uint32_t *from = items;
    uint32_t *to = scratch;
    for (uint32_t width = 1; width < count; width *= 2) {
        for (uint32_t start = 0; start < count; start += 2 * width) {
            uint32_t middle = start + width < count ? start + width : count;
            uint32_t end = start + 2 * width < count ? start + 2 * width : count;
            merge_names(state, from, to, start, middle, end);
        }
        uint32_t *swap = from;
        from = to;
        to = swap;
    }
    for (uint32_t index = 0; from != items && index < count; index++) {
        items[index] = from[index];
    }
}

static bool store_entry(ScanState *state, const ScanEntry *entry)
{
    uint32_t length = text_length(entry->name);
    if (length + 6 > state->playlist_floor - state->listing_used) {
        return false;
    }
    uint8_t *record = state->listing + state->listing_used;
    record[0] = entry->directory ? 1 : 0;
    record[1] = (uint8_t)entry->modified;
    record[2] = (uint8_t)(entry->modified >> 8);
    record[3] = (uint8_t)(entry->modified >> 16);
    record[4] = (uint8_t)(entry->modified >> 24);
    for (uint32_t index = 0; index <= length; index++) {
        record[5 + index] = (uint8_t)entry->name[index];
    }
    state->listing_used += length + 6;
    return true;
}

static uint32_t align4(uint32_t value)
{
    return (value + 3) & ~3u;
}

static uint32_t *sorted_offsets(ScanState *state, uint32_t start, uint32_t count)
{
    uint32_t table = align4(state->listing_used);
    uint32_t *offsets = (uint32_t *)(void *)(state->listing + table);
    uint32_t cursor = start;
    for (uint32_t index = 0; index < count; index++) {
        offsets[index] = cursor;
        cursor += 6 + text_length(entry_name(state, cursor));
    }
    sort_names(state, offsets, offsets + count, count);
    return offsets;
}

static ScanResult index_listing(ScanState *state, uint32_t start, uint32_t count, Level *level)
{
    uint32_t table = align4(state->listing_used);
    if (table > state->playlist_floor || (uint64_t)count * 8 > state->playlist_floor - table) {
        return SCAN_FOLDER_TOO_BIG;
    }
    sorted_offsets(state, start, count);
    state->listing_used = table + count * 4;
    level->first = table;
    level->count = count;
    level->next = 0;
    level->path_length = state->path_length;
    return SCAN_OK;
}

static ScanResult read_whole(ScanState *state, const ScanFileSystem *files, Level *level,
                             bool *fits)
{
    if (!files->open_dir(files->context, state->path)) {
        return SCAN_NO_MUSIC_ROOT;
    }
    uint32_t start = state->listing_used;
    uint32_t count = 0;
    *fits = true;
    while (*fits && files->next_entry(files->context, &state->entry)) {
        if (state->entry.name[0] == '.') {
            continue;
        }
        *fits = store_entry(state, &state->entry) &&
                align4(state->listing_used) + (count + 1) * ENTRY_OVERHEAD <= state->playlist_floor;
        count++;
    }
    files->close_dir(files->context);
    if (!*fits) {
        state->listing_used = start;
        return SCAN_OK;
    }
    level->start = start;
    level->partial = false;
    return index_listing(state, start, count, level);
}

typedef struct Batch {
    uint32_t start;
    uint32_t end;
    uint32_t count;
    bool cut;
    const char *after;
} Batch;

static bool batch_fits(const ScanState *state, const Batch *batch, uint32_t length)
{
    uint64_t need = (uint64_t)align4(state->listing_used + length + 6) +
                    (uint64_t)(batch->count + 1) * ENTRY_OVERHEAD;
    return need <= batch->end;
}

static void keep_smaller_half(ScanState *state, Batch *batch)
{
    uint32_t *offsets = sorted_offsets(state, batch->start, batch->count);
    uint32_t keep = batch->count / 2;
    const char *first_dropped = entry_name(state, offsets[keep]);
    uint32_t length = text_length(first_dropped);
    for (uint32_t index = 0; index <= length; index++) {
        state->cutoff[index] = first_dropped[index];
    }
    uint32_t write = batch->start;
    for (uint32_t read = batch->start; read < state->listing_used;) {
        uint32_t size = 6 + text_length(entry_name(state, read));
        if (compare_texts(entry_name(state, read), state->cutoff) < 0) {
            for (uint32_t index = 0; index < size; index++) {
                state->listing[write + index] = state->listing[read + index];
            }
            write += size;
        }
        read += size;
    }
    state->listing_used = write;
    batch->count = keep;
    batch->cut = true;
}

static bool wanted(const ScanState *state, const Batch *batch, const char *name)
{
    return name[0] != '.' && (batch->after == NULL || compare_texts(name, batch->after) > 0) &&
           (!batch->cut || compare_texts(name, state->cutoff) < 0);
}

static ScanResult add_to_batch(ScanState *state, Batch *batch)
{
    uint32_t length = text_length(state->entry.name);
    while (!batch_fits(state, batch, length)) {
        if (batch->count < MINIMUM_BATCH) {
            return SCAN_FOLDER_TOO_BIG;
        }
        keep_smaller_half(state, batch);
        if (compare_texts(state->entry.name, state->cutoff) >= 0) {
            return SCAN_OK;
        }
    }
    store_entry(state, &state->entry);
    batch->count++;
    return SCAN_OK;
}

static ScanResult read_batch(ScanState *state, const ScanFileSystem *files, Level *level,
                             uint32_t start, bool resume)
{
    uint8_t *header = state->listing + start;
    if (!resume) {
        header[0] = (uint8_t)NO_RESUME;
        header[1] = (uint8_t)(NO_RESUME >> 8);
    }
    bool has_after = (uint32_t)(header[0] | header[1] << 8) != NO_RESUME;
    Batch batch = {.start = start + RESUME_BYTES,
                   .end = start + (state->playlist_floor - start) / 2,
                   .count = 0,
                   .cut = false,
                   .after = has_after ? (const char *)header + 2 : NULL};
    if (batch.end < batch.start + 2 * (RESUME_BYTES + ENTRY_OVERHEAD)) {
        return SCAN_FOLDER_TOO_BIG;
    }
    if (!files->open_dir(files->context, state->path)) {
        return SCAN_NO_MUSIC_ROOT;
    }
    state->listing_used = batch.start;
    ScanResult result = SCAN_OK;
    while (result == SCAN_OK && files->next_entry(files->context, &state->entry)) {
        if (wanted(state, &batch, state->entry.name)) {
            result = add_to_batch(state, &batch);
        }
    }
    files->close_dir(files->context);
    if (result != SCAN_OK) {
        return result;
    }
    level->start = start;
    level->partial = batch.cut;
    return index_listing(state, batch.start, batch.count, level);
}

static ScanResult read_listing(ScanState *state, const ScanFileSystem *files, Level *level)
{
    bool fits = true;
    uint32_t start = state->listing_used;
    ScanResult result = read_whole(state, files, level, &fits);
    if (result != SCAN_OK || fits) {
        return result;
    }
    return read_batch(state, files, level, start, false);
}

static ScanResult read_next_batch(ScanState *state, const ScanFileSystem *files, Level *level)
{
    const uint32_t *offsets = (const uint32_t *)(const void *)(state->listing + level->first);
    const char *last = entry_name(state, offsets[level->count - 1]);
    uint32_t length = text_length(last);
    char *resume = (char *)state->listing + level->start + 2;
    for (uint32_t index = 0; index <= length; index++) {
        resume[index] = last[index];
    }
    state->listing[level->start] = (uint8_t)length;
    state->listing[level->start + 1] = (uint8_t)(length >> 8);
    return read_batch(state, files, level, level->start, true);
}

static bool append_path(ScanState *state, const char *name, bool directory)
{
    uint32_t length = text_length(name);
    if (state->path_length + length + 2 > SCAN_PATH_CAPACITY) {
        return false;
    }
    for (uint32_t index = 0; index < length; index++) {
        state->path[state->path_length + index] = name[index];
    }
    state->path_length += length;
    if (directory) {
        state->path[state->path_length++] = '/';
    }
    state->path[state->path_length] = '\0';
    return true;
}

static void truncate_path(ScanState *state, uint32_t length)
{
    state->path_length = length;
    state->path[length] = '\0';
}

static ScanResult builder_result(BuilderResult result)
{
    switch (result) {
    case BUILDER_OK:
        return SCAN_OK;
    case BUILDER_OUT_OF_MEMORY:
        return SCAN_OUT_OF_MEMORY;
    case BUILDER_TOO_MANY:
        return SCAN_TOO_MANY;
    case BUILDER_WRITE_FAILED:
        return SCAN_WRITE_FAILED;
    case BUILDER_NO_ROOM:
        return SCAN_NO_ROOM;
    }
    return SCAN_WRITE_FAILED;
}

static ScanResult add_file(ScanState *state, const ScanJob *job, ScanStats *stats,
                           uint32_t modified)
{
    if (state->path_length >= PLAYER_PATH_CAPACITY) {
        return SCAN_PATH_TOO_LONG;
    }
    ByteSource source;
    uint32_t size = 0;
    stats->files++;
    bool read = job->files.open_file(job->files.context, state->path, &source, &size);
    if (read) {
        TagFormat format = track_tags_format_for_name(state->path);
        read = track_tags_read(source, size, format, &state->tags);
        job->files.close_file(job->files.context);
    }
    ScanResult result = SCAN_OK;
    if (read) {
        track_fields_from_tags(state->path + 1, &state->tags, &state->fields);
        state->fields.track.modified = modified;
        result = builder_result(library_builder_add_track(&state->builder, &state->fields.track));
        stats->tracks += result == SCAN_OK;
    } else {
        stats->skipped++;
    }
    if (job->progress.report != NULL) {
        job->progress.report(job->progress.context, stats->files, stats->tracks);
    }
    return result;
}

static bool is_playlist_name(const char *name)
{
    uint32_t length = text_length(name);
    const char *dot = NULL;
    for (uint32_t index = 1; index < length; index++) {
        dot = name[index] == '.' ? name + index : dot;
    }
    if (dot == NULL) {
        return false;
    }
    char lower[6] = {0};
    uint32_t count = 0;
    for (const char *cursor = dot + 1; *cursor != '\0' && count < 5; cursor++) {
        lower[count++] = (char)(*cursor >= 'A' && *cursor <= 'Z' ? *cursor - 'A' + 'a' : *cursor);
    }
    bool m3u = count == 3 && lower[0] == 'm' && lower[1] == '3' && lower[2] == 'u';
    bool m3u8 =
        count == 4 && lower[0] == 'm' && lower[1] == '3' && lower[2] == 'u' && lower[3] == '8';
    return (m3u || m3u8) && dot[count + 1] == '\0';
}

static bool is_cue_name(const char *name)
{
    uint32_t length = text_length(name);
    if (length < 5 || name[length - 4] != '.') {
        return false;
    }
    const char *s = name + length - 3;
    return (s[0] == 'c' || s[0] == 'C') && (s[1] == 'u' || s[1] == 'U') &&
           (s[2] == 'e' || s[2] == 'E');
}

static ScanResult note_playlist(ScanState *state, const char *name)
{
    uint32_t parent = state->path_length;
    uint32_t length = parent + text_length(name);
    uint32_t need = align4(length + 1 + 4);
    if (need > state->playlist_floor - align4(state->listing_used)) {
        return SCAN_FOLDER_TOO_BIG;
    }
    state->playlist_floor -= need;
    uint8_t *record = state->listing + state->playlist_floor;
    record[0] = (uint8_t)(length & 0xFF);
    record[1] = (uint8_t)(length >> 8);
    record[2] = (uint8_t)(parent & 0xFF);
    record[3] = (uint8_t)(parent >> 8);
    for (uint32_t index = 0; index < parent; index++) {
        record[4 + index] = (uint8_t)state->path[index];
    }
    for (uint32_t index = parent; index < length; index++) {
        record[4 + index] = (uint8_t)name[index - parent];
    }
    record[4 + length] = 0;
    state->playlist_count++;
    return SCAN_OK;
}

static ScanResult visit_entry(ScanState *state, const ScanJob *job, ScanStats *stats,
                              uint32_t offset)
{
    const char *name = entry_name(state, offset);
    bool directory = entry_is_directory(state, offset);
    if (!directory && (is_playlist_name(name) || is_cue_name(name))) {
        return note_playlist(state, name);
    }
    if (!directory && track_tags_format_for_name(name) == TAG_FORMAT_UNKNOWN) {
        return SCAN_OK;
    }
    if (!append_path(state, name, directory)) {
        return SCAN_PATH_TOO_LONG;
    }
    if (!directory) {
        const uint8_t *entry = state->listing + offset;
        uint32_t modified = (uint32_t)entry[1] | (uint32_t)entry[2] << 8 |
                            (uint32_t)entry[3] << 16 | (uint32_t)entry[4] << 24;
        ScanResult result = add_file(state, job, stats, modified);
        truncate_path(state, state->levels[state->depth - 1].path_length);
        return result;
    }
    if (state->depth >= SCAN_MAX_DEPTH) {
        return SCAN_PATH_TOO_LONG;
    }
    ScanResult result = read_listing(state, &job->files, &state->levels[state->depth]);
    state->depth += result == SCAN_OK;
    if (result != SCAN_NO_MUSIC_ROOT) {
        return result;
    }
    truncate_path(state, state->levels[state->depth - 1].path_length);
    return SCAN_OK;
}

static ScanResult walk(ScanState *state, const ScanJob *job, ScanStats *stats)
{
    ScanResult result = read_listing(state, &job->files, &state->levels[0]);
    state->depth = result == SCAN_OK ? 1 : 0;
    while (result == SCAN_OK && state->depth > 0) {
        Level *level = &state->levels[state->depth - 1];
        if (level->next >= level->count && level->partial && level->count > 0) {
            truncate_path(state, level->path_length);
            result = read_next_batch(state, &job->files, level);
            continue;
        }
        if (level->next >= level->count) {
            state->listing_used = level->start;
            state->depth--;
            truncate_path(state,
                          state->depth > 0 ? state->levels[state->depth - 1].path_length : 1);
            continue;
        }
        const uint32_t *offsets = (const uint32_t *)(const void *)(state->listing + level->first);
        result = visit_entry(state, job, stats, offsets[level->next++]);
    }
    return result;
}

static bool split_memory(ScanState **state, const ScanJob *job)
{
    uintptr_t start = (uintptr_t)job->memory;
    uint32_t skip = (uint32_t)((ALIGNMENT - start % ALIGNMENT) % ALIGNMENT);
    uint32_t header = (uint32_t)((sizeof(ScanState) + ALIGNMENT - 1) & ~(size_t)(ALIGNMENT - 1));
    uintptr_t listing_start = (uintptr_t)job->listing;
    uint32_t listing_skip = (uint32_t)((ALIGNMENT - listing_start % ALIGNMENT) % ALIGNMENT);
    bool separate = job->listing != NULL && job->listing_size >= listing_skip + MINIMUM_LISTING;
    if (job->size < skip + header + MINIMUM_LISTING * (separate ? 1u : 2u)) {
        return false;
    }
    uint32_t size = job->size - skip;
    uint32_t listing = separate ? job->listing_size - listing_skip : size / LISTING_SHARE;
    listing = listing < MINIMUM_LISTING ? MINIMUM_LISTING : listing;
    listing = listing > MAXIMUM_LISTING ? MAXIMUM_LISTING : listing;
    listing &= ~(uint32_t)(ALIGNMENT - 1);
    uint8_t *memory = (uint8_t *)job->memory + skip;
    uint32_t taken = separate ? 0 : listing;
    *state = (ScanState *)(void *)memory;
    (*state)->listing = separate ? (uint8_t *)job->listing + listing_skip : memory + header;
    (*state)->listing_size = listing;
    (*state)->listing_used = 0;
    (*state)->playlist_floor = listing;
    (*state)->playlist_count = 0;
    library_builder_init(&(*state)->builder, memory + header + taken, size - header - taken,
                         job->scratch);
    library_builder_folder_order(&(*state)->builder, job->folder_order);
    return true;
}

static void name_and_folder(ScanState *state, const uint8_t *record, char *folder)
{
    uint32_t length = (uint32_t)record[0] | (uint32_t)record[1] << 8;
    uint32_t parent = ((uint32_t)record[2] | (uint32_t)record[3] << 8) & 0x7FFFu;
    const char *path = (const char *)record + 4;
    uint32_t folder_length = parent > 1 ? parent - 2 : 0;
    for (uint32_t index = 0; index < folder_length; index++) {
        folder[index] = path[index + 1];
    }
    folder[folder_length] = '\0';
    uint32_t stem_end = length;
    for (uint32_t index = parent + 1; index < length; index++) {
        stem_end = path[index] == '.' ? index : stem_end;
    }
    uint32_t count = 0;
    for (uint32_t index = parent; index < stem_end; index++) {
        state->playlist_name[count++] = path[index];
    }
    state->playlist_name[count] = '\0';
}

static ScanResult read_playlist(ScanState *state, const ScanJob *job, const uint8_t *record)
{
    ByteSource source;
    uint32_t size = 0;
    const char *path = (const char *)record + 4;
    if (!job->files.open_file(job->files.context, path, &source, &size)) {
        return SCAN_OK;
    }
    name_and_folder(state, record, state->path);
    ScanResult result = builder_result(
        library_builder_begin_playlist(&state->builder, state->playlist_name, state->path));
    playlist_reader_open(&state->playlist, source, size);
    while (result == SCAN_OK &&
           playlist_reader_next(&state->playlist, state->entry_text, sizeof state->entry_text)) {
        result = builder_result(library_builder_playlist_entry(&state->builder, state->entry_text));
    }
    job->files.close_file(job->files.context);
    return result;
}

static uint32_t record_length(const ScanState *state, uint32_t offset)
{
    uint32_t length = (uint32_t)state->listing[offset] | (uint32_t)state->listing[offset + 1] << 8;
    return align4(length + 1 + 4);
}

static uint32_t noted_playlist(const ScanState *state, uint32_t index)
{
    uint32_t offset = state->playlist_floor;
    for (uint32_t skip = 0; skip + 1 + index < state->playlist_count; skip++) {
        offset += record_length(state, offset);
    }
    return offset;
}

static bool cue_internal_path(const char *path)
{
    const char *prefix = "/:internal/";
    while (*prefix && *path == *prefix) {
        path++;
        prefix++;
    }
    return *prefix == 0;
}

static bool cue_media_path(ScanState *state, const uint8_t *record, const char *reference)
{
    const char *sheet = (const char *)record + 4;
    uint32_t parent = ((uint32_t)record[2] | (uint32_t)record[3] << 8) & 0x7FFFu;
    bool internal = cue_internal_path(sheet);
    uint32_t floor = internal ? 11 : 1;
    if (*reference == '/' || *reference == '\\') {
        return false;
    }
    memcpy(state->cue_file, sheet, parent);
    uint32_t length = parent;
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
        uint32_t n = (uint32_t)(end - part);
        if (n == 0) {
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
            length--;
            while (length > floor && state->cue_file[length - 1] != '/') {
                length--;
            }
        } else {
            if (length + n >= PLAYER_PATH_CAPACITY) {
                return false;
            }
            memcpy(state->cue_file + length, part, n);
            length += n;
            state->cue_file[length++] = '/';
        }
        part = end;
    }
    if (length <= floor) {
        return false;
    }
    state->cue_file[--length] = 0;
    return internal || !cue_internal_path(state->cue_file);
}

static ScanResult cue_failure(bool importing, bool *accepted)
{
    *accepted = false;
    return importing ? SCAN_CARD_UNREADABLE : SCAN_OK;
}
static uint32_t cue_tags_checksum(uint32_t hash, const TrackTags *tags)
{
    for (uint32_t field = 0; field < TAG_FIELD_COUNT; field++) {
        const unsigned char *text = (const unsigned char *)tags->text[field];
        do {
            hash = (hash ^ *text) * 16777619u;
        } while (*text++ != 0);
    }
    return (hash ^ tags->duration_ms) * 16777619u;
}

static ScanResult cue_pass(ScanState *state, const ScanJob *job, const uint8_t *record,
                           bool importing, uint32_t *checksum, uint32_t *tag_checksum,
                           uint16_t *rows, uint32_t *row_count, uint32_t *dates, bool *accepted,
                           ScanStats *stats)
{
    const char *sheet = (const char *)record + 4;
    ByteSource source;
    uint32_t size;
    *accepted = false;
    if (!job->files.open_file(job->files.context, sheet, &source, &size)) {
        return cue_failure(importing, accepted);
    }
    CueResult parsed = cue_reader_open(&state->cue, source, size);
    job->files.close_file(job->files.context);
    if (parsed != CUE_TRACK || (importing && *checksum != state->cue.checksum)) {
        return cue_failure(importing, accepted);
    }
    *checksum = state->cue.checksum;
    uint32_t tag_hash = 2166136261u;
    uint32_t last_serial = 0;
    uint32_t starts[99];
    bool started[99] = {false};
    uint32_t current_file = 0;
    uint32_t seen_count = 0;
    uint32_t cue_index = 0;
    for (;;) {
        uint32_t reopened_size;
        if (!job->files.open_file(job->files.context, sheet, &source, &reopened_size)) {
            return cue_failure(importing, accepted);
        }
        state->cue.source = source;
        parsed =
            reopened_size == size ? cue_reader_next(&state->cue, &state->cue_track) : CUE_IO_ERROR;
        job->files.close_file(job->files.context);
        if (parsed == CUE_END) {
            break;
        }
        if (parsed != CUE_TRACK || !cue_media_path(state, record, state->cue_track.file)) {
            return cue_failure(importing, accepted);
        }
        if (state->cue_track.file_serial != last_serial) {
            if (!importing) {
                uint16_t row = LIBRARY_NONE;
                BuilderResult found =
                    library_builder_find_file(&state->builder, state->cue_file + 1, &row);
                if (found != BUILDER_OK) {
                    return builder_result(found);
                }
                if (row == LIBRARY_NONE) {
                    return cue_failure(false, accepted);
                }
                current_file = 0;
                while (current_file < seen_count && rows[current_file] != row) {
                    current_file++;
                }
                if (current_file == seen_count) {
                    rows[seen_count++] = row;
                }
            }
            last_serial = state->cue_track.file_serial;
            if (!job->files.open_file(job->files.context, state->cue_file, &source,
                                      &reopened_size)) {
                return cue_failure(importing, accepted);
            }
            bool read = track_tags_read(source, reopened_size,
                                        track_tags_format_for_name(state->cue_file), &state->tags);
            job->files.close_file(job->files.context);
            if (!read) {
                return cue_failure(importing, accepted);
            }
            tag_hash = (cue_tags_checksum(tag_hash, &state->tags) ^ reopened_size) * 16777619u;
        }
        CueTrack *cue = &state->cue_track;
        if (!importing) {
            if (started[current_file] && cue->start <= starts[current_file]) {
                return cue_failure(false, accepted);
            }
            started[current_file] = true;
            starts[current_file] = cue->start;
            BuilderResult dated = library_builder_file_modified(&state->builder, rows[current_file],
                                                                &dates[cue_index]);
            if (dated != BUILDER_OK) {
                return builder_result(dated);
            }
        }
        if ((uint64_t)cue->start * 1000 >= (uint64_t)state->tags.duration_ms * 75) {
            return cue_failure(importing, accepted);
        }
        if (importing) {
            track_fields_from_tags(state->cue_file + 1, &state->tags, &state->fields);
            state->fields.track.modified = dates[cue_index];
            BuilderTrack *track = &state->fields.track;
            state->fields.title[0] = (char)('0' + cue->number / 10);
            state->fields.title[1] = (char)('0' + cue->number % 10);
            state->fields.title[2] = 0;
            track->title = cue->title[0] ? cue->title : state->fields.title;
            if (cue->performer[0]) {
                track->artist = cue->performer;
            }
            if (cue->album_performer[0]) {
                track->album_artist = cue->album_performer;
                track->album_artist_guessed = false;
            }
            if (cue->album[0]) {
                track->album = cue->album;
            }
            if (cue->genre[0]) {
                track->genre = cue->genre;
            }
            uint32_t year = track_fields_year(cue->date);
            uint32_t disc = track_fields_number(cue->disc);
            if (year) {
                track->year = (uint16_t)year;
            }
            if (disc) {
                track->disc = disc > UINT8_MAX ? UINT8_MAX : (uint8_t)disc;
            }
            track->number = cue->number;
            track->chapters = 0;
            track->range = (AudioRange){cue->start, cue->end};
            track->duration_ms =
                cue->end ? (uint32_t)((uint64_t)(cue->end - cue->start) * 1000 / 75)
                         : state->tags.duration_ms - (uint32_t)((uint64_t)cue->start * 1000 / 75);
            track->cue_path = sheet + 1;
            ScanResult result = builder_result(library_builder_add_track(&state->builder, track));
            if (result != SCAN_OK) {
                return result;
            }
            stats->tracks++;
        }
        cue_index++;
    }
    if (importing && tag_hash != *tag_checksum) {
        return cue_failure(true, accepted);
    }
    *tag_checksum = tag_hash;
    if (importing) {
        uint32_t final_size;
        if (!job->files.open_file(job->files.context, sheet, &source, &final_size)) {
            return cue_failure(true, accepted);
        }
        parsed = cue_reader_open(&state->cue, source, final_size);
        job->files.close_file(job->files.context);
        if (parsed != CUE_TRACK || final_size != size || state->cue.checksum != *checksum) {
            return cue_failure(true, accepted);
        }
    } else {
        *row_count = seen_count;
    }
    *accepted = true;
    return SCAN_OK;
}

static ScanResult read_cues(ScanState *state, const ScanJob *job, ScanStats *stats)
{
    for (uint32_t index = 0; index < state->playlist_count; index++) {
        uint8_t *record = state->listing + noted_playlist(state, index);
        if (!is_cue_name((const char *)record + 4)) {
            continue;
        }
        if (text_length((const char *)record + 4) >= PLAYER_PATH_CAPACITY) {
            continue;
        }
        uint32_t checksum = 0, tag_checksum = 0;
        uint16_t rows[99];
        uint32_t dates[99];
        uint32_t row_count = 0;
        bool accepted;
        ScanResult result = cue_pass(state, job, record, false, &checksum, &tag_checksum, rows,
                                     &row_count, dates, &accepted, stats);
        if (result != SCAN_OK) {
            return result;
        }
        if (!accepted) {
            continue;
        }
        for (uint32_t row = 0; row < row_count; row++) {
            result = builder_result(library_builder_replace_file(&state->builder, rows[row]));
            if (result != SCAN_OK) {
                return result;
            }
            stats->tracks--;
        }
        result = cue_pass(state, job, record, true, &checksum, &tag_checksum, rows, &row_count,
                          dates, &accepted, stats);
        if (result != SCAN_OK) {
            return result;
        }
        record[3] |= 0x80u;
    }
    return SCAN_OK;
}

static ScanResult read_playlists(ScanState *state, const ScanJob *job)
{
    ScanResult result = builder_result(library_builder_prepare(&state->builder));
    for (uint32_t index = 0; result == SCAN_OK && index < state->playlist_count; index++) {
        const uint8_t *record = state->listing + noted_playlist(state, index);
        const char *path = (const char *)record + 4;
        if (is_cue_name(path)) {
            if ((record[3] & 0x80u) != 0) {
                name_and_folder(state, record, state->path);
                result = builder_result(library_builder_begin_cue_playlist(
                    &state->builder, state->playlist_name, state->path, path + 1));
            }
        } else {
            result = read_playlist(state, job, record);
        }
    }
    return result;
}

ScanResult library_scan(const ScanJob *job, ScanStats *stats)
{
    *stats = (ScanStats){.files = 0, .tracks = 0, .skipped = 0, .length = 0};
    ScanState *state = NULL;
    if (!split_memory(&state, job)) {
        return SCAN_OUT_OF_MEMORY;
    }
    state->path[0] = '/';
    truncate_path(state, 1);
    ScanResult result = walk(state, job, stats);
    if (result == SCAN_OK) {
        result = read_cues(state, job, stats);
    }
    if (result == SCAN_OK && job->progress.report != NULL) {
        job->progress.report(job->progress.context, 0, stats->tracks);
    }
    if (result == SCAN_OK) {
        result = read_playlists(state, job);
    }
    if (result != SCAN_OK) {
        return result;
    }
    return builder_result(
        library_builder_finish(&state->builder, job->sink, job->capacity, &stats->length));
}
