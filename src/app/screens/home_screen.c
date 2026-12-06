#include "home_screen.h"

#include <stdint.h>

#include "core/string_builder.h"
#include "ui/header.h"
#include "ui/label.h"

enum {
    ICON_SIDE = 16,
    TITLE_CAPACITY = 16,
    NEIGHBOR_CAPACITY = 32,
    DOT_SIDE = 4,
    DOT_STEP = 12
};

static const uint16_t ICONS[HOME_ITEM_COUNT][ICON_SIDE] = {
    {0x03C0, 0x0FF0, 0x1818, 0x300C, 0x63C6, 0x6226, 0xC223, 0xC3C3, 0xC303, 0xC283, 0x6246, 0x6226,
     0x300C, 0x1818, 0x0FF0, 0x03C0},
    {0x0000, 0x3C00, 0x7E00, 0x63FC, 0x6006, 0x6006, 0x6006, 0x6006, 0x6006, 0x6006, 0x6006, 0x6006,
     0x6006, 0x7FFE, 0x3FFC, 0x0000},
    {0x03C0, 0x33CC, 0x3FFC, 0x1FF8, 0x3C3C, 0x781E, 0xF00F, 0xF00F, 0xF00F, 0xF00F, 0x781E, 0x3C3C,
     0x1FF8, 0x3FFC, 0x33CC, 0x03C0},
};

static void draw_icon(Canvas *canvas, int item, int x, int y, int scale, Color color)
{
    for (int row = 0; row < ICON_SIDE; row++) {
        for (int column = 0; column < ICON_SIDE; column++) {
            if ((ICONS[item][row] & (1u << (ICON_SIDE - 1 - column))) != 0) {
                canvas_fill_rect(canvas, (Rect){x + column * scale, y + row * scale, scale, scale},
                                 color);
            }
        }
    }
}

static void centered(Canvas *canvas, const Font *font, Color color, Rect area, const char *text)
{
    label_draw(canvas, (TextStyle){.font = font, .color = color},
               (Label){.area = label_centered_area(font, area, text), .text = text});
}

static bool enabled(void *context, uint32_t now_ms)
{
    (void)context;
    (void)now_ms;
    return true;
}

static void neighbor(Canvas *canvas, const MenuScreen *menu, Rect area, int direction)
{
    int selected = (menu->list.selected + direction + HOME_ITEM_COUNT) % HOME_ITEM_COUNT;
    char text[NEIGHBOR_CAPACITY];
    StringBuilder builder = string_builder_make(text, sizeof text);
    if (direction < 0) {
        string_builder_append(&builder, "< ");
    }
    string_builder_append(&builder, menu->config.items[selected].label);
    if (direction > 0) {
        string_builder_append(&builder, " >");
    }
    const Theme *theme = menu->config.theme;
    centered(canvas, theme->fonts.small, theme->colors->text_secondary, area, text);
}

static bool draw(void *context, Canvas *canvas, MenuScreen *menu)
{
    (void)context;
    const Theme *theme = menu->config.theme;
    const ThemeColors *colors = theme->colors;
    Rect area = theme_content_area(theme);
    int selected = menu->list.selected;
    char title[TITLE_CAPACITY];
    StringBuilder builder = string_builder_make(title, sizeof title);
    string_builder_append(&builder, "Views ");
    string_builder_append_unsigned(&builder, (uint32_t)selected + 1);
    string_builder_append(&builder, "/3");
    header_draw(canvas, theme, title);
    if (!canvas->backdrop_painted) {
        canvas_fill_rect(canvas, area, colors->background);
    }
    int scale = area.height >= 180 ? 4 : 3;
    int size = ICON_SIDE * scale;
    int label_height = theme->metrics.row_height;
    int top = area.y + (area.height - size - label_height - 58) / 2;
    draw_icon(canvas, selected, area.x + (area.width - size) / 2, top, scale,
              colors->selection_top);
    Rect label = {area.x + 8, top + size + 10, area.width - 16, label_height};
    centered(canvas, theme->fonts.title, colors->text, label, menu->config.items[selected].label);
    Rect left = {area.x, area.y + area.height - 44, area.width / 2, 20};
    Rect right = {area.x + area.width / 2, left.y, area.width - left.width, left.height};
    neighbor(canvas, menu, left, -1);
    neighbor(canvas, menu, right, 1);
    int start = area.x + (area.width - (HOME_ITEM_COUNT - 1) * DOT_STEP - DOT_SIDE) / 2;
    for (int index = 0; index < HOME_ITEM_COUNT; index++) {
        canvas_fill_rect(
            canvas, (Rect){start + index * DOT_STEP, area.y + area.height - 14, DOT_SIDE, DOT_SIDE},
            index == selected ? colors->selection_top : colors->text_tertiary);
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
