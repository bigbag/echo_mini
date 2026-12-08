#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/path.h"
#include "hal/audio.h"
#include "library/mp4_chapters.h"
#include "playback/file_track.h"
#include "playback/play_queue.h"
#include "playback/player_status.h"

enum {
    PLAYER_DEFAULT_VOLUME = 12,
    PLAYER_RESTART_THRESHOLD_MS = 3000,
    PLAYER_SAVE_INTERVAL_MS = 15000,
    PLAYER_SAVE_RETRY_MS = 1000
};

typedef struct PlayerResume {
    uint32_t (*position_for)(void *context, const FileTrack *track);
    void *context;
} PlayerResume;

typedef struct Player {
    PlayQueue queue;
    FileTrack next_file;
    FolderOrder folder_order;
    RepeatMode repeat;
    ShuffleMode shuffle;
    uint8_t volume;
    PlayerState state;
    bool has_track;
    bool loaded;
    bool cueing;
    uint32_t resume_sequence;
    uint8_t resume_bank;
    uint32_t paused_position_ms;
    uint32_t token_counter;
    uint32_t current_token;
    uint32_t publication_token;
    bool has_next;
    uint32_t next_token;
    bool shuffle_pending;
    uint32_t shuffle_seed;
    PlayQueueCursor next_cursor;
    uint32_t last_save_ms;
    bool save_pending;
    bool save_failed;
    uint32_t last_save_attempt_ms;
    HalAudioJack jack;
    uint32_t refusal_count;
    HalAudioRefusal refusal;
    bool spoken;
    PlayerResume resume;
    Mp4Chapters chapters;
} Player;

#ifdef __cplusplus
extern "C" {
#endif

extern const char PLAYER_RESUME_PATH[];

void player_init(Player *player);
bool player_play_entry(Player *player, const char *source, uint16_t entry, uint32_t seed);
bool player_play_location(Player *player, const PlaybackLocation *location, uint32_t seed,
                          bool paused);
void player_set_resume(Player *player, PlayerResume resume);
void player_jump(Player *player, int32_t delta_ms);
void player_toggle_pause(Player *player);
void player_skip(Player *player, int direction);
void player_seek(Player *player, uint32_t position_ms);
void player_change_volume(Player *player, int delta);
void player_set_shuffle(Player *player, ShuffleMode shuffle, uint32_t seed);
void player_set_repeat(Player *player, RepeatMode repeat);
bool player_jump_to_queue(Player *player, PlayQueueCursor cursor);
void player_update(Player *player, uint32_t now_ms);
void player_refusal_text(HalAudioRefusal refusal, char *text, size_t capacity);
bool player_save(Player *player);
void player_flush_save(Player *player);
void player_release_output(Player *player);
bool player_restore(Player *player);
PlayerStatus player_status(const Player *player);
bool player_play_path(Player *player, const char *path, uint32_t position_ms, uint32_t seed);
bool player_restore_path(Player *player, const char *path, uint32_t position_ms, uint32_t seed);

#ifdef __cplusplus
}
#endif
