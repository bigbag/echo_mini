#include "engine/spoken_store.h"
#include "core/resident.h"

#include "hal/storage.h"

const char SPOKEN_STORE_PATH[] = "/.echo/bookmarks.bin";

static bool read_bookmarks(uint8_t *bytes, uint32_t *length)
{
    HalFile file;
    if (!hal_file_open(&file, SPOKEN_STORE_PATH)) {
        return false;
    }
    *length = file.size < BOOKMARKS_FILE_CAPACITY ? file.size : BOOKMARKS_FILE_CAPACITY;
    bool read = hal_file_read(file, 0, bytes, *length);
    hal_file_close(&file);
    return read;
}

ECHO_STARTUP_CODE void spoken_store_load(SpokenStore *store)
{
    uint8_t bytes[BOOKMARKS_FILE_CAPACITY];
    uint32_t length = 0;
    store->follow = (SpokenFollow){.known = false, .active = false};
    store->last_state = PLAYER_IDLE;
    store->dirty = false;
    store->save_failed = false;
    store->last_save_attempt_ms = 0;
    store->last_put_ms = 0;
    store->last_save_ms = 0;
    if (!read_bookmarks(bytes, &length) || !bookmarks_decode(bytes, length, &store->bookmarks)) {
        bookmarks_clear(&store->bookmarks);
    }
}

static void save(SpokenStore *store, uint32_t now_ms)
{
    uint8_t bytes[BOOKMARKS_FILE_CAPACITY];
    uint32_t length = bookmarks_encode(&store->bookmarks, bytes);
    store->last_save_attempt_ms = now_ms;
    store->save_failed = !hal_file_write(SPOKEN_STORE_PATH, bytes, length);
    if (store->save_failed) {
        return;
    }
    store->dirty = false;
    store->last_save_ms = now_ms;
}

static void put(SpokenStore *store, Bookmark bookmark, uint32_t now_ms)
{
    bookmarks_put(&store->bookmarks, bookmark);
    store->dirty = true;
    store->last_put_ms = now_ms;
}

static void leave(SpokenStore *store, uint32_t now_ms)
{
    Bookmark bookmark = store->follow.bookmark;
    if (spoken_near_end(bookmark.position_ms - store->follow.base_ms, store->follow.duration_ms)) {
        bookmark.flags = BOOKMARK_FINISHED;
        bookmark.position_ms = 0;
    }
    put(store, bookmark, now_ms);
    store->follow.active = false;
}

static void begin(SpokenStore *store, PlayerStatus status)
{
    const FileTrack *file = status.file;
    store->follow = (SpokenFollow){.known = true, .active = false, .track = status.track};
    if (!file || spoken_kind_of(file->path) == SPOKEN_NONE) {
        return;
    }
    store->follow.embedded = file->chapters > 0;
    store->follow.active = true;
    store->follow.duration_ms = file->duration_ms;
    store->follow.base_ms = audio_cd_frames_ms(file->range.start_cd_frame);
    store->follow.bookmark = (Bookmark){.key = spoken_bookmark_key(file->path),
                                        .track_key = spoken_track_key(file->path),
                                        .chapter = status.entry};
}

static void record(SpokenStore *store, PlayerStatus status, uint32_t now_ms)
{
    store->follow.bookmark.position_ms = store->follow.base_ms + status.position_ms;
    store->follow.bookmark.flags = 0;
    if (store->follow.embedded) {
        store->follow.bookmark.chapter = status.chapter;
    }
    bool state_changed = status.state != store->last_state;
    if (state_changed || now_ms - store->last_put_ms >= SPOKEN_PUT_INTERVAL_MS) {
        put(store, store->follow.bookmark, now_ms);
    }
}

static void save_when_due(SpokenStore *store, PlayerState state, uint32_t now_ms)
{
    bool stopped_playing = state != PLAYER_PLAYING && store->last_state == PLAYER_PLAYING;
    bool due = now_ms - store->last_save_ms >= SPOKEN_SAVE_INTERVAL_MS;
    bool retry = now_ms - store->last_save_attempt_ms >= SPOKEN_SAVE_RETRY_MS;
    bool ready = store->save_failed ? retry : stopped_playing || !store->follow.active || due;
    if (store->dirty && ready) {
        save(store, now_ms);
    }
}

static bool listening(PlayerStatus status)
{
    return status.has_track && status.state != PLAYER_IDLE && status.spoken;
}

void spoken_store_follow(SpokenStore *store, PlayerStatus status, uint32_t now_ms)
{
    bool moved = !store->follow.known || status.track != store->follow.track;
    if (store->follow.active && (!listening(status) || moved)) {
        leave(store, now_ms);
    }
    if (!listening(status)) {
        store->follow.known = false;
    } else if (moved) {
        begin(store, status);
        store->last_put_ms = now_ms - SPOKEN_PUT_INTERVAL_MS;
    }
    if (store->follow.active) {
        record(store, status, now_ms);
    }
    save_when_due(store, status.state, now_ms);
    store->last_state = status.state;
}

void spoken_store_flush(SpokenStore *store, PlayerStatus status, uint32_t now_ms)
{
    spoken_store_follow(store, status, now_ms);
    if (store->follow.active) {
        put(store, store->follow.bookmark, now_ms);
    }
    if (store->dirty && (!store->save_failed || store->last_save_attempt_ms != now_ms)) {
        save(store, now_ms);
    }
}

ECHO_RESIDENT_CODE bool spoken_store_track(const SpokenStore *store, const FileTrack *track,
                                           Bookmark *bookmark)
{
    if (!track || !bookmarks_find(&store->bookmarks, spoken_bookmark_key(track->path), bookmark) ||
        bookmark->track_key != spoken_track_key(track->path)) {
        return false;
    }
    uint32_t base_ms = audio_cd_frames_ms(track->range.start_cd_frame);
    if (!bookmark_finished(*bookmark)) {
        if (bookmark->position_ms < base_ms ||
            (track->range.end_cd_frame &&
             bookmark->position_ms >= audio_cd_frames_ms(track->range.end_cd_frame))) {
            return false;
        }
        bookmark->position_ms -= base_ms;
    }
    return true;
}

static uint32_t resume_position(void *context, const FileTrack *track)
{
    Bookmark bookmark;
    if (!spoken_store_track(context, track, &bookmark) || bookmark_finished(bookmark)) {
        return 0;
    }
    return bookmark.position_ms;
}

PlayerResume spoken_store_resume(SpokenStore *store)
{
    return (PlayerResume){.position_for = resume_position, .context = store};
}
