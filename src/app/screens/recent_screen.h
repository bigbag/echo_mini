#pragma once

#include "engine/recent_store.h"
#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/toast.h"

typedef struct RecentConfig {
    const RecentStore *store;
    Player *player;
    Screen *now_playing;
    const Theme *theme;
    Toast *toast;
} RecentConfig;

typedef struct RecentScreen {
    Screen screen;
    RecentConfig config;
    ListModel model;
    ListView list;
    uint32_t now_ms;
    uint32_t selected_folder;
    bool selection_known;
} RecentScreen;

#ifdef __cplusplus
extern "C" {
#endif

Screen *recent_screen_init(RecentScreen *recent, RecentConfig config);

#ifdef __cplusplus
}
#endif
