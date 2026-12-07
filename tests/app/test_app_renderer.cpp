#include "app_renderer.hpp"
#include "check.h"
#include "default_theme.h"
#include "fake_hal.h"
#include "theme_store.h"

using echo::AppRenderer;
using echo::RenderSample;

struct Pattern {
    Color base = 0x1234;
    int strips = 0;
    int last_services = 0;
    bool serviced_between_strips = true;
};

static void paint_pattern(void *context, Canvas *canvas)
{
    auto &pattern = *static_cast<Pattern *>(context);
    int services = fake_hal_audio_service_count();
    if (pattern.strips > 0) {
        pattern.serviced_between_strips &= services > pattern.last_services;
    }
    pattern.last_services = services;
    pattern.strips++;
    for (int row = canvas->bounds.y; row < canvas->bounds.y + canvas->bounds.height; row++) {
        canvas_fill_rect(canvas, {0, row, canvas->bounds.width, 1},
                         static_cast<Color>(pattern.base + row));
    }
}

static bool pixels_match(const Theme &theme, Color base)
{
    for (int row = 0; row < theme.metrics.screen_height; row++) {
        for (int column = 0; column < theme.metrics.screen_width; column++) {
            if (fake_hal_pixel(column, row) != static_cast<Color>(base + row)) {
                return false;
            }
        }
    }
    return true;
}

static void unchanged_frames_skip_pixels_but_keep_servicing_audio(void)
{
    fake_hal_reset();
    theme_store_start(0);
    Theme theme = default_theme_for(false);
    AppRenderer renderer;
    renderer.reset(theme.metrics.screen_height);
    Pattern pattern;
    fake_hal_set_microseconds_per_read(1);
    RenderSample first =
        renderer.render(theme, {paint_pattern, &pattern}, true, AppRenderer::STRIP_HEIGHT);
    CHECK(first.changed);
    CHECK(first.send_us > 0);
    CHECK(pixels_match(theme, pattern.base));
    CHECK(pattern.serviced_between_strips);
    long pixels = fake_hal_pixels_written();
    int services = fake_hal_audio_service_count();
    int bluetooth = fake_hal_bluetooth_service_count();
    RenderSample second =
        renderer.render(theme, {paint_pattern, &pattern}, true, AppRenderer::STRIP_HEIGHT);
    CHECK(!second.changed);
    CHECK_EQUAL(0, second.send_us);
    CHECK_EQUAL(pixels, fake_hal_pixels_written());
    CHECK(fake_hal_audio_service_count() > services);
    CHECK(fake_hal_bluetooth_service_count() > bluetooth);
    CHECK(pattern.serviced_between_strips);
    renderer.invalidate();
    CHECK(
        renderer.render(theme, {paint_pattern, &pattern}, true, AppRenderer::STRIP_HEIGHT).changed);
    CHECK_EQUAL(pixels + theme.metrics.screen_width * theme.metrics.screen_height,
                fake_hal_pixels_written());
    CHECK(pixels_match(theme, pattern.base));
}

static void orientation_resets_refresh_all_rows_and_clip_the_last_strip(void)
{
    fake_hal_reset();
    theme_store_start(0);
    AppRenderer renderer;
    const bool orientations[] = {false, true, false};
    for (bool portrait : orientations) {
        Theme theme = default_theme_for(portrait);
        hal_display_set_rotation(portrait ? HAL_DISPLAY_PORTRAIT : HAL_DISPLAY_LANDSCAPE);
        renderer.reset(theme.metrics.screen_height);
        Pattern pattern;
        long before = fake_hal_pixels_written();
        CHECK(renderer.render(theme, {paint_pattern, &pattern}, true, AppRenderer::STRIP_HEIGHT)
                  .changed);
        CHECK_EQUAL(before + theme.metrics.screen_width * theme.metrics.screen_height,
                    fake_hal_pixels_written());
        CHECK(pixels_match(theme, pattern.base));
        CHECK(pattern.serviced_between_strips);
    }
}

static void paint_corner(void *context, Canvas *canvas)
{
    canvas_fill_rect(canvas, *static_cast<const Rect *>(context), 0xBEEF);
}

static void short_notice_strips_keep_background_and_the_final_rows(void)
{
    fake_hal_reset();
    theme_store_start(0);
    AppRenderer renderer;
    const bool orientations[] = {false, true};
    for (bool portrait : orientations) {
        Theme theme = default_theme_for(portrait);
        int width = theme.metrics.screen_width;
        int height = theme.metrics.screen_height;
        renderer.reset(height);
        Rect corner{width - 3, height - 2, 3, 2};
        CHECK(renderer.render(theme, {paint_corner, &corner}, false, 6).changed);
        CHECK_EQUAL(theme.colors->background, fake_hal_pixel(0, 0));
        CHECK_EQUAL(theme.colors->background, fake_hal_pixel(width - 4, height - 1));
        CHECK_EQUAL(0xBEEF, fake_hal_pixel(width - 1, height - 1));
        CHECK(!renderer.render(theme, {paint_corner, &corner}, false, 6).changed);
    }
}

int main()
{
    static const TestCase cases[] = {
        TEST_CASE(unchanged_frames_skip_pixels_but_keep_servicing_audio),
        TEST_CASE(orientation_resets_refresh_all_rows_and_clip_the_last_strip),
        TEST_CASE(short_notice_strips_keep_background_and_the_final_rows),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
