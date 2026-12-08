#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "playback/player_status.h"

enum {
    RESUME_STATE_SIZE = 4 + 4 + 4 + 2 * PLAYER_PATH_CAPACITY + 4 + 2 + 4
};

typedef struct ResumeState {
    PlaybackLocation location;
    uint32_t sequence;
} ResumeState;

#ifdef __cplusplus
extern "C" {
#endif

void resume_state_encode(const ResumeState *state, uint8_t *bytes);
bool resume_state_decode(const uint8_t *bytes, uint32_t length, ResumeState *state);

#ifdef __cplusplus
}
#endif
