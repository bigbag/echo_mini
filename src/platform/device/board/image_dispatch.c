#include "image/cover_image.h"
#include "overlay.h"
#include <stddef.h>

CoverImageResult cover_image_decode_full(ImageSource source, CoverImageMemory memory,
                                         void (*service)(void))
{
    typedef CoverImageResult (*Decode)(ImageSource, CoverImageMemory, void (*)(void));
    const Decode *entry = board_image_decode_load();
    if (entry == NULL) {
        return COVER_IMAGE_NO_MEMORY;
    }
    CoverImageResult result = (*entry)(source, memory, service);
    board_image_decode_release();
    return result;
}
