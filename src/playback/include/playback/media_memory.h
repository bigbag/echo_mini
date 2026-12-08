#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    MEDIA_MEMORY_PIXELS = 112 * 112 * sizeof(uint16_t),
    MEDIA_MEMORY_WORKSPACE = 112 * 112 * 3 * sizeof(int16_t)
};

typedef struct MediaDecodeState {
    uint64_t saved_page[256];
    bool folder_valid;
} MediaDecodeState;

#ifdef __cplusplus
extern "C" {
#endif

const void *media_memory_pixels(void);
void *media_memory_decode_begin(MediaDecodeState *state);
void media_memory_decode_end(MediaDecodeState *state);

#ifdef __cplusplus
}
#endif
