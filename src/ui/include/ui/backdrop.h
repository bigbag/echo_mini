#pragma once

#include "gfx/canvas.h"
#include "ui/theme.h"

#ifdef __cplusplus
extern "C" {
#endif

void backdrop_paint(Canvas *canvas, const Theme *theme, Rect area);

#ifdef __cplusplus
}
#endif
