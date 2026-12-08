#pragma once

#include <stdint.h>

#include "engine/player.h"
#include "screens/now_playing_screen.h"
#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/theme.h"

enum {
    UP_NEXT_ROWS = 11,
    UP_NEXT_LABEL_CAPACITY = 128,
    UP_NEXT_DETAIL_CAPACITY = 64
};

typedef struct UpNextConfig {
    const Theme *theme;
    Player *player;
    NowPlayingScreen *now_playing;
} UpNextConfig;

typedef struct UpNextScreen {
    Screen screen;
    UpNextConfig config;
    ListModel model;
    ListView list;
    int count;
    bool chapters;
    uint32_t chapter_track;
    uint16_t queue_position;
    uint16_t queue_count;
    uint32_t queue_seed;
    RepeatMode repeat;
    ShuffleMode shuffle;
    PlayerState state;
    int rows_first;
    int rows_count;
    char labels[UP_NEXT_ROWS][UP_NEXT_LABEL_CAPACITY];
    char details[UP_NEXT_ROWS][UP_NEXT_DETAIL_CAPACITY];
    uint32_t now_ms;
} UpNextScreen;

#ifdef __cplusplus
extern "C" {
#endif

Screen *up_next_screen_init(UpNextScreen *up_next, UpNextConfig config);

#ifdef __cplusplus
}
#endif
