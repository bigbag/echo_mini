#include <stdio.h>

#include "hal/language.h"

enum {
    PACK_LIMIT = 0x2000
};

static uint8_t pack[PACK_LIMIT];

bool hal_language_pack(const uint8_t **bytes, uint32_t *size)
{
    FILE *file = fopen(ECHO_LANGUAGE_PACK_PATH, "rb");
    if (file == NULL) {
        return false;
    }
    size_t read = fread(pack, 1, sizeof pack, file);
    fclose(file);
    if (read == 0) {
        return false;
    }
    *bytes = pack;
    *size = (uint32_t)read;
    return true;
}
