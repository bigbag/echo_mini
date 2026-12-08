#include "hal/system.h"
#include "overlay.h"

static const BoardOverlay METADATA_OVERLAY = {METADATA_IMAGE_OFFSET, METADATA_IMAGE_MAGIC,
                                              (uint8_t *)METADATA_BASE, METADATA_BYTES};
static bool metadata_loaded;
static bool metadata_dirty;
static bool metadata_recovering;
static uint32_t metadata_borrowers;

bool hal_system_metadata_acquire(void)
{
    if (metadata_recovering) {
        return false;
    }
    if (!metadata_loaded) {
        metadata_dirty = true;
        metadata_loaded = board_overlay_load(&METADATA_OVERLAY);
    }
    if (metadata_loaded) {
        metadata_borrowers++;
    }
    return metadata_loaded;
}

void hal_system_metadata_release(void)
{
    if (metadata_borrowers != 0) {
        metadata_borrowers--;
    }
}

int board_metadata_forget(void)
{
    if (metadata_borrowers != 0) {
        return -1;
    }
    return metadata_recovering ? 2 : metadata_dirty ? 1 : 0;
}

bool board_metadata_recovery_begin(void)
{
    if (metadata_borrowers != 0 || metadata_recovering) {
        return false;
    }
    metadata_recovering = true;
    metadata_loaded = false;
    return true;
}

void board_metadata_recovery_end(bool restored)
{
    if (restored) {
        metadata_dirty = false;
    }
    metadata_recovering = false;
}
