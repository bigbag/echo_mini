#include "file_manager_screen.h"

#include "core/i18n.h"
#include "core/path.h"
#include "core/string_builder.h"
#include "core/volume_path.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "library/music_fingerprint.h"
#include "ui/header.h"
#include "ui/list_navigation.h"

static bool visible(const HalDirEntry *entry)
{
    return !entry->hidden && entry->name[0] != '.';
}

static void list_directory(FileManagerScreen *files)
{
    HalDir directory;
    HalDirEntry entry;
    files->count = 0;
    files->first = list_view_top(&files->list);
    files->readable = hal_dir_open(&directory, files->path);
    if (!files->readable) {
        return;
    }
    while (hal_dir_next(&directory, &entry)) {
        hal_audio_service();
        if (!visible(&entry)) {
            continue;
        }
        int row = files->count++ - files->first;
        if (row >= 0 && row < FILE_MANAGER_ROWS) {
            StringBuilder label = string_builder_make(files->labels[row], FILE_MANAGER_LABEL_BYTES);
            const char *name = volume_is_internal_name(entry.name, path_length(entry.name))
                                   ? i18n_text(STR_LIBRARY_INTERNAL_STORAGE)
                                   : entry.name;
            string_builder_append(&label, name);
            files->directories[row] = entry.directory;
        }
    }
    hal_dir_close(&directory);
}

static bool entry_at(FileManagerScreen *files, int index, HalDirEntry *entry)
{
    HalDir directory;
    if (!hal_dir_open(&directory, files->path)) {
        return false;
    }
    bool found = false;
    while (hal_dir_next(&directory, entry)) {
        hal_audio_service();
        if (visible(entry) && index-- == 0) {
            found = true;
            break;
        }
    }
    hal_dir_close(&directory);
    return found;
}

static int count(const void *context)
{
    const FileManagerScreen *files = context;
    return files->count > 0 ? files->count : 1;
}

static const char *label(const void *context, int index)
{
    const FileManagerScreen *files = context;
    if (files->count == 0) {
        return files->readable ? "Empty folder" : "Storage unavailable";
    }
    int row = index - files->first;
    return row >= 0 && row < FILE_MANAGER_ROWS ? files->labels[row] : "";
}

static bool opens(const void *context, int index)
{
    const FileManagerScreen *files = context;
    int row = index - files->first;
    return files->count > 0 && row >= 0 && row < FILE_MANAGER_ROWS && files->directories[row];
}

static void show(FileManagerScreen *files, const char *message)
{
    toast_show(files->config.toast, message, files->now_ms);
}

static ScreenAction select_entry(void *context, int index)
{
    FileManagerScreen *files = context;
    HalDirEntry entry;
    if (files->count == 0 || !entry_at(files, index, &entry)) {
        return screen_action_none();
    }
    char path[PLAYER_PATH_CAPACITY];
    StringBuilder builder = string_builder_make(path, sizeof path);
    string_builder_append(&builder, files->path);
    if (files->path[1] != '\0') {
        string_builder_append(&builder, "/");
    }
    string_builder_append(&builder, entry.name);
    if (builder.overflowed || (entry.directory && files->depth == FILE_MANAGER_DEPTH)) {
        show(files, "Path is too long");
    } else if (entry.directory) {
        files->parents[files->depth++] = index;
        __builtin_memcpy(files->path, path, builder.length + 1);
        list_view_select(&files->list, 0, files->now_ms);
        list_directory(files);
    } else if (!music_fingerprint_counts(entry.name, false)) {
        show(files, "Unsupported file");
    } else if (player_play_path(files->config.player, path, 0, files->now_ms)) {
        return screen_action_push(files->config.now_playing);
    } else {
        show(files, "Cannot play; check file or rescan Music");
    }
    return screen_action_none();
}

static void refresh(FileManagerScreen *files)
{
    list_directory(files);
    list_view_select(&files->list, files->list.selected, files->now_ms);
    if (files->first != list_view_top(&files->list)) {
        list_directory(files);
    }
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    FileManagerScreen *files = context;
    files->now_ms = now_ms;
    ListSelection selection = {.select = select_entry, .context = files};
    ScreenAction action = list_navigation_handle(&files->list, event, now_ms, selection);
    if (action.type == SCREEN_ACTION_POP && files->depth > 0) {
        char *slash = files->path + (path_name(files->path) - files->path) - 1;
        *slash = '\0';
        if (files->path[0] == '\0') {
            __builtin_memcpy(files->path, "/", 2);
        }
        files->list.selected = files->parents[--files->depth];
        refresh(files);
        return screen_action_none();
    }
    return action;
}

static void update(void *context, uint32_t now_ms)
{
    FileManagerScreen *files = context;
    files->now_ms = now_ms;
    int rows = theme_visible_rows(files->config.theme);
    files->list.visible_rows = rows > FILE_MANAGER_ROWS ? FILE_MANAGER_ROWS : rows;
    if (files->first != list_view_top(&files->list)) {
        list_directory(files);
    }
}

static void enter(void *context, uint32_t now_ms)
{
    FileManagerScreen *files = context;
    files->now_ms = now_ms;
    int rows = theme_visible_rows(files->config.theme);
    files->list.visible_rows = rows > FILE_MANAGER_ROWS ? FILE_MANAGER_ROWS : rows;
    refresh(files);
}

static void draw(void *context, Canvas *canvas)
{
    const FileManagerScreen *files = context;
    const Theme *theme = files->config.theme;
    const char *title = files->depth == 0 ? files->screen.title : files->path;
    header_draw(canvas, theme, title);
    list_view_draw(&files->list, canvas, theme_content_area(theme), files->now_ms);
}

Screen *file_manager_screen_init(FileManagerScreen *files, FileManagerConfig config)
{
    *files = (FileManagerScreen){.config = config, .path = "/"};
    files->model = (ListModel){.context = files, .count = count, .label = label, .opens = opens};
    list_view_init(&files->list, &files->model, config.theme, 0);
    files->screen = (Screen){.title = "File manager",
                             .context = files,
                             .select_on_press = true,
                             .enter = enter,
                             .update = update,
                             .handle_key = handle_key,
                             .draw = draw};
    return &files->screen;
}
