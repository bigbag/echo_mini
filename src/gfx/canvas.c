#include "gfx/canvas.h"

static Color *pixel_address(const Canvas *canvas, int x, int y)
{
    int column = x - canvas->bounds.x;
    int row = y - canvas->bounds.y;
    return &canvas->pixels[row * canvas->bounds.width + column];
}

static bool contains(Rect area, Point point)
{
    Rect single = {point.x, point.y, 1, 1};
    return !rect_is_empty(rect_intersection(area, single));
}

Canvas canvas_make(Color *pixels, Rect bounds)
{
    return (Canvas){.pixels = pixels, .bounds = bounds, .clip = bounds};
}

Canvas canvas_clipped(const Canvas *canvas, Rect area)
{
    Canvas clipped = *canvas;
    clipped.clip = rect_intersection(canvas->clip, area);
    return clipped;
}

Canvas canvas_shifted(const Canvas *canvas, int dx, Rect area)
{
    Canvas shifted = *canvas;
    shifted.bounds.x -= dx;
    shifted.clip.x -= dx;
    shifted.clip = rect_intersection(shifted.clip, area);
    return shifted;
}

void canvas_clear(Canvas *canvas, Color color)
{
    canvas_fill_rect(canvas, canvas->clip, color);
}

void canvas_fill_rect(Canvas *canvas, Rect area, Color color)
{
    Rect visible = rect_intersection(canvas->clip, area);
    if (rect_is_empty(visible)) {
        return;
    }
    uint32_t pair = (uint32_t)color << 16 | color;
    for (int y = visible.y; y < visible.y + visible.height; y++) {
        Color *row = pixel_address(canvas, visible.x, y);
        int count = visible.width;
        if (((uintptr_t)row & sizeof(Color)) != 0) {
            *row++ = color;
            count--;
        }
        for (; count >= 2; count -= 2) {
            __builtin_memcpy(row, &pair, sizeof pair);
            row += 2;
        }
        if (count > 0) {
            *row = color;
        }
    }
}

enum {
    BLEND_RED_LEVELS = 32,
    BLEND_GREEN_LEVELS = 64,
    BLEND_BLUE_LEVELS = 32
};

typedef struct BlendTable {
    Color red[BLEND_RED_LEVELS];
    Color green[BLEND_GREEN_LEVELS];
    Color blue[BLEND_BLUE_LEVELS];
    Color color;
    uint8_t alpha_after;
} BlendTable;

static BlendTable blend_table;

static unsigned blended(unsigned back, unsigned paint, unsigned alpha)
{
    unsigned weighted = back * (COLOR_ALPHA_OPAQUE - alpha) + paint * alpha;
    return (weighted + COLOR_ALPHA_OPAQUE / 2) / COLOR_ALPHA_OPAQUE;
}

__attribute__((cold, noinline)) static const BlendTable *table_for(Color color, uint8_t alpha)
{
    BlendTable *table = &blend_table;
    if (table->alpha_after == alpha + 1 && table->color == color) {
        return table;
    }
    for (unsigned level = 0; level < BLEND_GREEN_LEVELS; level++) {
        table->green[level] = (Color)(blended(level, color >> 5 & 0x3F, alpha) << 5);
        if (level < BLEND_RED_LEVELS) {
            table->red[level] = (Color)(blended(level, (unsigned)color >> 11, alpha) << 11);
            table->blue[level] = (Color)blended(level, color & 0x1F, alpha);
        }
    }
    table->color = color;
    table->alpha_after = (uint8_t)(alpha + 1);
    return table;
}

static void blend_row(Color *row, int count, const BlendTable *table)
{
    for (int column = 0; column < count; column++) {
        unsigned back = row[column];
        row[column] =
            table->red[back >> 11] | table->green[back >> 5 & 0x3F] | table->blue[back & 0x1F];
    }
}

void canvas_blend_rect(Canvas *canvas, Rect area, Color color, uint8_t alpha)
{
    Rect visible = rect_intersection(canvas->clip, area);
    if (alpha >= COLOR_ALPHA_OPAQUE || rect_is_empty(visible)) {
        canvas_fill_rect(canvas, visible, color);
        return;
    }
    const BlendTable *table = table_for(color, alpha);
    for (int y = visible.y; y < visible.y + visible.height; y++) {
        blend_row(pixel_address(canvas, visible.x, y), visible.width, table);
    }
}

__attribute__((noinline)) void canvas_fill_lattice(Canvas *canvas, Rect area, int pitch,
                                                   Color color)
{
    Rect visible = rect_intersection(canvas->clip, area);
    if (pitch <= 0 || rect_is_empty(visible)) {
        return;
    }
    int64_t first_x = (int64_t)area.x + 2;
    int64_t first_y = (int64_t)area.y + 2;
    if (first_x < visible.x) {
        first_x += ((visible.x - first_x + pitch - 1) / pitch) * pitch;
    }
    if (first_y < visible.y) {
        first_y += ((visible.y - first_y + pitch - 1) / pitch) * pitch;
    }
    for (int64_t x = first_x; x < (int64_t)visible.x + visible.width; x += pitch) {
        canvas_fill_rect(canvas, (Rect){(int)x, visible.y, 1, visible.height}, color);
    }
    for (int64_t y = first_y; y < (int64_t)visible.y + visible.height; y += pitch) {
        canvas_fill_rect(canvas, (Rect){visible.x, (int)y, visible.width, 1}, color);
    }
}

__attribute__((noinline)) void canvas_fill_gradient(Canvas *canvas, Rect area, Color top,
                                                    Color bottom)
{
    Rect visible = rect_intersection(canvas->clip, area);
    for (int y = visible.y; y < visible.y + visible.height && visible.width > 0; y++) {
        int row = (int)((int64_t)y - area.y);
        Color color = color_between(top, bottom, row, area.height - 1);
        canvas_fill_rect(canvas, (Rect){visible.x, y, visible.width, 1}, color);
    }
}

void canvas_blend_pixel(Canvas *canvas, Point point, Color color, uint8_t alpha)
{
    if (!contains(canvas->clip, point)) {
        return;
    }
    Color *pixel = pixel_address(canvas, point.x, point.y);
    *pixel = color_blend(*pixel, color, alpha);
}

Color canvas_pixel_at(const Canvas *canvas, int x, int y)
{
    return contains(canvas->bounds, (Point){x, y}) ? *pixel_address(canvas, x, y) : 0;
}
