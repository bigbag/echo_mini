#pragma once

#include "gfx/canvas.h"
#include "ui/theme.h"

#ifdef __cplusplus
extern "C" {
#endif

void header_draw(Canvas *canvas, const Theme *theme, const char *title);

#ifdef __cplusplus
}
#endif
