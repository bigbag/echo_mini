#pragma once

#include "engine/player.h"
#include "hal/storage.h"
#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/toast.h"

enum {
    FILE_MANAGER_ROWS = 11,
    FILE_MANAGER_DEPTH = 32
};

typedef struct FileManagerConfig {
    Player *player;
    Screen *now_playing;
    const Theme *theme;
    Toast *toast;
} FileManagerConfig;

typedef struct FileManagerScreen {
    Screen screen;
    FileManagerConfig config;
    ListModel model;
    ListView list;
    PlayQueue listing;
    bool in_list;
    char path[PLAYER_PATH_CAPACITY];
    char labels[FILE_MANAGER_ROWS][HAL_NAME_CAPACITY];
    bool directories[FILE_MANAGER_ROWS];
    int parents[FILE_MANAGER_DEPTH];
    int depth;
    int count;
    int first;
    int loaded;
    bool readable;
    uint32_t now_ms;
} FileManagerScreen;

#ifdef __cplusplus
extern "C" {
#endif

Screen *file_manager_screen_init(FileManagerScreen *files, FileManagerConfig config);

#ifdef __cplusplus
}
#endif
