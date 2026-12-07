#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gfx/color.h"
#include "gfx/rect.h"

typedef struct Canvas {
    Color *pixels;
    Rect bounds;
    Rect clip;
    bool backdrop_painted;
} Canvas;

#ifdef __cplusplus
extern "C" {
#endif

Canvas canvas_make(Color *pixels, Rect bounds);
Canvas canvas_clipped(const Canvas *canvas, Rect area);
Canvas canvas_shifted(const Canvas *canvas, int dx, Rect area);
void canvas_clear(Canvas *canvas, Color color);
void canvas_fill_rect(Canvas *canvas, Rect area, Color color);
void canvas_fill_gradient(Canvas *canvas, Rect area, Color top, Color bottom);
void canvas_fill_lattice(Canvas *canvas, Rect area, int pitch, Color color);
void canvas_blend_rect(Canvas *canvas, Rect area, Color color, uint8_t alpha);
void canvas_blend_pixel(Canvas *canvas, Point point, Color color, uint8_t alpha);
Color canvas_pixel_at(const Canvas *canvas, int x, int y);

#ifdef __cplusplus
}
#endif
