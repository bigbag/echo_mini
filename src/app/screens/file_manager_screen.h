#pragma once

#include "engine/player.h"
#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/toast.h"

enum {
    FILE_MANAGER_ROWS = 11,
    FILE_MANAGER_LABEL_BYTES = 96,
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
    BrowseQuery cue;
    char path[PLAYER_PATH_CAPACITY];
    char labels[FILE_MANAGER_ROWS][FILE_MANAGER_LABEL_BYTES];
    bool directories[FILE_MANAGER_ROWS];
    int parents[FILE_MANAGER_DEPTH];
    int depth;
    int count;
    int first;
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
