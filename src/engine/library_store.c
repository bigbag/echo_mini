#include "engine/library_store.h"

#include <stddef.h>

const char LIBRARY_STORE_PATH[] = "/.echo/library.db";

static bool read_file(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    const LibraryStore *store = context;
    return hal_file_read(store->file, offset, buffer, length);
}

void library_store_invalidate(LibraryStore *store)
{
    if (store->available) {
        hal_file_close(&store->file);
    }
    store->available = false;
    store->file = (HalFile){.handle = -1};
    store->library = (Library){0};
    block_cache_init(&store->cache, (ByteSource){0}, 0);
}

bool library_store_open(LibraryStore *store)
{
    library_store_invalidate(store);
    if (!hal_file_open(&store->file, LIBRARY_STORE_PATH)) {
        return false;
    }
    ByteSource file_source = {.read = read_file, .context = store};
    block_cache_init(&store->cache, file_source, store->file.size);
    LibraryStatus status =
        library_open(&store->library, block_cache_source(&store->cache), store->file.size);
    store->available = status == LIBRARY_OK;
    if (!store->available) {
        hal_file_close(&store->file);
        library_store_invalidate(store);
    }
    return store->available;
}
