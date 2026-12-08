#include "library/library_builder.h"

#include <stddef.h>

#include "builder_internal.h"
#include "core/hash.h"
#include "library/library.h"
#include "library/spoken_path.h"

enum {
    ROW_BUFFER = 64 * BUILDER_ROW_SIZE,
    FOLDER_BUFFER = 64 * BUILDER_FOLDER_SIZE,
    HEAP_BUFFER = 4096,
    ROW_CACHE_BLOCK = 4096,
    ROW_CACHE_BLOCKS = 4,
    FOLDER_CACHE_BLOCK = 1024,
    FOLDER_CACHE_BLOCKS = 4,
    HEAP_CACHE_BLOCK = 4096,
    HEAP_CACHE_BLOCKS = 4,
    PLAYLIST_NAME_BYTES = BUILDER_MAX_PLAYLISTS * BUILDER_TEXT_CAPACITY,
    PLAYLIST_LINK_BYTES = 2 * 1024 * 1024,
    LINK_BUFFER = 1024,
    NAME_BUFFER = 1024,
    FOLDER_ENTRY_BYTES = 14,
    MINIMUM_FOLDERS = 64
};

#define SECOND_SEED (HASH_START ^ UINT32_C(0x5BD1E995))

static BuilderResult outcome(const BuilderState *state)
{
    if (state->store.io_failed) {
        return BUILDER_WRITE_FAILED;
    }
    if (state->store.failed) {
        return BUILDER_NO_ROOM;
    }
    if (state->arena.failed) {
        return BUILDER_OUT_OF_MEMORY;
    }
    return state->error;
}

static BuilderState *state_of(const LibraryBuilder *builder)
{
    return builder->state;
}

static bool write_folder_row(BuilderState *state, uint32_t name, uint32_t length, uint32_t parent)
{
    uint8_t bytes[BUILDER_FOLDER_SIZE];
    FolderRow row = {.name = name, .length = (uint16_t)length, .parent = (uint16_t)parent};
    builder_folder_encode(&row, bytes);
    return out_put(&state->scan->folders, bytes, sizeof bytes);
}

static bool open_folder_table(BuilderState *state)
{
    ScanTime *scan = state->scan;
    uint32_t budget = arena_left(&state->arena) / 4 * 3;
    uint32_t slots = 16;
    uint32_t capacity = 0;
    for (uint32_t candidate = 16; candidate <= BUILDER_MAX_INDEX + 1u; candidate *= 2) {
        uint32_t loaded = candidate / 4 * 3;
        uint32_t affordable = budget > candidate * 2 ? (budget - candidate * 2) / 10 : 0;
        uint32_t usable = loaded < affordable ? loaded : affordable;
        if (usable > capacity) {
            capacity = usable;
            slots = candidate;
        }
    }
    capacity = capacity < BUILDER_MAX_INDEX ? capacity : BUILDER_MAX_INDEX;
    if (capacity < MINIMUM_FOLDERS) {
        state->arena.failed = true;
        return false;
    }
    scan->folder_first = arena_take(&state->arena, capacity * 4);
    scan->folder_second = arena_take(&state->arena, capacity * 4);
    scan->folder_parent = arena_take(&state->arena, capacity * 2);
    scan->folder_slots = arena_take(&state->arena, slots * 2);
    scan->folder_capacity = capacity;
    scan->folder_mask = slots - 1;
    if (state->arena.failed) {
        return false;
    }
    for (uint32_t slot = 0; slot < slots; slot++) {
        scan->folder_slots[slot] = 0;
    }
    return true;
}

static uint32_t folder_hash(uint32_t seed, uint32_t parent, const char *name, uint32_t length)
{
    uint8_t prefix[2] = {(uint8_t)parent, (uint8_t)(parent >> 8)};
    return hash_update(hash_update(seed, prefix, sizeof prefix), name, length);
}

static uint32_t find_folder(const ScanTime *scan, uint32_t parent, uint32_t first, uint32_t second)
{
    for (uint32_t probe = 0; probe <= scan->folder_mask; probe++) {
        uint32_t slot = scan->folder_slots[(first + probe) & scan->folder_mask];
        if (slot == 0) {
            return BUILDER_UNSET;
        }
        uint32_t node = slot - 1u;
        if (scan->folder_parent[node] == parent && scan->folder_first[node] == first &&
            scan->folder_second[node] == second) {
            return node;
        }
    }
    return BUILDER_UNSET;
}

static void remember_folder(ScanTime *scan, uint32_t node, uint32_t parent, uint32_t first,
                            uint32_t second)
{
    scan->folder_first[node] = first;
    scan->folder_second[node] = second;
    scan->folder_parent[node] = (uint16_t)parent;
    for (uint32_t probe = 0;; probe++) {
        uint16_t *slot = &scan->folder_slots[(first + probe) & scan->folder_mask];
        if (*slot == 0) {
            *slot = (uint16_t)(node + 1);
            return;
        }
    }
}

void library_builder_folder_order(LibraryBuilder *builder, FolderOrder order)
{
    BuilderState *state = builder->state;
    if (state != NULL && !state->prepare_done) {
        state->folder_order = order;
    }
}

void library_builder_init(LibraryBuilder *builder, void *memory, uint32_t size,
                          BuilderScratch scratch)
{
    Arena arena;
    arena_init(&arena, memory, size);
    BuilderState *state = arena_take(&arena, (uint32_t)sizeof(BuilderState));
    builder->state = state;
    if (state == NULL) {
        return;
    }
    *state = (BuilderState){.arena = arena, .error = BUILDER_OK, .prepare_done = false};
    store_init(&state->store, scratch, 0);
    state->rows = store_take(&state->store, BUILDER_MAX_INDEX * BUILDER_ROW_SIZE);
    state->folders = store_take(&state->store, BUILDER_MAX_INDEX * BUILDER_FOLDER_SIZE);
    state->heap_start = state->store.end;
    ScanTime *scan = arena_take(&state->arena, (uint32_t)sizeof(ScanTime));
    uint8_t *row_buffer = arena_take(&state->arena, ROW_BUFFER);
    uint8_t *folder_buffer = arena_take(&state->arena, FOLDER_BUFFER);
    uint8_t *heap_buffer = arena_take(&state->arena, HEAP_BUFFER);
    state->scan = scan;
    if (state->arena.failed || state->store.failed) {
        return;
    }
    out_open(&scan->rows, &state->store, state->rows, row_buffer, ROW_BUFFER);
    out_open(&scan->folders, &state->store, state->folders, folder_buffer, FOLDER_BUFFER);
    uint32_t heap_size = scratch.size > state->heap_start ? scratch.size - state->heap_start : 0;
    out_open(&scan->heap, &state->store, (Region){.offset = state->heap_start, .size = heap_size},
             heap_buffer, HEAP_BUFFER);
    if (!open_folder_table(state)) {
        return;
    }
    scan->chain_depth = 0;
    scan->free_row = 0;
    scan->admitted_ready = false;
    scan->chain_path_length = 0;
    for (int field = 0; field < BUILDER_FIELDS; field++) {
        scan->previous_text[field] = BUILDER_UNSET;
        scan->previous_length[field] = 0;
    }
    state->folder_count = 1;
    write_folder_row(state, 0, 0, BUILDER_NONE);
}

static bool same_text(const char *left, const char *right, uint32_t length)
{
    for (uint32_t index = 0; index < length; index++) {
        if (left[index] != right[index]) {
            return false;
        }
    }
    return true;
}

static uint32_t heap_put(BuilderState *state, const char *text, uint32_t length)
{
    uint32_t offset = out_position(&state->scan->heap);
    return out_put(&state->scan->heap, text, length) ? offset : BUILDER_UNSET;
}

static bool store_field(BuilderState *state, int field, const char *text, uint32_t length,
                        TrackRow *row)
{
    ScanTime *scan = state->scan;
    if (length >= BUILDER_TEXT_CAPACITY) {
        state->arena.failed = true;
        return false;
    }
    row->length[field] = (uint16_t)length;
    if (length == 0) {
        row->text[field] = 0;
        return true;
    }
    if (scan->previous_text[field] != BUILDER_UNSET && scan->previous_length[field] == length &&
        same_text(scan->previous[field], text, length)) {
        row->text[field] = scan->previous_text[field];
        return true;
    }
    uint32_t offset = heap_put(state, text, length);
    if (offset == BUILDER_UNSET) {
        return false;
    }
    for (uint32_t index = 0; index < length; index++) {
        scan->previous[field][index] = text[index];
    }
    scan->previous_text[field] = offset;
    scan->previous_length[field] = (uint16_t)length;
    row->text[field] = offset;
    return true;
}

static bool chain_matches(const ScanTime *scan, uint32_t level, const char *name, uint32_t length)
{
    const ChainLevel *chain = &scan->chain[level];
    return chain->length == length && same_text(scan->chain_text + chain->start, name, length);
}

static bool push_folder(BuilderState *state, const char *name, uint32_t length)
{
    ScanTime *scan = state->scan;
    uint32_t start = scan->chain_depth == 0 ? 0
                                            : scan->chain[scan->chain_depth - 1].start +
                                                  scan->chain[scan->chain_depth - 1].length;
    if (scan->chain_depth >= BUILDER_MAX_DEPTH || start + length > BUILDER_TEXT_CAPACITY) {
        state->arena.failed = true;
        return false;
    }
    uint32_t parent = scan->chain_depth == 0 ? 0 : scan->chain[scan->chain_depth - 1].node;
    uint32_t first = folder_hash(HASH_START, parent, name, length);
    uint32_t second = folder_hash(SECOND_SEED, parent, name, length);
    uint32_t node = find_folder(scan, parent, first, second);
    if (node == BUILDER_UNSET) {
        if (state->folder_count >= scan->folder_capacity) {
            state->arena.failed = true;
            return false;
        }
        uint32_t offset = length > 0 ? heap_put(state, name, length) : 0;
        if (offset == BUILDER_UNSET || !write_folder_row(state, offset, length, parent)) {
            return false;
        }
        node = state->folder_count++;
        remember_folder(scan, node, parent, first, second);
    }
    for (uint32_t index = 0; index < length; index++) {
        scan->chain_text[start + index] = name[index];
    }
    scan->chain[scan->chain_depth++] =
        (ChainLevel){.node = (uint16_t)node, .start = (uint16_t)start, .length = (uint16_t)length};
    scan->chain_path_length += length + 1;
    return true;
}

static void pop_to(ScanTime *scan, uint32_t depth)
{
    while (scan->chain_depth > depth) {
        scan->chain_depth--;
        scan->chain_path_length -= scan->chain[scan->chain_depth].length + 1u;
    }
}

static bool place_path(BuilderState *state, const char *path, TrackRow *row)
{
    ScanTime *scan = state->scan;
    uint32_t level = 0;
    const char *start = path;
    for (const char *cursor = path;; cursor++) {
        if (*cursor != '/' && *cursor != '\0') {
            continue;
        }
        uint32_t length = (uint32_t)(cursor - start);
        if (*cursor == '\0') {
            pop_to(scan, level);
            row->folder = level == 0 ? 0 : scan->chain[level - 1].node;
            return store_field(state, BUILDER_FILE, start, length, row);
        }
        if (level < scan->chain_depth && !chain_matches(scan, level, start, length)) {
            pop_to(scan, level);
        }
        if (level >= scan->chain_depth && !push_folder(state, start, length)) {
            return false;
        }
        level++;
        start = cursor + 1;
    }
}

BuilderResult library_builder_add_track(LibraryBuilder *builder, const BuilderTrack *track)
{
    BuilderState *state = state_of(builder);
    if (state == NULL) {
        return BUILDER_OUT_OF_MEMORY;
    }
    if (outcome(state) != BUILDER_OK) {
        return outcome(state);
    }
    if (state->prepare_done) {
        return BUILDER_OUT_OF_MEMORY;
    }
    if (state->track_count >= BUILDER_MAX_INDEX && state->scan->free_row == 0) {
        return BUILDER_TOO_MANY;
    }
    TrackRow row = {.year = track->year,
                    .disc = track->disc,
                    .number = track->number,
                    .spoken = spoken_kind_of(track->path) != SPOKEN_NONE,
                    .guessed = track->album_artist_guessed ? 1 : 0,
                    .chapters = track->chapters,
                    .album_gain_known = track->album_gain_known ? 1 : 0,
                    .track_gain = track->track_gain,
                    .album_gain = track->album_gain,
                    .duration_ms = track->duration_ms,
                    .modified = track->modified,
                    .range = track->range};
    const char *texts[BUILDER_FIELDS - 1] = {track->title, track->artist, track->album_artist,
                                             track->album, track->genre};
    bool stored = place_path(state, track->path, &row);
    for (int field = 0; stored && field < BUILDER_FIELDS - 1; field++) {
        stored = store_field(state, field, texts[field], builder_text_length(texts[field]), &row);
    }
    if (stored && track->cue_path != NULL && track->cue_path[0] != '\0') {
        uint32_t length = builder_text_length(track->cue_path);
        if (length >= BUILDER_TEXT_CAPACITY) {
            state->arena.failed = true;
            stored = false;
        } else {
            row.cue_length = (uint16_t)length;
            row.cue_path = heap_put(state, track->cue_path, length);
            stored = row.cue_path != BUILDER_UNSET;
        }
    }
    uint8_t bytes[BUILDER_ROW_SIZE];
    builder_row_encode(&row, bytes);
    if (!stored) {
        return outcome(state) != BUILDER_OK ? outcome(state) : BUILDER_OUT_OF_MEMORY;
    }
    if (state->scan->free_row != 0) {
        uint32_t index = state->scan->free_row - 1;
        uint8_t previous[BUILDER_ROW_SIZE];
        uint32_t offset = state->rows.offset + index * BUILDER_ROW_SIZE;
        if (!store_read(&state->store, offset, previous, sizeof previous) ||
            !store_write(&state->store, offset, bytes, sizeof bytes)) {
            return outcome(state);
        }
        state->scan->free_row = builder_get32(previous + 52);
    } else {
        if (!out_put(&state->scan->rows, bytes, sizeof bytes)) {
            return outcome(state) != BUILDER_OK ? outcome(state) : BUILDER_OUT_OF_MEMORY;
        }
        state->track_count++;
    }
    uint32_t title = row.length[BUILDER_TITLE];
    state->text_bytes +=
        (title > 0 ? title + 1 : 0) + state->scan->chain_path_length + row.length[BUILDER_FILE] + 1;
    return BUILDER_OK;
}

static bool scan_row(BuilderState *state, uint32_t track, uint8_t *bytes)
{
    return store_read(&state->store, state->rows.offset + track * BUILDER_ROW_SIZE, bytes,
                      BUILDER_ROW_SIZE);
}

static bool scan_path(BuilderState *state, const uint8_t *bytes, char *path)
{
    TrackRow row;
    builder_row_decode(bytes, &row);
    FolderRow folders[BUILDER_MAX_DEPTH];
    uint32_t depth = 0;
    uint16_t node = row.folder;
    while (node != 0) {
        uint8_t raw[BUILDER_FOLDER_SIZE];
        if (depth == BUILDER_MAX_DEPTH ||
            !store_read(&state->store, state->folders.offset + node * BUILDER_FOLDER_SIZE, raw,
                        sizeof raw)) {
            return false;
        }
        builder_folder_decode(raw, &folders[depth]);
        node = folders[depth++].parent;
    }
    uint32_t used = 0;
    while (depth > 0) {
        FolderRow *folder = &folders[--depth];
        if (used + folder->length + 1 >= BUILDER_TEXT_CAPACITY ||
            !store_read(&state->store, folder->name, path + used, folder->length)) {
            return false;
        }
        used += folder->length;
        path[used++] = '/';
    }
    uint32_t length = row.length[BUILDER_FILE];
    if (used + length >= BUILDER_TEXT_CAPACITY ||
        !store_read(&state->store, row.text[BUILDER_FILE], path + used, length)) {
        return false;
    }
    path[used + length] = '\0';
    return true;
}

static bool admitted_index(BuilderState *state)
{
    ScanTime *scan = state->scan;
    if (scan->admitted_ready) {
        return true;
    }
    if (!out_close(&scan->rows) || !out_close(&scan->folders) || !out_close(&scan->heap)) {
        return false;
    }
    uint32_t slots = 1;
    while (slots < state->track_count * 2u) {
        slots *= 2;
    }
    uint32_t bytes = slots * 16;
    uint32_t end = state->store.io.size & ~3u;
    if (bytes > end || end - bytes < out_position(&scan->heap)) {
        state->store.failed = true;
        return false;
    }
    scan->admitted_index = end - bytes;
    scan->admitted_mask = slots - 1;
    scan->admitted_count = state->track_count;
    scan->heap.limit = scan->admitted_index - scan->heap.start;
    uint8_t zero[256] = {0};
    for (uint32_t offset = 0; offset < bytes;) {
        uint32_t length = bytes - offset;
        length = length < sizeof zero ? length : sizeof zero;
        if (!store_write(&state->store, scan->admitted_index + offset, zero, length)) {
            return false;
        }
        offset += length;
    }
    for (uint32_t track = 0; track < scan->admitted_count; track++) {
        uint8_t row[BUILDER_ROW_SIZE];
        char path[BUILDER_TEXT_CAPACITY];
        if (!scan_row(state, track, row) || !scan_path(state, row, path)) {
            return false;
        }
        uint32_t hash = hash_update(HASH_START, path, builder_text_length(path));
        for (uint32_t slot = hash & scan->admitted_mask;; slot = (slot + 1) & scan->admitted_mask) {
            uint8_t entry[16];
            uint32_t address = scan->admitted_index + slot * (uint32_t)sizeof entry;
            if (!store_read(&state->store, address, entry, sizeof entry)) {
                return false;
            }
            if (builder_get32(entry + 4) == 0) {
                builder_put32(entry, hash);
                builder_put32(entry + 4, track + 1);
                builder_put32(entry + 8, builder_get32(row + 4 * BUILDER_FILE));
                builder_put16(entry + 12, builder_get16(row + 36));
                builder_put16(entry + 14, builder_get16(row + 24 + 2 * BUILDER_FILE));
                if (!store_write(&state->store, address, entry, sizeof entry)) {
                    return false;
                }
                break;
            }
        }
    }
    scan->admitted_ready = true;
    return true;
}

BuilderResult library_builder_find_file(LibraryBuilder *builder, const char *path, uint16_t *track)
{
    BuilderState *state = state_of(builder);
    *track = BUILDER_NONE;
    if (state == NULL || state->scan == NULL || state->prepare_done) {
        return BUILDER_OUT_OF_MEMORY;
    }
    if (!admitted_index(state)) {
        return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
    }
    ScanTime *scan = state->scan;
    uint32_t hash = hash_update(HASH_START, path, builder_text_length(path));
    for (uint32_t slot = hash & scan->admitted_mask;; slot = (slot + 1) & scan->admitted_mask) {
        uint8_t entry[16];
        if (!store_read(&state->store, scan->admitted_index + slot * (uint32_t)sizeof entry, entry,
                        sizeof entry)) {
            return outcome(state);
        }
        uint32_t value = builder_get32(entry + 4);
        if (value == 0) {
            return BUILDER_OK;
        }
        if (builder_get32(entry) != hash) {
            continue;
        }
        uint8_t row[BUILDER_ROW_SIZE] = {0};
        builder_put32(row + 4 * BUILDER_FILE, builder_get32(entry + 8));
        builder_put16(row + 36, builder_get16(entry + 12));
        builder_put16(row + 24 + 2 * BUILDER_FILE, builder_get16(entry + 14));
        char candidate[BUILDER_TEXT_CAPACITY];
        if (!scan_path(state, row, candidate)) {
            return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
        }
        uint32_t length = builder_text_length(candidate);
        if (length == builder_text_length(path) && same_text(candidate, path, length)) {
            if ((value & UINT32_C(0x80000000)) == 0) {
                *track = (uint16_t)(value - 1);
            }
            return BUILDER_OK;
        }
    }
}

BuilderResult library_builder_file_modified(LibraryBuilder *builder, uint16_t track,
                                            uint32_t *modified)
{
    BuilderState *state = state_of(builder);
    if (state == NULL || state->scan == NULL || !state->scan->admitted_ready ||
        track >= state->scan->admitted_count) {
        return BUILDER_OUT_OF_MEMORY;
    }
    uint8_t row[BUILDER_ROW_SIZE];
    if (!scan_row(state, track, row)) {
        return outcome(state);
    }
    *modified = builder_get32(row + 68);
    return BUILDER_OK;
}

BuilderResult library_builder_replace_file(LibraryBuilder *builder, uint16_t track)
{
    BuilderState *state = state_of(builder);
    if (state == NULL || state->scan == NULL || !state->scan->admitted_ready ||
        track >= state->scan->admitted_count) {
        return BUILDER_OUT_OF_MEMORY;
    }
    uint8_t row[BUILDER_ROW_SIZE];
    if (!scan_row(state, track, row)) {
        return outcome(state);
    }
    if ((row[42] & BUILDER_ROW_SUPPRESSED_BIT) != 0) {
        return BUILDER_OUT_OF_MEMORY;
    }
    char path[BUILDER_TEXT_CAPACITY];
    if (!scan_path(state, row, path)) {
        return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
    }
    ScanTime *scan = state->scan;
    uint32_t hash = hash_update(HASH_START, path, builder_text_length(path));
    for (uint32_t slot = hash & scan->admitted_mask;; slot = (slot + 1) & scan->admitted_mask) {
        uint8_t entry[16];
        uint32_t address = scan->admitted_index + slot * (uint32_t)sizeof entry;
        if (!store_read(&state->store, address, entry, sizeof entry)) {
            return outcome(state);
        }
        if (builder_get32(entry + 4) == (uint32_t)track + 1) {
            builder_put32(entry + 4, ((uint32_t)track + 1) | UINT32_C(0x80000000));
            if (!store_write(&state->store, address, entry, sizeof entry)) {
                return outcome(state);
            }
            break;
        }
        if (builder_get32(entry + 4) == 0) {
            return BUILDER_OUT_OF_MEMORY;
        }
    }
    builder_put32(row + 52, scan->free_row);
    row[42] |= BUILDER_ROW_SUPPRESSED_BIT;
    if (!store_write(&state->store, state->rows.offset + track * BUILDER_ROW_SIZE, row,
                     sizeof row)) {
        return outcome(state);
    }
    scan->free_row = (uint32_t)track + 1;
    return BUILDER_OK;
}

static bool compact_tracks(BuilderState *state)
{
    if (!state->scan->admitted_ready) {
        return true;
    }
    uint32_t kept = 0;
    state->text_bytes = 0;
    for (uint32_t track = 0; track < state->track_count; track++) {
        uint8_t bytes[BUILDER_ROW_SIZE];
        if (!scan_row(state, track, bytes)) {
            return false;
        }
        if ((bytes[42] & BUILDER_ROW_SUPPRESSED_BIT) != 0) {
            continue;
        }
        char path[BUILDER_TEXT_CAPACITY];
        if (!scan_path(state, bytes, path)) {
            return false;
        }
        TrackRow row;
        builder_row_decode(bytes, &row);
        uint32_t title = row.length[BUILDER_TITLE];
        state->text_bytes += (title ? title + 1 : 0) + builder_text_length(path) + 1;
        if (kept != track &&
            !store_write(&state->store, state->rows.offset + kept * BUILDER_ROW_SIZE, bytes,
                         sizeof bytes)) {
            return false;
        }
        kept++;
    }
    state->track_count = kept;
    state->scan->rows.written = kept * BUILDER_ROW_SIZE;
    return true;
}

static bool finish_scan(BuilderState *state, uint32_t scan_mark)
{
    ScanTime *scan = state->scan;
    bool closed = out_close(&scan->rows) && out_close(&scan->folders) && out_close(&scan->heap) &&
                  compact_tracks(state);
    state->store.end = (out_position(&scan->heap) + 3) & ~3u;
    state->scan = NULL;
    state->arena.used = scan_mark;
    return closed;
}

static bool open_caches(BuilderState *state, Prepared *prepared)
{
    return cache_init(&prepared->rows, &state->store, &state->arena, ROW_CACHE_BLOCK,
                      ROW_CACHE_BLOCKS) &&
           cache_init(&prepared->folders, &state->store, &state->arena, FOLDER_CACHE_BLOCK,
                      FOLDER_CACHE_BLOCKS) &&
           cache_init(&prepared->heap, &state->store, &state->arena, HEAP_CACHE_BLOCK,
                      HEAP_CACHE_BLOCKS);
}

static bool open_playlists(BuilderState *state, Prepared *prepared)
{
    prepared->playlists =
        arena_take(&state->arena, BUILDER_MAX_PLAYLISTS * (uint32_t)sizeof(PlaylistRow));
    uint8_t *name_buffer = arena_take(&state->arena, NAME_BUFFER);
    uint8_t *link_buffer = arena_take(&state->arena, LINK_BUFFER);
    prepared->playlist_names = store_take(&state->store, PLAYLIST_NAME_BYTES);
    prepared->playlist_links = store_take(&state->store, PLAYLIST_LINK_BYTES);
    if (state->arena.failed || state->store.failed) {
        return false;
    }
    out_open(&prepared->playlist_name_out, &state->store, prepared->playlist_names, name_buffer,
             NAME_BUFFER);
    out_open(&prepared->playlist_link_out, &state->store, prepared->playlist_links, link_buffer,
             LINK_BUFFER);
    prepared->playlist_count = 0;
    prepared->playlist_link_count = 0;
    return true;
}

static bool cue_row(BuilderState *state, Prepared *prepared, uint32_t position, TrackRow *row)
{
    return builder_read_row(&prepared->rows, state, prepared->positions[position], row);
}

static bool cue_slot(BuilderState *state, Prepared *prepared, const char *path, uint32_t length,
                     uint32_t *address, uint32_t *head)
{
    uint32_t hash = hash_update(HASH_START, path, length);
    for (uint32_t slot = hash & prepared->cue_mask;; slot = (slot + 1) & prepared->cue_mask) {
        uint8_t entry[8];
        *address = prepared->cue_table.offset + slot * (uint32_t)sizeof entry;
        if (!store_read(&state->store, *address, entry, sizeof entry)) {
            return false;
        }
        *head = builder_get32(entry + 4);
        if (*head == 0) {
            return true;
        }
        if (builder_get32(entry) != hash) {
            continue;
        }
        TrackRow row;
        char text[BUILDER_TEXT_CAPACITY];
        if (!cue_row(state, prepared, *head - 1, &row) ||
            !builder_read_text(&prepared->heap, row.cue_path, row.cue_length, text)) {
            return false;
        }
        if (row.cue_length == length && same_text(path, text, length)) {
            return true;
        }
    }
}

static bool cue_link_read(BuilderState *state, Prepared *prepared, uint32_t position,
                          uint32_t *next)
{
    uint8_t bytes[4];
    if (!store_read(&state->store, prepared->cue_next.offset + position * 4, bytes, sizeof bytes)) {
        return false;
    }
    *next = builder_get32(bytes);
    return true;
}

static bool cue_link_write(BuilderState *state, uint32_t address, uint32_t next)
{
    uint8_t bytes[4];
    builder_put32(bytes, next);
    return store_write(&state->store, address, bytes, sizeof bytes);
}

static bool index_cues(BuilderState *state, Prepared *prepared)
{
    prepared->cue_table = (Region){0};
    uint32_t count = 0;
    for (uint32_t position = 0; position < state->track_count; position++) {
        TrackRow row;
        if (!cue_row(state, prepared, position, &row)) {
            return false;
        }
        count += row.cue_length != 0;
    }
    if (count == 0) {
        return true;
    }
    uint32_t slots = 1;
    while (slots < count * 2u) {
        slots *= 2;
    }
    prepared->cue_table = store_take(&state->store, slots * 8);
    prepared->cue_next = store_take(&state->store, state->track_count * 4);
    prepared->cue_mask = slots - 1;
    if (state->store.failed) {
        return false;
    }
    uint8_t zero[256] = {0};
    for (uint32_t offset = 0; offset < prepared->cue_table.size;) {
        uint32_t length = prepared->cue_table.size - offset;
        length = length < sizeof zero ? length : sizeof zero;
        if (!store_write(&state->store, prepared->cue_table.offset + offset, zero, length)) {
            return false;
        }
        offset += length;
    }
    for (uint32_t position = 0; position < state->track_count; position++) {
        TrackRow row;
        if (!cue_row(state, prepared, position, &row)) {
            return false;
        }
        if (row.cue_length == 0) {
            continue;
        }
        char path[BUILDER_TEXT_CAPACITY];
        if (!builder_read_text(&prepared->heap, row.cue_path, row.cue_length, path)) {
            return false;
        }
        uint32_t address, head;
        if (!cue_slot(state, prepared, path, row.cue_length, &address, &head)) {
            return false;
        }
        if (head == 0) {
            uint8_t entry[8];
            builder_put32(entry, hash_update(HASH_START, path, row.cue_length));
            builder_put32(entry + 4, position + 1);
            if (!store_write(&state->store, address, entry, sizeof entry) ||
                !cue_link_write(state, prepared->cue_next.offset + position * 4, 0)) {
                return false;
            }
            continue;
        }
        uint32_t link_address = address + 4;
        uint32_t next = head;
        while (next != 0) {
            TrackRow other;
            if (!cue_row(state, prepared, next - 1, &other)) {
                return false;
            }
            if (row.number < other.number) {
                break;
            }
            link_address = prepared->cue_next.offset + (next - 1) * 4;
            if (!cue_link_read(state, prepared, next - 1, &next)) {
                return false;
            }
        }
        if (!cue_link_write(state, prepared->cue_next.offset + position * 4, next) ||
            !cue_link_write(state, link_address, position + 1)) {
            return false;
        }
    }
    return true;
}

BuilderResult library_builder_prepare(LibraryBuilder *builder)
{
    BuilderState *state = state_of(builder);
    if (state == NULL) {
        return BUILDER_OUT_OF_MEMORY;
    }
    if (state->prepare_done) {
        return state->prepare_result;
    }
    state->prepare_done = true;
    state->prepare_result = outcome(state);
    if (state->prepare_result != BUILDER_OK || state->scan == NULL) {
        return state->prepare_result;
    }
    uint32_t scan_mark = (uint32_t)((uint8_t *)state->scan - state->arena.base);
    bool ready = finish_scan(state, scan_mark);
    Prepared *prepared = arena_take(&state->arena, (uint32_t)sizeof(Prepared));
    state->prepared = prepared;
    ready = ready && prepared != NULL && open_caches(state, prepared) &&
            builder_guess_album_artists(state, prepared) && builder_rank(state, prepared) &&
            builder_model(state, prepared) && open_playlists(state, prepared) &&
            builder_index_paths(state, prepared) && index_cues(state, prepared);
    state->prepare_result = outcome(state);
    if (!ready && state->prepare_result == BUILDER_OK) {
        state->prepare_result = BUILDER_OUT_OF_MEMORY;
    }
    return state->prepare_result;
}

BuilderResult library_builder_begin_playlist(LibraryBuilder *builder, const char *name,
                                             const char *folder)
{
    BuilderResult result = library_builder_prepare(builder);
    if (result != BUILDER_OK) {
        return result;
    }
    BuilderState *state = state_of(builder);
    Prepared *prepared = state->prepared;
    if (prepared->playlist_count >= BUILDER_MAX_PLAYLISTS) {
        return BUILDER_TOO_MANY;
    }
    uint32_t length = builder_text_length(name);
    uint32_t folder_length = builder_text_length(folder);
    if (length >= BUILDER_TEXT_CAPACITY || folder_length >= BUILDER_TEXT_CAPACITY) {
        return BUILDER_OUT_OF_MEMORY;
    }
    uint32_t offset = out_position(&prepared->playlist_name_out);
    if (!out_put(&prepared->playlist_name_out, name, length)) {
        return outcome(state);
    }
    for (uint32_t index = 0; index <= folder_length; index++) {
        prepared->playlist_folder[index] = folder[index];
    }
    prepared->playlists[prepared->playlist_count++] =
        (PlaylistRow){.name = offset,
                      .length = (uint16_t)length,
                      .reserved = 0,
                      .first_link = prepared->playlist_link_count,
                      .count = 0};
    return BUILDER_OK;
}

static BuilderResult append_playlist_track(BuilderState *state, uint32_t position)
{
    Prepared *prepared = state->prepared;
    uint8_t bytes[2];
    builder_put16(bytes, position);
    if (!out_put(&prepared->playlist_link_out, bytes, sizeof bytes)) {
        return outcome(state);
    }
    prepared->playlist_link_count++;
    prepared->playlists[prepared->playlist_count - 1].count++;
    return BUILDER_OK;
}

BuilderResult library_builder_begin_cue_playlist(LibraryBuilder *builder, const char *name,
                                                 const char *folder, const char *cue_path)
{
    BuilderResult result = library_builder_prepare(builder);
    if (result != BUILDER_OK) {
        return result;
    }
    BuilderState *state = state_of(builder);
    Prepared *prepared = state->prepared;
    uint32_t address, head;
    if (prepared->cue_table.size == 0 ||
        !cue_slot(state, prepared, cue_path, builder_text_length(cue_path), &address, &head) ||
        head == 0) {
        return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
    }
    result = library_builder_begin_playlist(builder, name, folder);
    if (result != BUILDER_OK) {
        return result;
    }
    prepared->playlists[prepared->playlist_count - 1].reserved = LIBRARY_GROUP_CUE;
    while (head != 0 && result == BUILDER_OK) {
        result = append_playlist_track(state, head - 1);
        if (!cue_link_read(state, prepared, head - 1, &head)) {
            return outcome(state);
        }
    }
    return result;
}

BuilderResult library_builder_playlist_entry(LibraryBuilder *builder, const char *entry)
{
    BuilderState *state = state_of(builder);
    if (state == NULL || !state->prepare_done || state->prepare_result != BUILDER_OK ||
        state->prepared->playlist_count == 0) {
        return BUILDER_OUT_OF_MEMORY;
    }
    Prepared *prepared = state->prepared;
    uint32_t position = builder_resolve_entry(state, prepared, prepared->playlist_folder, entry);
    if (outcome(state) != BUILDER_OK) {
        return outcome(state);
    }
    if (position == BUILDER_UNSET) {
        return BUILDER_OK;
    }
    TrackRow row;
    if (!cue_row(state, prepared, position, &row)) {
        return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
    }
    if (row.cue_length == 0) {
        return append_playlist_track(state, position);
    }
    char path[BUILDER_TEXT_CAPACITY];
    char filename[BUILDER_TEXT_CAPACITY];
    if (!builder_read_text(&prepared->heap, row.cue_path, row.cue_length, path) ||
        !builder_read_text(&prepared->heap, row.text[BUILDER_FILE], row.length[BUILDER_FILE],
                           filename)) {
        return outcome(state) == BUILDER_OK ? BUILDER_OUT_OF_MEMORY : outcome(state);
    }
    uint32_t address, head;
    if (!cue_slot(state, prepared, path, row.cue_length, &address, &head)) {
        return outcome(state);
    }
    while (head != 0) {
        TrackRow item;
        if (!cue_row(state, prepared, head - 1, &item)) {
            return outcome(state);
        }
        if (item.folder == row.folder && item.length[BUILDER_FILE] == row.length[BUILDER_FILE]) {
            char candidate[BUILDER_TEXT_CAPACITY];
            if (!builder_read_text(&prepared->heap, item.text[BUILDER_FILE],
                                   item.length[BUILDER_FILE], candidate)) {
                return outcome(state);
            }
            if (same_text(filename, candidate, row.length[BUILDER_FILE])) {
                BuilderResult result = append_playlist_track(state, head - 1);
                if (result != BUILDER_OK) {
                    return result;
                }
            }
        }
        if (!cue_link_read(state, prepared, head - 1, &head)) {
            return outcome(state);
        }
    }
    return BUILDER_OK;
}

BuilderResult library_builder_finish(LibraryBuilder *builder, ByteSink sink, uint32_t capacity,
                                     uint32_t *length)
{
    BuilderResult result = library_builder_prepare(builder);
    if (result != BUILDER_OK) {
        return result;
    }
    BuilderState *state = state_of(builder);
    Prepared *prepared = state->prepared;
    if (!out_close(&prepared->playlist_name_out) || !out_close(&prepared->playlist_link_out)) {
        return outcome(state);
    }
    result = builder_encode(state, prepared, sink, capacity, length);
    return result != BUILDER_OK ? result : outcome(state);
}
