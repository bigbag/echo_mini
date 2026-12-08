#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hal/storage.h"

enum {
    CARD_FILE_SMALL_BYTES = 4096
};

typedef struct CardFile {
    const char *path;
    uint32_t size;
} CardFile;

#ifdef __cplusplus
extern "C" {
#endif

extern const CardFile INTERFACE_CARD_FILES[];
extern const uint32_t INTERFACE_CARD_FILE_COUNT;

typedef struct CardFilesReport {
    bool card_full;
} CardFilesReport;

CardFilesReport card_files_prepare(void (*creating)(void));
HalReserveResult card_files_reserve(const char *path);

#ifdef __cplusplus
}
#endif
