#include "image/cover_image.h"

__attribute__((used, section(".overlay.entry")))
CoverImageResult (*const IMAGE_OVERLAY_ENTRY)(ImageSource, CoverImageMemory,
                                              void (*)(void)) = cover_image_decode_full;
