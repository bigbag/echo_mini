#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gfx/canvas.h"

typedef struct FrameDiff {
    uint32_t *hashes;
    int rows;
} FrameDiff;

#ifdef __cplusplus
extern "C" {
#endif

void frame_diff_init(FrameDiff *diff, uint32_t *hashes, int rows);
void frame_diff_forget(FrameDiff *diff);
bool frame_diff_changed(FrameDiff *diff, Rect strip, const Color *pixels, Rect *changed);

#ifdef __cplusplus
}
#endif
