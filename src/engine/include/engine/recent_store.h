#pragma once

#include "engine/player.h"

enum {
    RECENT_CAPACITY = 5,
    RECENT_BANK_BYTES = 2048,
    RECENT_FILE_BYTES = 2 * RECENT_BANK_BYTES,
    RECENT_SAVE_INTERVAL_MS = 15000,
    RECENT_RETRY_MS = 1000
};

typedef struct RecentEntry {
    char path[PLAYER_PATH_CAPACITY];
    uint32_t position_ms;
} RecentEntry;

typedef struct RecentStore {
    RecentEntry entries[RECENT_CAPACITY];
    const Library *library;
    uint32_t sequence;
    uint32_t last_save_ms;
    uint32_t last_attempt_ms;
    uint32_t base_ms;
    uint16_t track;
    uint8_t count;
    uint8_t bank;
    bool following;
    bool dirty;
    bool failed;
    PlayerState last_state;
} RecentStore;

#ifdef __cplusplus
extern "C" {
#endif

extern const char RECENT_STORE_PATH[];

void recent_store_load(RecentStore *store, const Library *library);
bool recent_same_folder(const char *left, const char *right);
void recent_store_put(RecentStore *store, const char *path, uint32_t position_ms);
void recent_store_follow(RecentStore *store, PlayerStatus status, uint32_t now_ms);
bool recent_store_flush(RecentStore *store, PlayerStatus status, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
