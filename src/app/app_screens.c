#include "app_screens.h"
#include "core/resident.h"

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"
#include "diagnostics_values.h"
#include "hal/storage.h"

typedef enum MusicSource {
    MUSIC_LIBRARY,
    MUSIC_FAVORITES
} MusicSource;

typedef struct MusicEntry {
    StringId label;
    MusicSource source;
    BrowseKind kind;
} MusicEntry;

enum {
    START_HOME_ONLY = -1
};

static const int8_t START_ENTRIES[START_SCREEN_COUNT] = {
    [START_MAIN_MENU] = START_HOME_ONLY,
    [START_NOW_PLAYING] = START_HOME_ONLY,
    [START_ALBUMS] = 2,
    [START_ARTISTS] = 0,
    [START_FAVORITES] = 7,
    [START_PLAYLISTS] = 6,
    [START_COVER_FLOW] = 2,
    [START_ALBUM_ARTISTS] = 1,
    [START_GENRES] = 3,
    [START_FOLDERS] = START_HOME_ONLY,
    [START_ALL_SONGS] = 5,
    [START_VIEWS] = START_HOME_ONLY,
};

static const MusicEntry MUSIC_ENTRIES[MUSIC_ITEM_COUNT] = {
    {STR_MENU_ARTISTS, MUSIC_LIBRARY, BROWSE_ARTISTS},
    {STR_MENU_ALBUM_ARTISTS, MUSIC_LIBRARY, BROWSE_ALBUM_ARTISTS},
    {STR_MENU_ALBUMS, MUSIC_LIBRARY, BROWSE_ALBUMS},
    {STR_MENU_GENRES, MUSIC_LIBRARY, BROWSE_GENRES},
    {STR_MENU_FOLDERS, MUSIC_LIBRARY, BROWSE_FOLDER},
    {STR_MENU_ALL_SONGS, MUSIC_LIBRARY, BROWSE_ALL_SONGS},
    {STR_MENU_PLAYLISTS, MUSIC_LIBRARY, BROWSE_PLAYLISTS},
    {STR_MENU_FAVORITES, MUSIC_FAVORITES, BROWSE_ALBUMS},
};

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

static Screen *browse_screen_for(BrowseEntry *entry)
{
    if (!entry->store->available) {
        return entry->unavailable;
    }
    if (entry->favorites) {
        return browse_pool_open_favorites(entry->pool, 0);
    }
    if (entry->shelf != SPOKEN_NONE) {
        return browse_pool_open_shelf(entry->pool, 0, entry->shelf);
    }
    return browse_pool_open(entry->pool, 0, entry->query);
}

static ScreenAction open_browse(void *context)
{
    return screen_action_push(browse_screen_for(context));
}

static MenuItem music_item(AppScreens *screens, const LibraryStore *store, int index)
{
    const MusicEntry *entry = &MUSIC_ENTRIES[index];
    screens->browse_entries[index] = (BrowseEntry){
        .pool = &screens->browse,
        .store = store,
        .unavailable = &screens->no_library.screen,
        .query = browse_root_query(entry->kind),
        .favorites = entry->source == MUSIC_FAVORITES,
        .shelf = SPOKEN_NONE,
        .present = true,
    };
    return (MenuItem){.label = i18n_text(entry->label),
                      .select = open_browse,
                      .context = &screens->browse_entries[index],
                      .value = NULL,
                      .opens = true};
}

static void build_music(AppScreens *screens, AppScreensContext context)
{
    BrowsePoolConfig browse = {
        .library = &context.store->library,
        .theme = context.theme,
        .player = context.player,
        .now_playing = &screens->now_playing.screen,
        .favorites = context.favorites,
        .toast = context.toast,
        .spoken = context.spoken,
        .options = context.settings->settings.options,
    };
    browse_pool_init(&screens->browse, browse);
    for (int index = 0; index < MUSIC_ITEM_COUNT; index++) {
        screens->music_items[index] = music_item(screens, context.store, index);
    }
    app_screens_build_menu(&screens->music, i18n_text(STR_RESCAN_MUSIC_TITLE), screens->music_items,
                           MUSIC_ITEM_COUNT + SHELF_COUNT, context.theme);
}

static void build_settings(AppScreens *screens, AppScreensContext context)
{
    SettingsContext settings = {
        .store = context.settings,
        .player = context.player,
        .power = context.power,
        .toast = context.toast,
        .rescan_requested = context.rescan_requested,
        .bluetooth = &screens->bluetooth,
        .equalizer = &screens->equalizer,
        .date_time = &screens->date_time,
        .folders = &screens->folders,
        .music = &screens->music.screen,
        .diagnostics = &screens->diagnostics.screen,
        .sleep_option = 0,
    };
    DateTimeConfig date_time = {.clock = context.clock,
                                .store = context.settings,
                                .toast = context.toast,
                                .theme = context.theme};
    date_time_screen_init(&screens->date_time, date_time);
    FoldersConfig folders = {.toast = context.toast,
                             .rescan_requested = context.rescan_requested,
                             .theme = context.theme};
    folders_screen_init(&screens->folders, folders);
    settings_screens_init(&screens->settings, settings, context.theme);
}

static bool shelf_present(const void *context)
{
    const BrowseEntry *entry = context;
    return entry->present;
}

static MenuItem shelf_item(AppScreens *screens, AppScreensContext context, SpokenKind shelf)
{
    uint16_t folder = 0;
    BrowseEntry *entry = &screens->shelf_entries[shelf == SPOKEN_PODCAST ? 1 : 0];
    *entry = (BrowseEntry){
        .pool = &screens->browse,
        .store = context.store,
        .unavailable = &screens->no_library.screen,
        .shelf = shelf,
        .present = context.store->available &&
                   spoken_shelf_folder(&context.store->library, shelf, &folder),
    };
    return (MenuItem){
        .label = i18n_text(shelf == SPOKEN_PODCAST ? STR_MENU_PODCASTS : STR_MENU_AUDIOBOOKS),
        .select = open_browse,
        .context = entry,
        .opens = true,
        .shown = shelf_present,
        .shown_context = entry};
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
    screens->music_items[MUSIC_ITEM_COUNT] = shelf_item(screens, context, SPOKEN_AUDIOBOOK);
    screens->music_items[MUSIC_ITEM_COUNT + 1] = shelf_item(screens, context, SPOKEN_PODCAST);
    home_screen_init(&screens->home, &screens->home_scene, screens->home_items, context.theme);
}

ECHO_STARTUP_CODE Screen *app_screens_init(AppScreens *screens, AppScreensContext context)
{
    const Theme *theme = context.theme;
    bool card = hal_storage_card_ready();
    MessageConfig no_library = {
        .title = i18n_text(card ? STR_MENU_NO_LIBRARY : STR_MENU_NO_CARD),
        .message = i18n_text(card ? STR_MENU_NO_LIBRARY_HINT : STR_MENU_NO_CARD_HINT),
        .theme = theme};
    UpNextConfig up_next = {.library = &context.store->library,
                            .theme = theme,
                            .player = context.player,
                            .now_playing = &screens->now_playing};
    NowPlayingConfig now_playing = {.player = context.player,
                                    .library = &context.store->library,
                                    .theme = theme,
                                    .covers = context.covers,
                                    .up_next = up_next_screen_init(&screens->up_next, up_next),
                                    .options = context.settings->settings.options};
    EqualizerConfig equalizer = {
        .store = context.equalizer, .toast = context.toast, .theme = theme};
    now_playing.equalizer = equalizer_screen_init(&screens->equalizer, equalizer);
    message_screen_init(&screens->no_library, no_library);
    bluetooth_screen_init(&screens->bluetooth, context.bluetooth, theme);
    now_playing_screen_init(&screens->now_playing, now_playing);
    build_music(screens, context);
    build_settings(screens, context);
    diagnostics_menu_build(screens, context.options, theme);
    build_home(screens, context);
    return &screens->home.screen;
}

static int music_path(AppScreens *screens, int entry, Screen **path)
{
    BrowseEntry *browse = &screens->browse_entries[entry];
    if (!browse->store->available) {
        return 0;
    }
    list_view_select(&screens->music.list, entry, 0);
    path[0] = &screens->music.screen;
    path[1] = browse_screen_for(browse);
    return path[1] != NULL ? START_PATH_CAPACITY : 1;
}

static bool resume_file_available(const AppScreens *screens)
{
    const NowPlayingConfig *playing = &screens->now_playing.config;
    PlayerStatus status = player_status(playing->player);
    LibraryTrack track;
    char path[PLAYER_PATH_CAPACITY];
    path[0] = '/';
    if (!status.has_track || !library_read_track(playing->library, status.track, &track) ||
        !library_read_string(playing->library, track.path, path + 1, sizeof path - 1)) {
        return false;
    }
    HalFile file;
    if (!hal_file_open(&file, path)) {
        return false;
    }
    hal_file_close(&file);
    return true;
}

int app_screens_start_path(AppScreens *screens, StartScreen start, Screen **path)
{
    if (start == START_FOLDERS) {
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
    if ((int)start >= (int)START_SCREEN_COUNT || START_ENTRIES[start] == START_HOME_ONLY) {
        return 0;
    }
    return music_path(screens, START_ENTRIES[start], path);
}
