#include "recent_screen.h"

#include "core/format.h"
#include "core/hash.h"
#include "core/path.h"
#include "ui/backdrop.h"
#include "ui/box.h"
#include "ui/header.h"
#include "ui/label.h"
#include "ui/list_navigation.h"

enum {
    TIME_WIDTH = 66
};

static int row_height(const Theme *theme)
{
    int height = font_line_height(theme->fonts.body) +
                 font_line_height(theme->fonts.small) * (theme_is_portrait(theme) ? 2 : 1) + 4;
    return height > 44 ? height : 44;
}

static int count(const void *context)
{
    const RecentScreen *recent = context;
    return recent->config.store->count;
}

static uint32_t folder_key(const RecentEntry *entry)
{
    size_t length = (size_t)(path_name(entry->path) - entry->path);
    return hash_update(HASH_START, entry->path, length);
}

static void remember_selection(RecentScreen *recent)
{
    if (count(recent) > 0) {
        recent->selected_folder = folder_key(&recent->config.store->entries[recent->list.selected]);
        recent->selection_known = true;
    }
}

static ScreenAction select_entry(void *context, int index)
{
    RecentScreen *recent = context;
    RecentEntry entry = recent->config.store->entries[index];
    if (player_play_path(recent->config.player, entry.path, entry.position_ms, recent->now_ms)) {
        return screen_action_push(recent->config.now_playing);
    }
    toast_show(recent->config.toast, "File unavailable; check storage or rescan Music",
               recent->now_ms);
    return screen_action_none();
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    RecentScreen *recent = context;
    recent->now_ms = now_ms;
    ListSelection selection = {.select = select_entry, .context = recent};
    ScreenAction action = list_navigation_handle(&recent->list, event, now_ms, selection);
    remember_selection(recent);
    return action;
}

static void update(void *context, uint32_t now_ms)
{
    RecentScreen *recent = context;
    recent->now_ms = now_ms;
    int rows = theme_content_area(recent->config.theme).height / row_height(recent->config.theme);
    recent->list.visible_rows = rows > 0 ? rows : 1;
    if (recent->selection_known) {
        for (int index = 0; index < count(recent); index++) {
            if (folder_key(&recent->config.store->entries[index]) == recent->selected_folder) {
                recent->list.selected = index;
                break;
            }
        }
    }
    list_view_select(&recent->list, recent->list.selected, now_ms);
    remember_selection(recent);
}

static void draw(void *context, Canvas *canvas)
{
    const RecentScreen *recent = context;
    const Theme *theme = recent->config.theme;
    Rect area = theme_content_area(theme);
    header_draw(canvas, theme, recent->screen.title);
    backdrop_paint(canvas, theme, area);
    if (count(recent) == 0) {
        label_draw(canvas, (TextStyle){theme->fonts.body, theme->colors->text_secondary},
                   (Label){area, "No recent tracks"});
        return;
    }
    int height = row_height(theme);
    int top = list_view_top(&recent->list);
    for (int row = 0; row < list_view_rows(&recent->list) && top + row < count(recent); row++) {
        const RecentEntry *entry = &recent->config.store->entries[top + row];
        Rect bounds = {area.x, area.y + row * height, area.width, height};
        bool selected = top + row == recent->list.selected;
        if (selected) {
            box_draw(canvas, theme->colors, theme_selection_box(theme), bounds);
        }
        Color text = selected ? theme_selected_text(theme) : theme->colors->text;
        Color detail = selected ? text : theme->colors->text_secondary;
        char folder[PLAYER_PATH_CAPACITY];
        const char *slash = path_name(entry->path) - 1;
        size_t length = (size_t)(slash - entry->path);
        __builtin_memcpy(folder, entry->path, length);
        folder[length] = '\0';
        int small = font_line_height(theme->fonts.small);
        int body = font_line_height(theme->fonts.body);
        int used = body + small * (theme_is_portrait(theme) ? 2 : 1);
        Rect heading = {bounds.x + theme->metrics.padding, bounds.y + (height - used) / 2,
                        bounds.width - 2 * theme->metrics.padding, small};
        label_draw(canvas, (TextStyle){theme->fonts.small, detail},
                   (Label){heading, length > 0 ? folder : "/"});
        Rect file = {heading.x, heading.y + heading.height, heading.width, body};
        if (!theme_is_portrait(theme)) {
            file.width -= TIME_WIDTH;
        }
        label_draw(canvas, (TextStyle){theme->fonts.body, text}, (Label){file, slash + 1});
        char time[16];
        format_duration(entry->position_ms, time, sizeof time);
        Rect duration = theme_is_portrait(theme)
                            ? (Rect){heading.x, file.y + file.height, heading.width, small}
                            : (Rect){file.x + file.width, file.y, TIME_WIDTH, file.height};
        label_draw(canvas, (TextStyle){theme->fonts.small, detail}, (Label){duration, time});
    }
}

Screen *recent_screen_init(RecentScreen *recent, RecentConfig config)
{
    *recent = (RecentScreen){.config = config};
    recent->model = (ListModel){.context = recent, .count = count};
    list_view_init(&recent->list, &recent->model, config.theme, 0);
    recent->screen = (Screen){.title = "Recent",
                              .context = recent,
                              .select_on_press = true,
                              .enter = update,
                              .update = update,
                              .handle_key = handle_key,
                              .draw = draw};
    return &recent->screen;
}
