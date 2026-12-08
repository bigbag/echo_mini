#pragma once

#include <stdbool.h>

#include "core/power_policy.h"
#include "diagnostics_values.h"
#include "engine/cover_cache.h"
#include "engine/player.h"
#include "engine/settings_store.h"
#include "hal/audio.h"
#include "screens/bluetooth_screen.h"
#include "screens/date_time_screen.h"
#include "screens/equalizer_screen.h"
#include "screens/file_manager_screen.h"
#include "screens/home_screen.h"
#include "screens/now_playing_screen.h"
#include "screens/recent_screen.h"
#include "screens/test_pattern_screen.h"
#include "screens/up_next_screen.h"
#include "settings/settings.h"
#include "settings_screens.h"
#include "ui/menu_screen.h"
#include "ui/message_screen.h"
#include "ui/toast.h"

enum {
    DIAGNOSTICS_ITEM_COUNT = 23,
    START_PATH_CAPACITY = 2
};

typedef struct AppOptions {
    bool show_frame_time;
    bool ignore_power_taps;
} AppOptions;

typedef struct ClockOption {
    bool failed;
} ClockOption;

typedef struct Core1AccelOption {
    bool run;
    HalCore1Accel result;
} Core1AccelOption;

typedef struct AppScreens {
    MenuScreen home;
    MenuScene home_scene;
    SettingsScreens settings;
    MenuScreen diagnostics;
    NowPlayingScreen now_playing;
    UpNextScreen up_next;
    FileManagerScreen files;
    RecentScreen recent;
    TestPatternScreen test_pattern;
    BluetoothScreen bluetooth;
    EqualizerScreen equalizer;
    DateTimeScreen date_time;
    ClockOption clock;
    Core1AccelOption core1_accel;
    MenuItem home_items[HOME_ITEM_COUNT];
    MenuItem diagnostics_items[DIAGNOSTICS_ITEM_COUNT];
} AppScreens;

typedef struct AppScreensContext {
    AppOptions *options;
    const Theme *theme;
    Player *player;
    SettingsStore *settings;
    PowerPolicy *power;
    Toast *toast;
    CoverCache *covers;
    const RecentStore *recent;
    BluetoothLink *bluetooth;
    EqualizerStore *equalizer;
    ClockStore *clock;
} AppScreensContext;

#ifdef __cplusplus
extern "C" {
#endif

Screen *app_screens_init(AppScreens *screens, AppScreensContext context);
MenuItem app_screens_open_item(const char *label, Screen *target);
Screen *app_screens_build_menu(MenuScreen *menu, const char *title, const MenuItem *items,
                               int count, const Theme *theme);
void diagnostics_menu_build(AppScreens *screens, AppOptions *options, const Theme *theme);
int app_screens_start_path(AppScreens *screens, StartScreen start, Screen **path);

#ifdef __cplusplus
}
#endif
