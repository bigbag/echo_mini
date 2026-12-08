#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gfx/image.h"
#include "playback/file_track.h"

enum {
    COVER_FULL_SIZE = 112,
    COVER_FULL_PIXELS = COVER_FULL_SIZE * COVER_FULL_SIZE
};

typedef enum CoverState {
    COVER_EMPTY,
    COVER_LOADED,
    COVER_MISSING
} CoverState;

typedef struct CoverCache {
    char path[PLAYER_PATH_CAPACITY];
    uint32_t modified;
    TagPicture picture;
    CoverState full_state;
    uint32_t generation;
    void *scratch;
    uint32_t scratch_size;
} CoverCache;

#ifdef __cplusplus
extern "C" {
#endif

void cover_cache_open(CoverCache *cache, void *scratch, uint32_t size);
void cover_cache_close(CoverCache *cache);
bool cover_cache_load_full(CoverCache *cache, const FileTrack *file);
CoverState cover_cache_full(const CoverCache *cache, const FileTrack *file, Image *image);

#ifdef __cplusplus
}
#endif
