#pragma once

#include <stdbool.h>
#include <stdint.h>

#define OVERLAY_WINDOW_BASE 0x0307A000u
#define OVERLAY_HEADER_BYTES 16u
#define USB_OVERLAY_IMAGE_OFFSET 0x43C000u
#define USB_OVERLAY_MAGIC 0x42535545u
#define NP_FACES_BASE 0x0308BA00u
#define NP_FACES_BYTES 0x3600u
#define NP_FACES_ENTRY (NP_FACES_BASE + OVERLAY_HEADER_BYTES)
#define NP_FACES_IMAGE_OFFSET 0x23DA00u
#define NP_FACES_IMAGE_MAGIC 0x46504E45u
#define STARTUP_IMAGE_OFFSET 0x215000u
#define STARTUP_IMAGE_MAGIC 0x50545345u
#define METADATA_BASE 0x03091000u
#define METADATA_BYTES 0x8800u
#define METADATA_IMAGE_OFFSET 0x200000u
#define METADATA_IMAGE_MAGIC 0x54454D45u
#define IMAGE_DECODE_OFFSET 0x208800u
#define IMAGE_DECODE_MAGIC 0x474D4945u
#define USB_OVERLAY_WINDOW_BYTES (NP_FACES_BASE - OVERLAY_WINDOW_BASE)

typedef struct BoardOverlay {
    uint32_t image_offset;
    uint32_t magic;
    uint8_t *base;
    uint32_t capacity;
} BoardOverlay;

bool board_overlay_load(const BoardOverlay *overlay);
const void *board_usb_overlay_load(void);
void board_np_faces_forget(void);
void board_theme_assets_forget(void);
bool board_startup_keep(void);
int board_metadata_forget(void);
bool board_metadata_recovery_begin(void);
void board_metadata_recovery_end(bool restored);
const void *board_image_decode_load(void);
void board_image_decode_release(void);
