#include "file_manager_screen.h"

#include "core/i18n.h"
#include "core/path.h"
#include "core/resident.h"
#include "core/string_builder.h"
#include "core/volume_path.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "ui/header.h"
#include "ui/list_navigation.h"

static bool visible(const HalDirEntry *entry)
{
    return !entry->hidden && entry->name[0] != '.';
}

static void copy_name(char *target, const char *source)
{
    __builtin_memcpy(target, source, path_length(source) + 1);
}

static int entry_order(const char *left, bool left_directory, const char *right,
                       bool right_directory)
{
    if (left_directory != right_directory) {
        return left_directory ? -1 : 1;
    }
    return file_name_compare(left, right);
}

static void read_window(FileManagerScreen *files, const char *pivot, bool directory, bool reverse)
{
    HalDir dir;
    HalDirEntry entry;
    files->count = 0;
    files->loaded = 0;
    files->readable = hal_dir_open(&dir, files->path);
    if (!files->readable) {
        return;
    }
    int eligible = 0;
    while (hal_dir_next(&dir, &entry)) {
        hal_audio_service();
        if (!visible(&entry)) {
            continue;
        }
        files->count++;
        int order =
            pivot[0] == '\0' ? 0 : entry_order(entry.name, entry.directory, pivot, directory);
        if (pivot[0] != '\0' && (reverse ? order >= 0 : order <= 0)) {
            continue;
        }
        eligible++;
        int row = 0;
        while (row < files->loaded) {
            order = entry_order(entry.name, entry.directory, files->labels[row],
                                files->directories[row]);
            if (reverse ? order > 0 : order < 0) {
                break;
            }
            row++;
        }
        if (row == FILE_MANAGER_ROWS) {
            continue;
        }
        if (files->loaded < FILE_MANAGER_ROWS) {
            files->loaded++;
        }
        for (int move = files->loaded - 1; move > row; move--) {
            copy_name(files->labels[move], files->labels[move - 1]);
            files->directories[move] = files->directories[move - 1];
        }
        copy_name(files->labels[row], entry.name);
        files->directories[row] = entry.directory;
    }
    hal_dir_close(&dir);
    files->first = reverse ? eligible - files->loaded : files->count - eligible;
    if (reverse) {
        for (int row = 0; row < files->loaded / 2; row++) {
            int other = files->loaded - row - 1;
            copy_name(entry.name, files->labels[row]);
            copy_name(files->labels[row], files->labels[other]);
            copy_name(files->labels[other], entry.name);
            bool flag = files->directories[row];
            files->directories[row] = files->directories[other];
            files->directories[other] = flag;
        }
    }
}

static ECHO_RESIDENT_CODE void list_directory(FileManagerScreen *files)
{
    if (files->in_list) {
        files->first = list_view_top(&files->list);
        files->readable = true;
        files->count = files->listing.count;
        files->loaded = 0;
        for (int row = 0; row < FILE_MANAGER_ROWS && files->first + row < files->count; row++) {
            FileTrack track = {0};
            files->labels[row][0] = '\0';
            files->directories[row] = false;
            (void)play_queue_track_at(&files->listing,
                                      (PlayQueueCursor){.position = (uint16_t)(files->first + row)},
                                      &track);
            if (track.title[0]) {
                size_t length = path_length(track.title);
                if (length >= sizeof files->labels[row]) {
                    length = sizeof files->labels[row] - 1;
                }
                __builtin_memcpy(files->labels[row], track.title, length);
                files->labels[row][length] = '\0';
            }
            files->loaded++;
        }
        return;
    }
    int top = list_view_top(&files->list);
    int bottom = top + files->list.visible_rows;
    char pivot[HAL_NAME_CAPACITY] = "";
    bool directory = false;
    bool reverse = top > 0 && (top < files->first || (files->count > 0 && bottom >= files->count));
    int anchor = reverse ? bottom - files->first : top - files->first - 1;
    if (anchor >= 0 && anchor < files->loaded) {
        copy_name(pivot, files->labels[anchor]);
        directory = files->directories[anchor];
    }
    read_window(files, pivot, directory, reverse);
    while (files->loaded > 0 && top >= files->first + files->loaded) {
        int last = files->loaded - 1;
        copy_name(pivot, files->labels[last]);
        directory = files->directories[last];
        read_window(files, pivot, directory, false);
    }
    while (files->loaded > 0 && top < files->first) {
        copy_name(pivot, files->labels[0]);
        directory = files->directories[0];
        read_window(files, pivot, directory, true);
    }
    if (top + files->list.visible_rows > files->first + files->loaded &&
        files->first + files->loaded < files->count) {
        int previous = top - files->first - 1;
        pivot[0] = '\0';
        if (previous >= 0 && previous < files->loaded) {
            copy_name(pivot, files->labels[previous]);
            directory = files->directories[previous];
        }
        read_window(files, pivot, directory, false);
    }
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
    if (row < 0 || row >= FILE_MANAGER_ROWS) {
        return "";
    }
    const char *name = files->labels[row];
    return volume_is_internal_name(name, path_length(name))
               ? i18n_text(STR_LIBRARY_INTERNAL_STORAGE)
               : name;
}

static bool opens(const void *context, int index)
{
    const FileManagerScreen *files = context;
    int row = index - files->first;
    return files->count > 0 && row >= 0 && row < FILE_MANAGER_ROWS &&
           (files->directories[row] ||
            (!files->in_list && (file_track_list_name(files->labels[row]) ||
                                 file_track_cue_name(files->labels[row]))));
}

static void show(FileManagerScreen *files, const char *message)
{
    toast_show(files->config.toast, message, files->now_ms);
}

static ECHO_RESIDENT_CODE ScreenAction select_entry(void *context, int index)
{
    FileManagerScreen *files = context;
    if (files->count == 0) {
        return screen_action_none();
    }
    if (files->in_list) {
        PlayerStatus status = player_status(files->config.player);
        bool current = status.has_track && status.state != PLAYER_IDLE && status.source &&
                       path_equal(status.source, files->path) && status.entry == index;
        if (current ||
            player_play_entry(files->config.player, files->path, (uint16_t)index, files->now_ms)) {
            return screen_action_push(files->config.now_playing);
        }
        show(files, "Cannot play file");
        return screen_action_none();
    }
    int row = index - files->first;
    if (row < 0 || row >= files->loaded) {
        list_directory(files);
        row = index - files->first;
    }
    if (row < 0 || row >= files->loaded) {
        return screen_action_none();
    }
    const char *name = files->labels[row];
    bool directory = files->directories[row];
    char path[PLAYER_PATH_CAPACITY];
    StringBuilder builder = string_builder_make(path, sizeof path);
    string_builder_append(&builder, files->path);
    if (files->path[1] != '\0') {
        string_builder_append(&builder, "/");
    }
    string_builder_append(&builder, name);
    bool list = !directory && (file_track_list_name(name) || file_track_cue_name(name));
    if (builder.overflowed || ((directory || list) && files->depth == FILE_MANAGER_DEPTH)) {
        show(files, "Path is too long");
    } else if (list && !play_queue_browse(&files->listing, path)) {
        show(files, "Cannot open list");
    } else if (directory || list) {
        files->in_list = list;
        files->parents[files->depth++] = index;
        __builtin_memcpy(files->path, path, builder.length + 1);
        files->loaded = 0;
        files->count = 0;
        files->first = 0;
        list_view_select(&files->list, 0, files->now_ms);
        list_directory(files);
    } else if (!file_track_audio_name(name)) {
        show(files, "Unsupported file");
    } else {
        PlayerStatus status = player_status(files->config.player);
        const FileTrack *track = status.file;
        bool current = status.has_track && status.state != PLAYER_IDLE && track &&
                       track->range.start_cd_frame == 0 && track->range.end_cd_frame == 0 &&
                       path_equal(track->path, path);
        if (current || player_play_path(files->config.player, path, 0, files->now_ms)) {
            return screen_action_push(files->config.now_playing);
        }
        show(files, "Cannot play file");
    }
    return screen_action_none();
}

static void refresh(FileManagerScreen *files)
{
    files->loaded = 0;
    files->first = 0;
    files->count = 0;
    list_directory(files);
    list_view_select(&files->list, files->list.selected, files->now_ms);
    if (list_view_top(&files->list) < files->first) {
        list_directory(files);
    }
}

static ECHO_RESIDENT_CODE ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    FileManagerScreen *files = context;
    files->now_ms = now_ms;
    ListSelection selection = {.select = select_entry, .context = files};
    ScreenAction action = list_navigation_handle(&files->list, event, now_ms, selection);
    if (action.type == SCREEN_ACTION_POP && files->depth > 0) {
        files->in_list = false;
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
    int top = list_view_top(&files->list);
    int end = top + files->list.visible_rows;
    bool outside = top < files->first || (end > files->first + files->loaded &&
                                          files->first + files->loaded < files->count);
    if (files->in_list ? files->first != top : outside) {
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
