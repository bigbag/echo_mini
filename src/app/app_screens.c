#include "app_screens.h"
#include "core/resident.h"

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"
#include "diagnostics_values.h"
#include "hal/storage.h"

MenuItem app_screens_open_item(const char *label, Screen *target)
{
    return (MenuItem){.label = label,
                      .select = menu_open_screen,
                      .context = target,
                      .value = NULL,
                      .opens = true};
}

Screen *app_screens_build_menu(MenuScreen *menu, const char *title, const MenuItem *items,
                               int count, const Theme *theme)
{
    return menu_screen_init(
        menu, (MenuConfig){.title = title, .items = items, .item_count = count, .theme = theme});
}

static void build_settings(AppScreens *screens, AppScreensContext context)
{
    SettingsContext settings = {
        .store = context.settings,
        .player = context.player,
        .power = context.power,
        .toast = context.toast,
        .bluetooth = &screens->bluetooth,
        .equalizer = &screens->equalizer,
        .date_time = &screens->date_time,
        .diagnostics = &screens->diagnostics.screen,
        .sleep_option = 0,
    };
    DateTimeConfig date_time = {.clock = context.clock,
                                .store = context.settings,
                                .toast = context.toast,
                                .theme = context.theme};
    date_time_screen_init(&screens->date_time, date_time);
    settings_screens_init(&screens->settings, settings, context.theme);
}

static void build_home(AppScreens *screens, AppScreensContext context)
{
    file_manager_screen_init(&screens->files,
                             (FileManagerConfig){.player = context.player,
                                                 .now_playing = &screens->now_playing.screen,
                                                 .theme = context.theme,
                                                 .toast = context.toast});
    recent_screen_init(&screens->recent, (RecentConfig){.store = context.recent,
                                                        .player = context.player,
                                                        .now_playing = &screens->now_playing.screen,
                                                        .theme = context.theme,
                                                        .toast = context.toast});
    screens->home_items[HOME_PLAYED] =
        app_screens_open_item("Played", &screens->now_playing.screen);
    screens->home_items[HOME_RECENT] = app_screens_open_item("Recent", &screens->recent.screen);
    screens->home_items[HOME_FILES] = app_screens_open_item("File manager", &screens->files.screen);
    screens->home_items[HOME_SETTINGS] =
        app_screens_open_item(i18n_text(STR_MENU_SETTINGS), &screens->settings.menu.screen);
    home_screen_init(&screens->home, &screens->home_scene, screens->home_items, context.theme);
}

ECHO_STARTUP_CODE Screen *app_screens_init(AppScreens *screens, AppScreensContext context)
{
    const Theme *theme = context.theme;
    UpNextConfig up_next = {
        .theme = theme, .player = context.player, .now_playing = &screens->now_playing};
    NowPlayingConfig now_playing = {.player = context.player,
                                    .theme = theme,
                                    .covers = context.covers,
                                    .up_next = up_next_screen_init(&screens->up_next, up_next),
                                    .options = context.settings->settings.options};
    EqualizerConfig equalizer = {
        .store = context.equalizer, .toast = context.toast, .theme = theme};
    now_playing.equalizer = equalizer_screen_init(&screens->equalizer, equalizer);
    bluetooth_screen_init(&screens->bluetooth, context.bluetooth, theme);
    now_playing_screen_init(&screens->now_playing, now_playing);
    build_settings(screens, context);
    diagnostics_menu_build(screens, context.options, theme);
    build_home(screens, context);
    return &screens->home.screen;
}

static bool resume_file_available(const AppScreens *screens)
{
    const NowPlayingConfig *playing = &screens->now_playing.config;
    PlayerStatus status = player_status(playing->player);
    if (!status.has_track || status.file == NULL) {
        return false;
    }
    HalFile file;
    if (!hal_file_open(&file, status.file->path)) {
        return false;
    }
    hal_file_close(&file);
    return true;
}

int app_screens_start_path(AppScreens *screens, StartScreen start, Screen **path)
{
    if (start == START_FILES) {
        list_view_select(&screens->home.list, HOME_FILES, 0);
        path[0] = &screens->files.screen;
        return 1;
    }
    if (start == START_NOW_PLAYING || start == START_MAIN_MENU) {
        if (!resume_file_available(screens)) {
            return 0;
        }
        path[0] = &screens->now_playing.screen;
        return 1;
    }
    return 0;
}
