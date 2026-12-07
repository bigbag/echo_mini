#pragma once

#include "ui/menu_screen.h"

enum {
    HOME_PLAYED,
    HOME_RECENT,
    HOME_FILES,
    HOME_SETTINGS,
    HOME_ITEM_COUNT
};

#ifdef __cplusplus
extern "C" {
#endif

Screen *home_screen_init(MenuScreen *menu, MenuScene *scene, const MenuItem *items,
                         const Theme *theme);

#ifdef __cplusplus
}
#endif
