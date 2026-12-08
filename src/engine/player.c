#include "engine/player.h"

#include "core/format.h"
#include "core/i18n.h"
#include "core/resident.h"
#include "core/string_builder.h"
#include "hal/clock.h"
#include "hal/storage.h"
#include "playback/resume_state.h"
#include "playback/spoken.h"

const char PLAYER_RESUME_PATH[] = "/.echo/resume.bin";

static uint32_t position(const Player *player)
{
    return player->loaded ? hal_audio_status().position_ms : player->paused_position_ms;
}

static bool read_book(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    return hal_file_read(*(HalFile *)context, offset, buffer, length);
}

static void note_file(Player *player)
{
    const FileTrack *file = play_queue_current(&player->queue);
    player->spoken = file && spoken_kind_of(file->path) != SPOKEN_NONE;
    player->chapters.count = 0;
    HalFile book;
    if (player->spoken && file->chapters && hal_file_open(&book, file->path)) {
        (void)mp4_chapters_read(&player->chapters, (ByteSource){read_book, &book}, book.size);
        if (player->chapters.count > MP4_CHAPTERS_KEPT) {
            player->chapters.count = 0;
        }
        hal_file_close(&book);
    }
}

static bool queue_next(Player *player)
{
    PlayQueueCursor cursor;
    FileTrack next;
    bool found = false;
    bool available = play_queue_upcoming(&player->queue, player->repeat, &cursor);
    for (uint32_t tries = 0; available && tries < player->queue.count; tries++) {
        if (play_queue_track_at(&player->queue, cursor, &next)) {
            found = true;
            break;
        }
        PlayQueueCursor target;
        available =
            play_queue_step(&player->queue, cursor, 1, player->repeat == REPEAT_ALL, &target);
        if (available) {
            cursor = target;
        }
    }
    if (!hal_audio_queue_next(found ? next.path : NULL, player->token_counter + 1,
                              found ? next.range : (AudioRange){0})) {
        return false;
    }
    player->has_next = found;
    if (found) {
        player->next_file = next;
        player->next_cursor = cursor;
        player->next_token = ++player->token_counter;
    }
    return true;
}

static bool start_current(Player *player, uint32_t start_ms, bool resume, bool new_track)
{
    const FileTrack *file = play_queue_current(&player->queue);
    if (!file) {
        return false;
    }
    note_file(player);
    if (resume && !start_ms && player->spoken && player->resume.position_for) {
        start_ms = player->resume.position_for(player->resume.context, file);
    }
    player->has_track = true;
    player->current_token = ++player->token_counter;
    player->has_next = false;
    if (player->cueing) {
        player->loaded = false;
        player->paused_position_ms = start_ms;
        player->state = PLAYER_PAUSED;
    } else {
        hal_audio_set_replay_gain(file->track_gain, file->album_gain, file->album_gain_known);
        player->loaded = hal_audio_play(file->path, start_ms, player->current_token, file->range);
        if (!player->loaded) {
            player->refusal = hal_audio_refusal();
            player->refusal_count++;
            player->state = PLAYER_IDLE;
            return false;
        }
        player->state = PLAYER_PLAYING;
        (void)queue_next(player);
    }
    if (new_track) {
        player->publication_token++;
    }
    player->save_pending = true;
    return true;
}

static bool move_and_start(Player *player, int direction, bool wrap)
{
    PlayQueueCursor cursor = player->queue.cursor;
    for (uint32_t tries = 0; tries < player->queue.count; tries++) {
        PlayQueueCursor target;
        if (!play_queue_step(&player->queue, cursor, direction, wrap, &target)) {
            return false;
        }
        cursor = target;
        if (!play_queue_move_to(&player->queue, target)) {
            continue;
        }
        if (start_current(player, 0, true, true)) {
            return true;
        }
    }
    return false;
}

void player_init(Player *player)
{
    *player = (Player){0};
    player->volume = PLAYER_DEFAULT_VOLUME;
    player->folder_order = FOLDER_ORDER_NAMES;
    player->jack = hal_audio_jack();
    hal_audio_set_volume(player->volume);
}

void player_set_resume(Player *player, PlayerResume resume)
{
    player->resume = resume;
}

static bool start_selection(Player *player, const PlayQueue *candidate, uint32_t start_ms,
                            bool paused)
{
    if (player->loaded && player->has_next && hal_audio_status().token == player->next_token) {
        player_update(player, hal_clock_milliseconds());
    }
    const FileTrack *file = play_queue_current(candidate);
    uint32_t old_position = position(player);
    uint32_t token = ++player->token_counter;
    if (!paused) {
        hal_audio_set_replay_gain(file->track_gain, file->album_gain, file->album_gain_known);
        if (!hal_audio_play(file->path, start_ms, token, file->range)) {
            player->refusal = hal_audio_refusal();
            player->refusal_count++;
            HalAudioStatus audio = hal_audio_status();
            if (player->loaded &&
                (audio.token != player->current_token || audio.state == HAL_AUDIO_STOPPED)) {
                player->loaded = false;
                player->has_next = false;
                player->paused_position_ms = old_position;
                player->state = PLAYER_PAUSED;
            }
            return false;
        }
    }
    player->queue = *candidate;
    player->has_track = true;
    player->current_token = token;
    player->publication_token++;
    player->has_next = false;
    player->shuffle_pending = false;
    player->loaded = !paused;
    player->paused_position_ms = start_ms;
    player->state = paused ? PLAYER_PAUSED : PLAYER_PLAYING;
    note_file(player);
    if (!paused) {
        (void)queue_next(player);
    }
    player->save_pending = true;
    return true;
}

bool player_play_entry(Player *player, const char *source, uint16_t entry, uint32_t seed)
{
    PlayQueue candidate;
    if (!play_queue_open(&candidate, source, entry, player->folder_order, player->shuffle, seed)) {
        return false;
    }
    uint32_t start_ms = 0;
    if (spoken_kind_of(candidate.current.path) != SPOKEN_NONE) {
        (void)play_queue_set_shuffle(&candidate, SHUFFLE_OFF, seed);
        if (player->resume.position_for) {
            start_ms = player->resume.position_for(player->resume.context, &candidate.current);
            if (candidate.current.duration_ms && start_ms >= candidate.current.duration_ms) {
                start_ms = 0;
            }
        }
    }
    return start_selection(player, &candidate, start_ms, false);
}

static bool play_location(Player *player, const PlaybackLocation *location, uint32_t seed,
                          bool paused, bool resume)
{
    if (!location || location->path[0] != '/') {
        return false;
    }
    PlayQueue candidate;
    bool opened =
        location->source[0] && play_queue_open(&candidate, location->source, location->entry,
                                               player->folder_order, player->shuffle, seed);
    const FileTrack *file = opened ? play_queue_current(&candidate) : NULL;
    uint32_t base = file ? audio_cd_frames_ms(file->range.start_cd_frame) : 0;
    if (!file || !path_equal(file->path, location->path) || location->position_ms < base ||
        (file->range.end_cd_frame &&
         location->position_ms >= audio_cd_frames_ms(file->range.end_cd_frame))) {
        if (!play_queue_open(&candidate, location->path, 0, player->folder_order, player->shuffle,
                             seed)) {
            return false;
        }
        file = play_queue_current(&candidate);
        if (!file || !path_equal(file->path, location->path)) {
            return false;
        }
        base = audio_cd_frames_ms(file->range.start_cd_frame);
    }
    uint32_t relative = location->position_ms >= base ? location->position_ms - base : 0;
    if (file->duration_ms && relative >= file->duration_ms) {
        relative = 0;
    }
    if (spoken_kind_of(file->path) != SPOKEN_NONE) {
        (void)play_queue_set_shuffle(&candidate, SHUFFLE_OFF, seed);
        if (resume && relative == 0 && player->resume.position_for) {
            relative = player->resume.position_for(player->resume.context, file);
        }
    }
    if (file->duration_ms && relative >= file->duration_ms) {
        relative = 0;
    }
    return start_selection(player, &candidate, relative, paused);
}

bool player_play_location(Player *player, const PlaybackLocation *location, uint32_t seed,
                          bool paused)
{
    return play_location(player, location, seed, paused, false);
}

bool player_play_path(Player *player, const char *path, uint32_t position_ms, uint32_t seed)
{
    PlaybackLocation location = {.position_ms = position_ms};
    size_t length = path_length(path);
    if (length >= sizeof location.path) {
        return false;
    }
    __builtin_memcpy(location.path, path, length + 1);
    return play_location(player, &location, seed, false, position_ms == 0);
}

bool player_restore_path(Player *player, const char *path, uint32_t position_ms, uint32_t seed)
{
    PlaybackLocation location = {.position_ms = position_ms};
    size_t length = path_length(path);
    if (length >= sizeof location.path) {
        return false;
    }
    __builtin_memcpy(location.path, path, length + 1);
    return player_play_location(player, &location, seed, true);
}

void player_toggle_pause(Player *player)
{
    if (player->state == PLAYER_PLAYING) {
        hal_audio_pause();
        player->state = PLAYER_PAUSED;
        player->save_pending = true;
    } else if (player->state == PLAYER_PAUSED && player->loaded) {
        hal_audio_resume();
        player->state = PLAYER_PLAYING;
    } else if (player->has_track) {
        (void)start_current(player, player->paused_position_ms, false, false);
    }
}

void player_seek(Player *player, uint32_t position_ms)
{
    if (!player->has_track) {
        return;
    }
    if (player->loaded) {
        hal_audio_seek(position_ms);
    } else {
        player->paused_position_ms = position_ms;
    }
    player->save_pending = true;
}

void player_jump(Player *player, int32_t delta_ms)
{
    if (!player->has_track) {
        return;
    }
    uint32_t current = position(player);
    if (delta_ms < 0) {
        uint32_t back = (uint32_t)(-(int64_t)delta_ms);
        player_seek(player, current > back ? current - back : 0);
    } else {
        uint64_t target = (uint64_t)current + (uint32_t)delta_ms;
        const FileTrack *file = play_queue_current(&player->queue);
        if (file->duration_ms && target >= file->duration_ms) {
            player->cueing = player->state == PLAYER_PAUSED;
            (void)move_and_start(player, 1, player->repeat != REPEAT_OFF);
            player->cueing = false;
        } else {
            player_seek(player, target > UINT32_MAX ? UINT32_MAX : (uint32_t)target);
        }
    }
}

void player_skip(Player *player, int direction)
{
    if (!player->has_track) {
        return;
    }
    if (player->spoken) {
        player_jump(player, direction > 0 ? SPOKEN_JUMP_FORWARD_MS : -SPOKEN_JUMP_BACK_MS);
        return;
    }
    if (direction < 0 && position(player) > PLAYER_RESTART_THRESHOLD_MS) {
        player_seek(player, 0);
        return;
    }
    player->cueing = player->state == PLAYER_PAUSED;
    bool moved =
        move_and_start(player, direction,
                       direction > 0 ? player->repeat != REPEAT_OFF : player->repeat == REPEAT_ALL);
    player->cueing = false;
    if (!moved && direction < 0) {
        player_seek(player, 0);
    }
}

void player_change_volume(Player *player, int delta)
{
    int level = player->volume + delta;
    if (level < 0) {
        level = 0;
    }
    if (level > HAL_AUDIO_VOLUME_MAX) {
        level = HAL_AUDIO_VOLUME_MAX;
    }
    player->volume = (uint8_t)level;
    hal_audio_set_volume(player->volume);
}

void player_set_shuffle(Player *player, ShuffleMode shuffle, uint32_t seed)
{
    player->shuffle = shuffle == SHUFFLE_RETIRED_ALBUMS ? SHUFFLE_SONGS : shuffle;
    player->shuffle_seed = seed;
    if (!player->has_track) {
        return;
    }
    PlayQueue candidate = player->queue;
    if (!play_queue_set_shuffle(&candidate, player->spoken ? SHUFFLE_OFF : player->shuffle, seed)) {
        player->shuffle_pending = true;
    } else if (player->loaded && player->has_next &&
               !hal_audio_queue_next(NULL, 0, (AudioRange){0})) {
        player->shuffle_pending = true;
    } else if (player->loaded && player->has_next &&
               hal_audio_status().token == player->next_token) {
        player->shuffle_pending = true;
        player_update(player, hal_clock_milliseconds());
    } else {
        player->queue = candidate;
        player->shuffle_pending = false;
        if (player->loaded) {
            (void)queue_next(player);
        }
    }
    player->save_pending = true;
}

void player_set_repeat(Player *player, RepeatMode repeat)
{
    player->repeat = repeat;
    if (player->loaded) {
        (void)queue_next(player);
    }
}

bool player_jump_to_queue(Player *player, PlayQueueCursor cursor)
{
    if (!play_queue_move_to(&player->queue, cursor)) {
        return false;
    }
    player->cueing = player->state == PLAYER_PAUSED;
    bool result = start_current(player, 0, true, true) ||
                  move_and_start(player, 1, player->repeat != REPEAT_OFF);
    player->cueing = false;
    return result;
}

void player_release_output(Player *player)
{
    if (!player->loaded) {
        return;
    }
    player->paused_position_ms = hal_audio_status().position_ms;
    player->loaded = false;
    player->has_next = false;
    if (player->state == PLAYER_PLAYING) {
        player->state = PLAYER_PAUSED;
    }
}

void player_update(Player *player, uint32_t now_ms)
{
    HalAudioJack jack = hal_audio_jack();
    bool unplugged = player->jack != HAL_AUDIO_JACK_NONE && jack == HAL_AUDIO_JACK_NONE;
    player->jack = jack;
    if (unplugged && player->state == PLAYER_PLAYING) {
        player_toggle_pause(player);
    }
    if (!player->loaded) {
        return;
    }
    HalAudioStatus audio = hal_audio_status();
    if (player->has_next && audio.token == player->next_token) {
        (void)play_queue_commit(&player->queue, player->next_cursor, &player->next_file);
        player->current_token = player->next_token;
        player->publication_token++;
        player->has_next = false;
        note_file(player);
        const FileTrack *file = play_queue_current(&player->queue);
        hal_audio_set_replay_gain(file->track_gain, file->album_gain, file->album_gain_known);
        if (player->shuffle_pending) {
            (void)play_queue_set_shuffle(&player->queue,
                                         player->spoken ? SHUFFLE_OFF : player->shuffle,
                                         player->shuffle_seed);
            player->shuffle_pending = false;
        }
        (void)queue_next(player);
        player->save_pending = true;
    } else if (audio.state == HAL_AUDIO_STOPPED && audio.token == player->current_token) {
        if (!audio.failed || !move_and_start(player, 1, player->repeat != REPEAT_OFF)) {
            player->loaded = false;
            player->has_next = false;
            player->paused_position_ms = 0;
            player->state = PLAYER_IDLE;
            player->save_pending = true;
        }
    }
    if (player->state == PLAYER_PLAYING &&
        now_ms - player->last_save_ms >= PLAYER_SAVE_INTERVAL_MS) {
        player->save_pending = true;
        player->last_save_ms = now_ms;
    }
}

bool player_save(Player *player)
{
    if (!player->has_track) {
        return false;
    }
    const FileTrack *file = play_queue_current(&player->queue);
    ResumeState state = {.sequence = player->resume_sequence + 1};
    __builtin_memcpy(state.location.path, file->path, sizeof state.location.path);
    __builtin_memcpy(state.location.source, player->queue.source, sizeof state.location.source);
    state.location.entry = player->queue.current_entry;
    state.location.position_ms = audio_cd_frames_ms(file->range.start_cd_frame) + position(player);
    uint8_t bytes[RESUME_STATE_SIZE];
    resume_state_encode(&state, bytes);
    uint8_t bank = player->resume_bank ^ 1;
    player->last_save_attempt_ms = hal_clock_milliseconds();
    bool saved = hal_file_write_at(PLAYER_RESUME_PATH, (uint32_t)bank * RESUME_STATE_SIZE, bytes,
                                   sizeof bytes);
    player->save_pending = !saved;
    player->save_failed = !saved;
    if (saved) {
        player->resume_sequence = state.sequence;
        player->resume_bank = bank;
    }
    return saved;
}

void player_flush_save(Player *player)
{
    if (player->save_pending &&
        (!player->save_failed ||
         hal_clock_milliseconds() - player->last_save_attempt_ms >= PLAYER_SAVE_RETRY_MS)) {
        (void)player_save(player);
    }
}

ECHO_STARTUP_CODE bool player_restore(Player *player)
{
    HalFile file;
    if (!hal_file_open(&file, PLAYER_RESUME_PATH)) {
        return false;
    }
    uint8_t bytes[RESUME_STATE_SIZE];
    ResumeState latest = {0};
    bool found = false;
    for (uint8_t bank = 0; bank < 2; bank++) {
        ResumeState state;
        if (hal_file_read(file, (uint32_t)bank * RESUME_STATE_SIZE, bytes, sizeof bytes) &&
            resume_state_decode(bytes, sizeof bytes, &state) &&
            (!found || (int32_t)(state.sequence - latest.sequence) > 0)) {
            latest = state;
            player->resume_bank = bank;
            found = true;
        }
    }
    hal_file_close(&file);
    if (!found) {
        return false;
    }
    player->resume_sequence = latest.sequence;
    return player_play_location(player, &latest.location, player->shuffle_seed, true);
}

PlayerStatus player_status(const Player *player)
{
    const FileTrack *file = player->has_track ? play_queue_current(&player->queue) : NULL;
    HalAudioFormat format = {.codec = HAL_AUDIO_CODEC_UNKNOWN};
    uint32_t at = player->paused_position_ms;
    if (player->loaded) {
        HalAudioStatus audio = hal_audio_status();
        at = audio.position_ms;
        if (audio.token == player->current_token) {
            format = audio.format;
        }
    }
    return (PlayerStatus){.state = player->state,
                          .has_track = player->has_track,
                          .track = player->publication_token,
                          .file = file,
                          .source = player->has_track ? player->queue.source : NULL,
                          .entry = player->queue.current_entry,
                          .position_ms = at,
                          .duration_ms = file ? file->duration_ms : 0,
                          .volume = player->volume,
                          .shuffle = player->shuffle,
                          .repeat = player->repeat,
                          .place = file ? play_queue_place(&player->queue) : (PlayQueuePlace){0, 0},
                          .format = format,
                          .spoken = player->spoken,
                          .chapters = player->chapters.count,
                          .chapter =
                              player->chapters.count ? mp4_chapter_at(&player->chapters, at) : 0};
}

void player_refusal_text(HalAudioRefusal refusal, char *text, size_t capacity)
{
    StringBuilder builder = string_builder_make(text, capacity);
    switch (refusal.problem) {
    case HAL_AUDIO_PROBLEM_RATE: {
        char rate[16];
        format_sample_rate(refusal.sample_rate, rate, sizeof rate);
        const char *arguments[] = {rate};
        i18n_format(&builder, STR_PLAYER_RATE_UNSUPPORTED, arguments, 1);
        return;
    }
    case HAL_AUDIO_PROBLEM_FORMAT:
        string_builder_append(&builder, i18n_text(STR_PLAYER_FILE_UNSUPPORTED));
        return;
    case HAL_AUDIO_PROBLEM_UNREADABLE:
    case HAL_AUDIO_PROBLEM_NONE:
        break;
    }
    string_builder_append(&builder, i18n_text(STR_PLAYER_UNREADABLE));
}
