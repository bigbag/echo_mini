#pragma once

#include "gfx/frame_diff.h"
#include "gfx/strip_renderer.h"
#include "hal/display.h"
#include "ui/theme.h"

namespace echo
{

struct RenderSample {
    bool changed;
    uint32_t send_us;
};

class AppRenderer
{
  public:
    static constexpr int STRIP_HEIGHT = 34;

    constexpr AppRenderer() noexcept = default;
    AppRenderer(const AppRenderer &) = delete;
    AppRenderer &operator=(const AppRenderer &) = delete;
    AppRenderer(AppRenderer &&) = delete;
    AppRenderer &operator=(AppRenderer &&) = delete;

    void reset(int screen_height) noexcept;
    void invalidate() noexcept;
    RenderSample render(const Theme &theme, FrameDrawer drawer, bool paints_every_pixel,
                        int strip_height) noexcept;
    void *scratch() noexcept
    {
        return strip_pixels_;
    }
    uint32_t scratch_size() const noexcept
    {
        return sizeof strip_pixels_;
    }

  private:
    static void write(void *context, Rect area, const Color *pixels) noexcept;

    Color strip_pixels_[HAL_DISPLAY_WIDTH * STRIP_HEIGHT]{};
    uint32_t row_hashes_[HAL_DISPLAY_LONG_SIDE]{};
    FrameDiff diff_{};
    RenderSample sample_{};
};

}
