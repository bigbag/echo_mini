#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine/player.h"
#include "playback/bookmarks.h"
#include "playback/spoken.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const char SPOKEN_STORE_PATH[];

enum {
    SPOKEN_PUT_INTERVAL_MS = 5000,
    SPOKEN_SAVE_INTERVAL_MS = 30000,
    SPOKEN_SAVE_RETRY_MS = 1000
};

typedef struct SpokenFollow {
    bool known;
    bool active;
    bool embedded;
    uint32_t track;
    uint32_t duration_ms;
    uint32_t base_ms;
    Bookmark bookmark;
} SpokenFollow;

typedef struct SpokenStore {
    Bookmarks bookmarks;
    SpokenFollow follow;
    PlayerState last_state;
    bool dirty;
    bool save_failed;
    uint32_t last_save_attempt_ms;
    uint32_t last_put_ms;
    uint32_t last_save_ms;
} SpokenStore;

void spoken_store_load(SpokenStore *store);
void spoken_store_follow(SpokenStore *store, PlayerStatus status, uint32_t now_ms);
void spoken_store_flush(SpokenStore *store, PlayerStatus status, uint32_t now_ms);
PlayerResume spoken_store_resume(SpokenStore *store);
bool spoken_store_track(const SpokenStore *store, const FileTrack *track, Bookmark *bookmark);

#ifdef __cplusplus
}
#endif
