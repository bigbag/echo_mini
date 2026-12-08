#include "image/cover_image.h"

#include <stddef.h>

enum {
    JPEG_FIRST = 0xFF,
    JPEG_SECOND = 0xD8,
    PNG_FIRST = 0x89,
    PNG_SECOND = 'P'
};

static CoverImageResult decode_any(ImageReader *reader, ImageArena *arena, CoverImage *image)
{
    uint8_t first = image_reader_peek(reader, 0);
    uint8_t second = image_reader_peek(reader, 1);
    if (first == JPEG_FIRST && second == JPEG_SECOND) {
        return jpeg_decode(reader, arena, image);
    }
    if (first == PNG_FIRST && second == PNG_SECOND) {
        return png_decode(reader, arena, image);
    }
    return reader->failed ? COVER_IMAGE_CORRUPT : COVER_IMAGE_UNSUPPORTED;
}

CoverImageResult cover_image_decode(ImageSource source, void *memory, uint32_t size, uint16_t *full,
                                    uint16_t *half)
{
    ImageArena arena = image_arena_make(memory, size);
    ImageReader reader;
    CoverImage image = {.grid = image_arena_take(&arena, sizeof(CoverGrid)),
                        .color = COVER_COLOR_GRAY};
    if (image.grid == NULL) {
        return COVER_IMAGE_NO_MEMORY;
    }
    image.grid->accum = image_arena_take(&arena, sizeof(CoverGridAccum));
    if (image.grid->accum == NULL || !image_reader_init(&reader, source, &arena)) {
        return COVER_IMAGE_NO_MEMORY;
    }
    CoverImageResult result = decode_any(&reader, &arena, &image);
    if (result == COVER_IMAGE_OK && image.grid->failed) {
        return COVER_IMAGE_CORRUPT;
    }
    if (result == COVER_IMAGE_OK) {
        cover_grid_render(image.grid, image.color, full, half);
    }
    return result;
}

CoverImageResult cover_image_decode_full(ImageSource source, CoverImageMemory memory,
                                         void (*service)(void))
{
    uint8_t signature[2];
    if (source.length < sizeof signature ||
        !source.read(source.context, source.offset, signature, sizeof signature)) {
        return COVER_IMAGE_CORRUPT;
    }
    bool jpeg = signature[0] == JPEG_FIRST && signature[1] == JPEG_SECOND;
    bool png = signature[0] == PNG_FIRST && signature[1] == PNG_SECOND;
    if (!jpeg && !png) {
        return COVER_IMAGE_UNSUPPORTED;
    }
    uint32_t pixels_size = jpeg ? COVER_GRID_CELLS * COVER_GRID_CHANNELS * sizeof(uint16_t)
                                : COVER_GRID_CELLS * sizeof(uint16_t);
    if (memory.pixels == NULL || memory.pixels_size < pixels_size) {
        return COVER_IMAGE_NO_MEMORY;
    }
    ImageArena arena = png ? image_arena_make((uint8_t *)memory.pixels + pixels_size,
                                              memory.pixels_size - pixels_size)
                           : image_arena_make(memory.scratch, memory.scratch_size);
    if (png) {
        image_arena_set_spill(&arena, memory.scratch, memory.scratch_size);
    }
    ImageReader reader;
    CoverImage image = {.grid = image_arena_take(&arena, sizeof(CoverGrid)),
                        .color = COVER_COLOR_GRAY,
                        .samples = memory.pixels,
                        .service = service};
    if (image.grid == NULL || !image_reader_init(&reader, source, &arena)) {
        return COVER_IMAGE_NO_MEMORY;
    }
    CoverImageResult result = decode_any(&reader, &arena, &image);
    if (result == COVER_IMAGE_OK && image.grid->failed) {
        return COVER_IMAGE_CORRUPT;
    }
    if (result == COVER_IMAGE_OK) {
        cover_grid_render(image.grid, image.color, memory.pixels, NULL);
    }
    return result;
}
