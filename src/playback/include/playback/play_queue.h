#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/permutation.h"
#include "playback/file_track.h"

typedef enum ShuffleMode {
    SHUFFLE_OFF,
    SHUFFLE_SONGS,
    SHUFFLE_RETIRED_ALBUMS
} ShuffleMode;

typedef enum RepeatMode {
    REPEAT_OFF,
    REPEAT_ONE,
    REPEAT_ALL
} RepeatMode;

enum {
    SHUFFLE_MODE_COUNT = SHUFFLE_SONGS + 1,
    REPEAT_MODE_COUNT = REPEAT_ALL + 1
};

typedef enum FolderOrder {
    FOLDER_ORDER_AUTO,
    FOLDER_ORDER_NAMES,
    FOLDER_ORDER_TAGS,
    FOLDER_ORDER_TITLE,
    FOLDER_ORDER_NEWEST
} FolderOrder;

typedef struct PlayQueueCursor {
    uint16_t position;
} PlayQueueCursor;

typedef struct PlayQueuePlace {
    uint16_t number;
    uint16_t total;
} PlayQueuePlace;

typedef struct PlayQueue {
    char source[PLAYER_PATH_CAPACITY];
    FileTrack current;
    uint16_t count, current_entry, shuffle_offset;
    PlayQueueCursor cursor;
    ShuffleMode shuffle;
    FolderOrder folder_order;
    uint32_t seed;
    Permutation order;
    uint8_t source_kind;
    bool mixed_albums;
} PlayQueue;

#ifdef __cplusplus
extern "C" {
#endif

bool play_queue_open(PlayQueue *queue, const char *path, uint16_t entry, FolderOrder folder_order,
                     ShuffleMode shuffle, uint32_t seed);
bool play_queue_browse(PlayQueue *queue, const char *path);
const FileTrack *play_queue_current(const PlayQueue *queue);
bool play_queue_track_at(const PlayQueue *queue, PlayQueueCursor cursor, FileTrack *out);
bool play_queue_step(const PlayQueue *queue, PlayQueueCursor from, int direction, bool wrap,
                     PlayQueueCursor *out);
bool play_queue_neighbor(const PlayQueue *queue, int direction, bool wrap, PlayQueueCursor *out);
bool play_queue_upcoming(const PlayQueue *queue, RepeatMode repeat, PlayQueueCursor *out);
bool play_queue_commit(PlayQueue *queue, PlayQueueCursor cursor, const FileTrack *track);
bool play_queue_move_to(PlayQueue *queue, PlayQueueCursor cursor);
PlayQueuePlace play_queue_place(const PlayQueue *queue);
bool play_queue_set_shuffle(PlayQueue *queue, ShuffleMode shuffle, uint32_t seed);

#ifdef __cplusplus
}
#endif
