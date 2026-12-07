#include "app_renderer.hpp"

#include <stddef.h>

#include "core/draw_profile.h"
#include "hal/audio.h"
#include "hal/bluetooth.h"
#include "hal/clock.h"
#include "theme_store.h"
#include "ui/backdrop.h"

namespace echo
{

static constexpr int SEND_ROWS = 4;

void AppRenderer::reset(int screen_height) noexcept
{
    frame_diff_init(&diff_, row_hashes_, screen_height);
}

void AppRenderer::invalidate() noexcept
{
    frame_diff_forget(&diff_);
}

void AppRenderer::write(void *context, Rect area, const Color *pixels) noexcept
{
    auto &renderer = *static_cast<AppRenderer *>(context);
    Rect changed;
    uint32_t audio_started_us = hal_clock_microseconds();
    hal_audio_service();
    hal_bluetooth_service();
    uint32_t hash_started_us = hal_clock_microseconds();
    draw_profile_add(DRAW_PART_AUDIO, hash_started_us - audio_started_us);
    bool any_changed = frame_diff_changed(&renderer.diff_, area, pixels, &changed);
    renderer.sample_.changed |= any_changed;
    draw_profile_add(DRAW_PART_HASH, hal_clock_microseconds() - hash_started_us);
    if (!any_changed) {
        return;
    }
    const Color *first_row = pixels + (size_t)(changed.y - area.y) * (size_t)area.width;
    for (int sent = 0; sent < changed.height; sent += SEND_ROWS) {
        int rows = changed.height - sent < SEND_ROWS ? changed.height - sent : SEND_ROWS;
        uint32_t started_us = hal_clock_microseconds();
        hal_display_write(changed.x, changed.y + sent, changed.width, rows,
                          first_row + (size_t)sent * (size_t)area.width);
        renderer.sample_.send_us += hal_clock_microseconds() - started_us;
        hal_audio_service();
    }
}

static void paint_backdrop(void *context, Canvas *canvas)
{
    backdrop_paint(canvas, static_cast<const Theme *>(context), canvas->clip);
}

RenderSample AppRenderer::render(const Theme &theme, FrameDrawer drawer, bool paints_every_pixel,
                                 int strip_height) noexcept
{
    sample_ = {};
    theme_store_watch_assets();
    const Wallpaper *wallpaper = theme.wallpaper;
    bool papered = wallpaper != nullptr && wallpaper->ready;
    StripRenderer renderer = {
        .strip_pixels = strip_pixels_,
        .screen_width = theme.metrics.screen_width,
        .screen_height = theme.metrics.screen_height,
        .strip_height = strip_height,
        .background = theme.colors->background,
        .backdrop = {.draw = papered ? paint_backdrop : nullptr,
                     .context = const_cast<Theme *>(&theme)},
        .drawer_paints_everything = paints_every_pixel,
    };
    FrameSink sink = {.write = write, .context = this};
    strip_renderer_render(&renderer, drawer, sink);
    hal_display_present();
    return sample_;
}

}
