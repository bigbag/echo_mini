#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "image/cover_grid.h"
#include "image/image_arena.h"
#include "image/image_reader.h"

enum {
    COVER_IMAGE_FULL_WORKSPACE = COVER_GRID_CELLS * COVER_GRID_CHANNELS * sizeof(int16_t)
};

typedef enum CoverImageResult {
    COVER_IMAGE_OK,
    COVER_IMAGE_UNSUPPORTED,
    COVER_IMAGE_CORRUPT,
    COVER_IMAGE_TOO_BIG,
    COVER_IMAGE_NO_MEMORY
} CoverImageResult;

typedef struct CoverImage {
    CoverGrid *grid;
    CoverColor color;
    void *samples;
    void (*service)(void);
} CoverImage;

typedef struct CoverImageMemory {
    void *pixels;
    uint32_t pixels_size;
    void *scratch;
    uint32_t scratch_size;
} CoverImageMemory;

CoverImageResult png_decode(ImageReader *reader, ImageArena *arena, CoverImage *image);
CoverImageResult jpeg_decode(ImageReader *reader, ImageArena *arena, CoverImage *image);
CoverImageResult cover_image_decode(ImageSource source, void *memory, uint32_t size, uint16_t *full,
                                    uint16_t *half);
CoverImageResult cover_image_decode_full(ImageSource source, CoverImageMemory memory,
                                         void (*service)(void));
