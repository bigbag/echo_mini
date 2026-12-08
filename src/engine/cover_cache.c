#include "engine/cover_cache.h"

#include <string.h>

#include "hal/audio.h"
#include "hal/storage.h"
#include "hal/system.h"
#include "image/cover_image.h"
#include "playback/media_memory.h"
#include "tags_internal.h"

static uint32_t generation;

static bool read_file(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    HalFile *file = context;
    hal_audio_service();
    return offset <= file->size && length <= file->size - offset &&
           hal_file_read(*file, offset, buffer, length);
}

static bool same_track(const CoverCache *cache, const FileTrack *file)
{
    return file != NULL && cache->generation == generation &&
           strcmp(cache->path, file->path) == 0 && cache->modified == file->modified &&
           cache->picture.kind == file->picture.kind &&
           cache->picture.offset == file->picture.offset &&
           cache->picture.length == file->picture.length &&
           cache->picture.front == file->picture.front;
}

void cover_cache_open(CoverCache *cache, void *scratch, uint32_t size)
{
    cache->path[0] = '\0';
    cache->full_state = COVER_EMPTY;
    cache->generation = 0;
    cache->scratch = scratch;
    cache->scratch_size = size;
}

void cover_cache_close(CoverCache *cache)
{
    cache->path[0] = '\0';
    cache->full_state = COVER_EMPTY;
}

CoverState cover_cache_full(const CoverCache *cache, const FileTrack *file, Image *image)
{
    if (cache->full_state == COVER_EMPTY || !same_track(cache, file)) {
        return COVER_EMPTY;
    }
    if (cache->full_state == COVER_LOADED) {
        *image = (Image){.pixels = (const Color *)media_memory_pixels(),
                         .width = COVER_FULL_SIZE,
                         .height = COVER_FULL_SIZE};
    }
    return cache->full_state;
}

static bool decode(const CoverCache *cache, ByteSource source, uint32_t offset, uint32_t length)
{
    MediaDecodeState state;
    void *workspace = media_memory_decode_begin(&state);
    if (workspace == NULL) {
        return false;
    }
    ImageSource image = {source.read, source.context, offset, length};
    CoverImageMemory memory = {workspace, MEDIA_MEMORY_WORKSPACE, cache->scratch,
                               cache->scratch_size};
    bool result = cover_image_decode_full(image, memory, hal_audio_service) == COVER_IMAGE_OK;
    media_memory_decode_end(&state);
    return result;
}

static bool embedded(const CoverCache *cache, const FileTrack *file, bool *opened)
{
    HalFile handle;
    *opened = false;
    if (file->picture.kind == TAG_PICTURE_NONE || !hal_file_open(&handle, file->path)) {
        return false;
    }
    bool leased = file->picture.kind == TAG_PICTURE_BASE64_FLAC_BLOCK;
    if (leased && !hal_system_metadata_acquire()) {
        hal_file_close(&handle);
        return false;
    }
    ByteSource source = {.read = read_file, .context = &handle};
    ByteSource picture_source;
    TagPictureReader reader;
    TagPicture picture = file->picture;
    bool ready = tags_open_picture(&reader, source, handle.size, &picture, &picture_source);
    if (ready && file->picture.kind == TAG_PICTURE_RAW) {
        ready = picture.offset <= handle.size && picture.length <= handle.size - picture.offset;
    }
    *opened = ready;
    bool result = ready && decode(cache, picture_source, picture.offset, picture.length);
    if (leased) {
        hal_system_metadata_release();
    }
    hal_file_close(&handle);
    return result;
}

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static bool name_is(const char *name, const char *stem, const char *suffix)
{
    while (*stem != '\0') {
        if (*name == '\0' || lower(*name++) != *stem++) {
            return false;
        }
    }
    while (*suffix != '\0') {
        if (*name == '\0' || lower(*name++) != *suffix++) {
            return false;
        }
    }
    return *name == '\0';
}

static int name_rank(const char *name)
{
    static const char *const stems[] = {"cover", "folder", "front", "albumart"};
    static const char *const suffixes[] = {".jpg", ".jpeg", ".png"};
    for (int stem = 0; stem < 4; stem++) {
        for (int suffix = 0; suffix < 3; suffix++) {
            if (name_is(name, stems[stem], suffixes[suffix])) {
                return stem;
            }
        }
    }
    return 4;
}

static bool sibling(const CoverCache *cache, const FileTrack *file)
{
    char path[PLAYER_PATH_CAPACITY];
    size_t length = strlen(file->path);
    if (length >= sizeof path) {
        return false;
    }
    memcpy(path, file->path, length + 1);
    char *slash = strrchr(path, '/');
    if (slash == NULL) {
        return false;
    }
    if (slash == path) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    HalDir dir;
    if (!hal_dir_open(&dir, path)) {
        return false;
    }
    char best[16] = {0};
    int rank = 4;
    HalDirEntry entry;
    while (hal_dir_next(&dir, &entry)) {
        hal_audio_service();
        if (entry.directory) {
            continue;
        }
        int candidate = name_rank(entry.name);
        if (candidate < rank ||
            (candidate == rank && candidate < 4 && strcmp(entry.name, best) < 0)) {
            rank = candidate;
            strcpy(best, entry.name);
        }
    }
    hal_dir_close(&dir);
    if (rank == 4) {
        return false;
    }
    length = strlen(path);
    size_t name_length = strlen(best);
    bool root = length == 1 && path[0] == '/';
    if (length + !root + name_length >= sizeof path) {
        return false;
    }
    if (!root) {
        path[length++] = '/';
    }
    memcpy(path + length, best, name_length + 1);
    HalFile handle;
    if (!hal_file_open(&handle, path)) {
        return false;
    }
    ByteSource source = {.read = read_file, .context = &handle};
    bool result = decode(cache, source, 0, handle.size);
    hal_file_close(&handle);
    return result;
}

bool cover_cache_load_full(CoverCache *cache, const FileTrack *file)
{
    if (file == NULL) {
        return false;
    }
    Image ignored;
    if (cover_cache_full(cache, file, &ignored) != COVER_EMPTY) {
        return false;
    }
    generation++;
    cache->generation = generation;
    memcpy(cache->path, file->path, sizeof cache->path);
    cache->modified = file->modified;
    cache->picture = file->picture;
    cache->full_state = COVER_MISSING;
    bool opened;
    bool found = embedded(cache, file, &opened);
    if (!opened) {
        found = sibling(cache, file);
    }
    if (found) {
        cache->full_state = COVER_LOADED;
    }
    return true;
}
