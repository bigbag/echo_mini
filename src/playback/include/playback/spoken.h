#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "library/spoken_path.h"

enum {
    SPOKEN_JUMP_FORWARD_MS = 30000,
    SPOKEN_JUMP_BACK_MS = 15000,
    SPOKEN_FINISH_MARGIN_MS = 30000,
    SPOKEN_FINISH_DIVISOR = 10
};

#ifdef __cplusplus
extern "C" {
#endif

uint32_t spoken_track_key(const char *path);
uint32_t spoken_bookmark_key(const char *path);
bool spoken_near_end(uint32_t position_ms, uint32_t duration_ms);

#ifdef __cplusplus
}
#endif
