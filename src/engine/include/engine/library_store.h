#pragma once

#include <stdbool.h>

#include "hal/storage.h"
#include "library/block_cache.h"
#include "library/library.h"

typedef struct LibraryStore {
    HalFile file;
    BlockCache cache;
    Library library;
    bool available;
} LibraryStore;

#ifdef __cplusplus
extern "C" {
#endif

extern const char LIBRARY_STORE_PATH[];

bool library_store_open(LibraryStore *store);
void library_store_invalidate(LibraryStore *store);

#ifdef __cplusplus
}
#endif
