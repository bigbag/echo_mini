#include "file_manager_screen.h"

#include "core/i18n.h"
#include "core/path.h"
#include "core/resident.h"
#include "core/string_builder.h"
#include "core/volume_path.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "library/music_fingerprint.h"
#include "ui/header.h"
#include "ui/list_navigation.h"

static bool cue_name(const char *name)
{
    size_t length = path_length(name);
    return length >= 4 && name[length - 4] == '.' && (name[length - 3] | 32) == 'c' &&
           (name[length - 2] | 32) == 'u' && (name[length - 1] | 32) == 'e';
}

static bool visible(const HalDirEntry *entry)
{
    return !entry->hidden && entry->name[0] != '.';
}

static void copy_name(char *target, const char *source)
{
    __builtin_memcpy(target, source, path_length(source) + 1);
}

static bool digit(unsigned char value)
{
    return value >= '0' && value <= '9';
}

static int name_order(const char *left, const char *right)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    while (*a != '\0' && *b != '\0') {
        if (digit(*a) && digit(*b)) {
            while (*a == '0') {
                a++;
            }
            while (*b == '0') {
                b++;
            }
            const unsigned char *end_a = a;
            const unsigned char *end_b = b;
            while (digit(*end_a)) {
                end_a++;
            }
            while (digit(*end_b)) {
                end_b++;
            }
            if (end_a - a != end_b - b) {
                return end_a - a < end_b - b ? -1 : 1;
            }
            while (a < end_a) {
                if (*a != *b) {
                    return (int)*a - (int)*b;
                }
                a++;
                b++;
            }
            continue;
        }
        unsigned char x = *a >= 'A' && *a <= 'Z' ? (unsigned char)(*a + ('a' - 'A')) : *a;
        unsigned char y = *b >= 'A' && *b <= 'Z' ? (unsigned char)(*b + ('a' - 'A')) : *b;
        if (x != y) {
            return (int)x - (int)y;
        }
        a++;
        b++;
    }
    if (*a != *b) {
        return (int)*a - (int)*b;
    }
    a = (const unsigned char *)left;
    b = (const unsigned char *)right;
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)*a - (int)*b;
}

static int entry_order(const char *left, bool left_directory, const char *right,
                       bool right_directory)
{
    if (left_directory != right_directory) {
        return left_directory ? -1 : 1;
    }
    return name_order(left, right);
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
    if (files->cue.kind == BROWSE_PLAYLIST_TRACKS) {
        files->first = list_view_top(&files->list);
        const Library *library = files->config.player->library;
        files->readable = true;
        files->count = (int)browse_count(library, files->cue);
        for (int row = 0; row < FILE_MANAGER_ROWS && files->first + row < files->count; row++) {
            BrowseItem item;
            char detail[1];
            BrowseText text = {.label = files->labels[row],
                               .label_capacity = sizeof files->labels[row],
                               .detail = detail,
                               .detail_capacity = sizeof detail};
            files->labels[row][0] = '\0';
            files->directories[row] = false;
            if (browse_item(library, files->cue, (uint32_t)(files->first + row), &item)) {
                (void)browse_item_text(library, files->cue, item, text);
            }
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
            (files->cue.kind != BROWSE_PLAYLIST_TRACKS && cue_name(files->labels[row])));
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
    if (files->cue.kind == BROWSE_PLAYLIST_TRACKS) {
        PlayerListStart start = {.source = files->cue,
                                 .position = (uint32_t)index,
                                 .seed = files->now_ms,
                                 .exact = true};
        if (player_play_from(files->config.player, start)) {
            return screen_action_push(files->config.now_playing);
        }
        show(files, "Cannot play; check file or rescan Music");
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
    bool cue = !directory && cue_name(name);
    if (builder.overflowed || ((directory || cue) && files->depth == FILE_MANAGER_DEPTH)) {
        show(files, "Path is too long");
    } else if (cue && !browse_cue_query(files->config.player->library, path + 1, &files->cue)) {
        show(files, "Cannot open; rescan Music");
    } else if (directory || cue) {
        files->parents[files->depth++] = index;
        __builtin_memcpy(files->path, path, builder.length + 1);
        files->loaded = 0;
        files->count = 0;
        files->first = 0;
        list_view_select(&files->list, 0, files->now_ms);
        list_directory(files);
    } else if (!music_fingerprint_counts(name, false)) {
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
        files->cue = (BrowseQuery){0};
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
    if (files->cue.kind == BROWSE_PLAYLIST_TRACKS ? files->first != top : outside) {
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
