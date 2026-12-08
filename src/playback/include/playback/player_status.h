#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hal/audio.h"
#include "playback/play_queue.h"

typedef enum PlayerState {
    PLAYER_IDLE,
    PLAYER_PLAYING,
    PLAYER_PAUSED
} PlayerState;

typedef struct PlaybackLocation {
    char path[PLAYER_PATH_CAPACITY];
    char source[PLAYER_PATH_CAPACITY];
    uint32_t position_ms;
    uint16_t entry;
} PlaybackLocation;

typedef struct PlayerStatus {
    PlayerState state;
    bool has_track;
    uint32_t track;
    const FileTrack *file;
    const char *source;
    uint16_t entry;
    uint32_t position_ms;
    uint32_t duration_ms;
    uint8_t volume;
    ShuffleMode shuffle;
    RepeatMode repeat;
    PlayQueuePlace place;
    HalAudioFormat format;
    bool spoken;
    uint16_t chapters;
    uint16_t chapter;
} PlayerStatus;
