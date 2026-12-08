#include <stdio.h>
#include <string.h>
#include <type_traits>

#include "check.h"
#include "core/hash.h"
#include "engine/playback_session.hpp"
#include "fake_hal.h"
#include "hal/storage.h"

using echo::CheckpointReason;
using echo::CheckpointStatus;
using echo::PlaybackSession;
using echo::SessionControls;

static_assert(!std::is_copy_constructible_v<PlaybackSession>);
static_assert(!std::is_copy_assignable_v<PlaybackSession>);
static_assert(!std::is_move_constructible_v<PlaybackSession>);
static_assert(!std::is_move_assignable_v<PlaybackSession>);
static_assert(std::is_trivially_destructible_v<PlaybackSession>);

static SettingsStore settings;
static WallClock clock_value;
static uint8_t ring[4 * HISTORY_SLOT_BYTES];
static const char HELLS_BELLS_PATH[] = "/Music/one.wav";
static const char SHOOT_TO_THRILL_PATH[] = "/Music/two.wav";
static const char BOOK_PATH[] = "/Audiobooks/Book/one.wav";
static const uint8_t WAV[1440044] = {'R', 'I', 'F',  'F',  0x24, 0xf9, 0x15, 0,    'W',  'A',  'V',
                                     'E', 'f', 'm',  't',  ' ',  16,   0,    0,    0,    1,    0,
                                     1,   0,   0x40, 0x1f, 0,    0,    0x40, 0x1f, 0,    0,    1,
                                     0,   8,   0,    'd',  'a',  't',  'a',  0,    0xf9, 0x15, 0};
static constexpr uint32_t SEED = 7;

static void start(PlaybackSession &session, SessionControls controls = {})
{
    fake_hal_reset();
    fake_hal_set_milliseconds(5000);
    memset(ring, 0, sizeof ring);
    fake_hal_add_file(LISTEN_HISTORY_PATH, ring, sizeof ring);
    fake_hal_add_file(RECENT_STORE_PATH, nullptr, RECENT_FILE_BYTES);
    fake_hal_add_file(PLAYER_RESUME_PATH, nullptr, 4096);
    fake_hal_add_file(HELLS_BELLS_PATH, WAV, sizeof WAV);
    fake_hal_add_file(SHOOT_TO_THRILL_PATH, WAV, sizeof WAV);
    fake_hal_add_file(BOOK_PATH, WAV, sizeof WAV);
    fake_hal_add_directory_entry("/Music", "one.wav", false, false);
    fake_hal_add_directory_entry("/Music", "two.wav", false, false);
    fake_hal_add_directory_entry("/Audiobooks/Book", "one.wav", false, false);
    settings_store_load(&settings);
    clock_value = {};
    session.reopen(settings, clock_value, SEED, controls);
}

static void play_music(PlaybackSession &session)
{
    CHECK(player_play_path(&session.player(), HELLS_BELLS_PATH, 0, SEED));
}

static void play_spoken(PlaybackSession &session)
{
    CHECK(player_play_path(&session.player(), BOOK_PATH, 0, SEED));
}

static PlayerStatus step(PlaybackSession &session, uint32_t now_ms, bool history_enabled)
{
    fake_hal_set_milliseconds(now_ms);
    return session.step(now_ms, history_enabled);
}

static uint32_t saved_hash(const char *path)
{
    uint32_t size = 0;
    const uint8_t *bytes = fake_hal_file_bytes(path, &size);
    CHECK(bytes != nullptr && size > 0);
    return hash_update(HASH_START, bytes, size);
}

static void skip_track(void *, Player *player, uint32_t)
{
    player_skip(player, 1);
}

static void pause_spoken(void *, Player *player, uint32_t)
{
    player_seek(player, 123000);
    player_toggle_pause(player);
}

static void followers_observe_controls_after_player_update(void)
{
    PlaybackSession music;
    start(music, {skip_track, nullptr});
    play_music(music);
    PlayerStatus changed = step(music, 5000, true);
    CHECK(strcmp(music.recent().entries[0].path, SHOOT_TO_THRILL_PATH) == 0);
    ListenHistory &history = music.history_for_export(6500);
    CHECK_EQUAL(changed.track, history.track);
    CHECK_EQUAL(1500, history.record.played_ms);
    CHECK(!history.open);

    PlaybackSession book;
    start(book, {pause_spoken, nullptr});
    play_spoken(book);
    PlayerStatus paused = step(book, 5000, true);
    CHECK_EQUAL(PLAYER_PAUSED, paused.state);
    CHECK_EQUAL(123000, paused.position_ms);
    CHECK_EQUAL(123000, book.recent().entries[0].position_ms);
    Bookmark bookmark;
    CHECK(spoken_store_track(&book.spoken(), paused.file, &bookmark));
    CHECK_EQUAL(123000, bookmark.position_ms);
    CHECK_EQUAL(0, book.history_for_export(6500).record.played_ms);
}

static void reopen_applies_settings_then_resume_then_path_fallback(void)
{
    PlaybackSession session;
    start(session);
    settings.settings.volume = 21;
    settings.settings.repeat = REPEAT_ALL;
    session.reopen(settings, clock_value, SEED, {});
    CHECK_EQUAL(21, session.status().volume);
    CHECK_EQUAL(REPEAT_ALL, session.status().repeat);
    play_music(session);
    player_change_volume(&session.player(), 8);
    fake_hal_audio_set_position(42000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready,
                session.checkpoint(CheckpointReason::Shutdown, 5000, false));
    int plays = fake_hal_audio_play_count();
    session.reopen(settings, clock_value, SEED, {});
    CHECK_EQUAL(plays, fake_hal_audio_play_count());
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
    CHECK_EQUAL(42000, session.status().position_ms);
    CHECK_EQUAL(21, session.status().volume);

    const uint8_t invalid = 0;
    CHECK(hal_file_write(PLAYER_RESUME_PATH, &invalid, sizeof invalid));
    settings.settings.volume = 17;
    session.reopen(settings, clock_value, SEED, {});
    CHECK(session.status().has_track);
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
    CHECK_EQUAL(42000, session.status().position_ms);
    CHECK_EQUAL(17, session.status().volume);
}

static void spoken_resume_survives_repeated_reopen(void)
{
    PlaybackSession session;
    start(session);
    play_spoken(session);
    fake_hal_audio_set_position(123000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready,
                session.checkpoint(CheckpointReason::Shutdown, 5000, false));
    for (int attempt = 0; attempt < 3; attempt++) {
        session.reopen(settings, clock_value, SEED, {});
        PlayerResume resume = session.player().resume;
        CHECK(resume.position_for != nullptr);
        CHECK_EQUAL(123000, resume.position_for(resume.context, session.status().file));
    }
}

static void reopen_keeps_the_history_recorder_and_updates_its_clock(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    step(session, 5000, true);
    CHECK_EQUAL(CheckpointStatus::Ready,
                session.checkpoint(CheckpointReason::Shutdown, 6500, true));
    ListenHistory &first = session.history_for_export(6500);
    uint32_t lifetime = first.session;
    uint32_t sequence = first.sequence;
    CHECK(lifetime > 0);
    WallClock next_clock{};
    session.reopen(settings, next_clock, SEED, {});
    player_toggle_pause(&session.player());
    step(session, 7000, true);
    ListenHistory &next = session.history_for_export(8500);
    CHECK(&first == &next);
    CHECK(next.clock == &next_clock);
    CHECK_EQUAL(lifetime, next.session);
    CHECK_EQUAL(sequence + 1, next.sequence);
    CHECK_EQUAL(1500, next.record.played_ms);
}

static void disabling_history_closes_the_play_record(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    step(session, 5000, true);
    step(session, 6500, false);
    int writes = fake_hal_write_attempts();
    ListenHistory &history = session.history_for_export(9000);
    CHECK(!history.open);
    CHECK_EQUAL(1500, history.record.played_ms);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
}

static void spoken_checkpoint_failure_preserves_playback_and_retry_interval(void)
{
    PlaybackSession session;
    start(session);
    play_spoken(session);
    fake_hal_audio_set_position(123000);
    step(session, 5000, false);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::SpokenSaveFailed,
                session.checkpoint(CheckpointReason::Shutdown, 5000, false));
    CHECK(session.spoken().dirty);
    CHECK_EQUAL(PLAYER_PLAYING, session.status().state);
    int writes = fake_hal_write_attempts();
    step(session, 5999, false);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    CHECK(session.spoken().dirty);
    step(session, 6000, false);
    CHECK(!session.spoken().dirty);
}

static void recent_checkpoint_failure_preserves_playback_and_retry_interval(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    step(session, 5000, true);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::RecentSaveFailed,
                session.checkpoint(CheckpointReason::Shutdown, 5000, true));
    CHECK(session.recent().dirty);
    CHECK_EQUAL(PLAYER_PLAYING, session.status().state);
    int writes = fake_hal_write_attempts();
    step(session, 5999, true);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    step(session, 6000, true);
    CHECK(!session.recent().dirty);
}

static void resume_checkpoint_failure_preserves_playback(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Usb, 5000, false));
    step(session, 5000, true);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::ResumeSaveFailed,
                session.checkpoint(CheckpointReason::Shutdown, 5000, true));
    CHECK_EQUAL(PLAYER_PLAYING, session.status().state);
    CHECK(session.player().save_pending);
}

static void usb_closes_a_play_after_history_is_disabled(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    step(session, 5000, true);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Usb, 6500, false));
    ListenHistory &history = session.history_for_export(100000);
    CHECK(!history.open);
    CHECK_EQUAL(1500, history.record.played_ms);
    CHECK(history.record.kind != HISTORY_COMPUTER);
}

static void best_effort_checkpoints_attempt_the_remaining_records(void)
{
    const CheckpointReason reasons[] = {CheckpointReason::Usb, CheckpointReason::Shutdown};
    for (CheckpointReason reason : reasons) {
        PlaybackSession session;
        start(session);
        play_spoken(session);
        fake_hal_audio_set_position(123000);
        step(session, 5000, false);
        fake_hal_fail_writes(1);
        CheckpointStatus result = session.checkpoint(reason, 5000, true);
        if (reason == CheckpointReason::Usb) {
            CHECK_EQUAL(CheckpointStatus::RecentSaveFailed, result);
            CHECK(session.recent().dirty);
            CHECK(!session.spoken().dirty);
            uint32_t size = 0;
            const uint8_t *bytes = fake_hal_file_bytes(LISTEN_HISTORY_PATH, &size);
            HistoryRecord computer{};
            CHECK(bytes != nullptr && size >= HISTORY_SLOT_BYTES &&
                  listen_history_decode(bytes, &computer));
            CHECK_EQUAL(HISTORY_COMPUTER, computer.kind);
        } else {
            CHECK_EQUAL(CheckpointStatus::SpokenSaveFailed, result);
            CHECK(session.spoken().dirty);
            CHECK(!session.recent().dirty);
            CHECK(!session.player().save_pending);
            saved_hash(PLAYER_RESUME_PATH);
        }
    }
}

static void deferred_resume_writes_wait_for_permission_and_service_audio(void)
{
    PlaybackSession session;
    start(session);
    play_music(session);
    int writes = fake_hal_write_attempts();
    int services = fake_hal_audio_service_count();
    session.flush_resume(false);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    CHECK(session.player().save_pending);
    session.flush_resume(true);
    CHECK_EQUAL(services + 1, fake_hal_audio_service_count());
    CHECK(!session.player().save_pending);
    CHECK(fake_hal_write_attempts() > writes);
    writes = fake_hal_write_attempts();
    session.flush_resume(true);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    CHECK_EQUAL(services + 1, fake_hal_audio_service_count());
}

static void legacy_resume_falls_back_to_recent_without_autoplay(void)
{
    PlaybackSession session;
    start(session);
    uint8_t recent[4096]{};
    memcpy(recent + 2048, "ERCT", 4);
    recent[2052] = 1;
    recent[2056] = 4;
    recent[2060] = 1;
    memcpy(recent + 2064, HELLS_BELLS_PATH, sizeof HELLS_BELLS_PATH);
    uint32_t position = 42000;
    for (unsigned i = 0; i < 4; i++) {
        recent[2064 + PLAYER_PATH_CAPACITY + i] = static_cast<uint8_t>(position >> (8 * i));
    }
    uint32_t recent_hash = hash_update(HASH_START, recent + 2048, 2044);
    for (unsigned i = 0; i < 4; i++) {
        recent[4092 + i] = static_cast<uint8_t>(recent_hash >> (8 * i));
    }
    uint8_t legacy[44] = {'E', 'M', 'R', 'S', 1};
    uint32_t legacy_hash = hash_update(HASH_START, legacy, 40);
    for (unsigned i = 0; i < 4; i++) {
        legacy[40 + i] = static_cast<uint8_t>(legacy_hash >> (8 * i));
    }
    fake_hal_add_file(RECENT_STORE_PATH, recent, sizeof recent);
    fake_hal_add_file(PLAYER_RESUME_PATH, legacy, sizeof legacy);
    int plays = fake_hal_audio_play_count();
    session.reopen(settings, clock_value, SEED, {});
    CHECK(session.status().has_track);
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
    CHECK_EQUAL(42000, session.status().position_ms);
    CHECK(strcmp(session.status().file->path, HELLS_BELLS_PATH) == 0);
    CHECK_EQUAL(plays, fake_hal_audio_play_count());
}

int main()
{
    const TestCase cases[] = {
        TEST_CASE(legacy_resume_falls_back_to_recent_without_autoplay),
        TEST_CASE(followers_observe_controls_after_player_update),
        TEST_CASE(reopen_applies_settings_then_resume_then_path_fallback),
        TEST_CASE(spoken_resume_survives_repeated_reopen),
        TEST_CASE(reopen_keeps_the_history_recorder_and_updates_its_clock),
        TEST_CASE(disabling_history_closes_the_play_record),
        TEST_CASE(spoken_checkpoint_failure_preserves_playback_and_retry_interval),
        TEST_CASE(recent_checkpoint_failure_preserves_playback_and_retry_interval),
        TEST_CASE(resume_checkpoint_failure_preserves_playback),
        TEST_CASE(usb_closes_a_play_after_history_is_disabled),
        TEST_CASE(best_effort_checkpoints_attempt_the_remaining_records),
        TEST_CASE(deferred_resume_writes_wait_for_permission_and_service_audio),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
