#include "image/image_arena.h"

#include <stddef.h>

enum {
    ALIGNMENT = 8
};

ImageArena image_arena_make(void *memory, uint32_t size)
{
    uintptr_t address = (uintptr_t)memory;
    uint32_t skip = (uint32_t)((ALIGNMENT - address % ALIGNMENT) % ALIGNMENT);
    if (memory == NULL || size < skip) {
        return (ImageArena){.base = NULL, .size = 0, .used = 0};
    }
    return (ImageArena){.base = (uint8_t *)memory + skip, .size = size - skip, .used = 0};
}

void image_arena_set_spill(ImageArena *arena, void *memory, uint32_t size)
{
    ImageArena spill = image_arena_make(memory, size);
    arena->spill = spill.base;
    arena->spill_size = spill.size;
    arena->spill_used = 0;
}

void *image_arena_take(ImageArena *arena, uint32_t bytes)
{
    uint32_t rounded = (bytes + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
    if (rounded < bytes) {
        return NULL;
    }
    if (arena->spill != NULL && rounded <= arena->spill_size - arena->spill_used) {
        void *block = arena->spill + arena->spill_used;
        arena->spill_used += rounded;
        return block;
    }
    if (arena->base != NULL && rounded <= arena->size - arena->used) {
        void *block = arena->base + arena->used;
        arena->used += rounded;
        return block;
    }
    return NULL;
}
