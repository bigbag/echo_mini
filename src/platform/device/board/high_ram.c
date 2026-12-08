#include <stdint.h>

#include "board.h"
#include "core/i18n.h"
#include "hal/language.h"
#include "hal/system.h"
#include "overlay.h"

HalHighRamTest hal_system_high_ram_test(void)
{
    board_np_faces_forget();
    board_theme_assets_forget();
    board_audio_shut_down();
    i18n_detach();
    HalHighRamTest result = board_high_ram_probe();
    const uint8_t *pack;
    uint32_t size;
    if (!board_glyphs_start() || !hal_language_pack(&pack, &size) || !i18n_attach(pack, size)) {
        board_fail_stop();
    }
    return result;
}
