#pragma once

#include <stdint.h>

enum {
    AUDIO_CD_FRAMES_PER_SECOND = 75
};

typedef struct AudioRange {
    uint32_t start_cd_frame;
    uint32_t end_cd_frame;
} AudioRange;

static inline uint32_t audio_cd_frames_ms(uint32_t frames)
{
    return (uint32_t)((uint64_t)frames * 1000 / AUDIO_CD_FRAMES_PER_SECOND);
}
