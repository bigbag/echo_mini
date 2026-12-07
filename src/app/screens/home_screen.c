#include "home_screen.h"

#include "ui/box.h"
#include "ui/header.h"
#include "ui/icons.h"
#include "ui/label.h"

static const char *const DETAILS[HOME_ITEM_COUNT] = {"Current track", "Resume listening",
                                                     "Browse storage", "Player options"};

static void outline(Canvas *canvas, Rect area, Color color)
{
    canvas_fill_rect(canvas, (Rect){area.x, area.y, area.width, 2}, color);
    canvas_fill_rect(canvas, (Rect){area.x, area.y + area.height - 2, area.width, 2}, color);
    canvas_fill_rect(canvas, (Rect){area.x, area.y, 2, area.height}, color);
    canvas_fill_rect(canvas, (Rect){area.x + area.width - 2, area.y, 2, area.height}, color);
}

static void draw_icon(Canvas *canvas, int item, Rect area, Color color)
{
    switch (item) {
    case HOME_PLAYED:
        icon_draw_play(canvas, area, color);
        break;
    case HOME_RECENT:
        outline(canvas, area, color);
        canvas_fill_rect(
            canvas, (Rect){area.x + area.width / 2, area.y + 4, 2, area.height / 2 - 2}, color);
        canvas_fill_rect(
            canvas, (Rect){area.x + area.width / 2, area.y + area.height / 2, area.width / 3, 2},
            color);
        break;
    case HOME_FILES:
        outline(canvas, (Rect){area.x, area.y + 6, area.width, area.height - 6}, color);
        outline(canvas, (Rect){area.x, area.y + 2, area.width / 2, 6}, color);
        break;
    case HOME_SETTINGS:
        for (int row = 0; row < 3; row++) {
            int y = area.y + 4 + row * (area.height - 8) / 2;
            int knob = row == 1 ? 2 * area.width / 3 : area.width / 3;
            canvas_fill_rect(canvas, (Rect){area.x, y, area.width, 2}, color);
            canvas_fill_rect(canvas, (Rect){area.x + knob, y - 3, 4, 8}, color);
        }
        break;
    }
}

static bool enabled(void *context, uint32_t now_ms)
{
    (void)context;
    (void)now_ms;
    return true;
}

static bool draw(void *context, Canvas *canvas, MenuScreen *menu)
{
    (void)context;
    const Theme *theme = menu->config.theme;
    const ThemeColors *colors = theme->colors;
    Rect area = theme_content_area(theme);
    bool portrait = theme_is_portrait(theme);
    int padding = theme->metrics.padding;
    header_draw(canvas, theme, "Views");
    if (!canvas->backdrop_painted) {
        canvas_fill_rect(canvas, area, colors->background);
    }
    for (int index = 0; index < HOME_ITEM_COUNT; index++) {
        int y = area.y + index * area.height / HOME_ITEM_COUNT;
        int end = area.y + (index + 1) * area.height / HOME_ITEM_COUNT;
        Rect row = {area.x, y, area.width, end - y};
        bool selected = index == menu->list.selected;
        Color ink = selected ? theme_selected_text(theme) : colors->text;
        if (selected) {
            box_draw(canvas, colors, theme_selection_box(theme), row);
        }
        Rect text = {row.x + padding, row.y, row.width - 2 * padding, row.height};
        if (theme->ui_style == THEME_UI_ICONS) {
            int side = portrait ? 28 : 22;
            draw_icon(canvas, index, (Rect){text.x, row.y + (row.height - side) / 2, side, side},
                      ink);
            text.x += side + padding;
            text.width -= side + padding;
        }
        if (portrait) {
            int title_height = font_line_height(theme->fonts.title);
            int detail_height = font_line_height(theme->fonts.small);
            text.y += (row.height - title_height - detail_height - 4) / 2;
            text.height = title_height;
            Rect detail = {text.x, text.y + title_height + 4, text.width, detail_height};
            label_draw(canvas,
                       (TextStyle){.font = theme->fonts.small,
                                   .color = selected ? ink : colors->text_secondary},
                       (Label){.area = detail, .text = DETAILS[index]});
        }
        label_draw(canvas, (TextStyle){.font = theme->fonts.title, .color = ink},
                   (Label){.area = text, .text = menu->config.items[index].label});
    }
    return true;
}

Screen *home_screen_init(MenuScreen *menu, MenuScene *scene, const MenuItem *items,
                         const Theme *theme)
{
    *scene = (MenuScene){.update = enabled, .draw = draw, .on = true};
    return menu_screen_init(menu, (MenuConfig){.title = "Echo Mini",
                                               .items = items,
                                               .item_count = HOME_ITEM_COUNT,
                                               .theme = theme,
                                               .scene = scene});
}
