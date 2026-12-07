#include <stdio.h>
#include <string.h>
#include <type_traits>

#include "check.h"
#include "core/hash.h"
#include "engine/playback_session.hpp"
#include "fake_hal.h"
#include "fixture_library.h"
#include "hal/storage.h"
#include "spoken_library.h"

using echo::CheckpointReason;
using echo::CheckpointStatus;
using echo::PlaybackSession;
using echo::SessionControls;

static_assert(!std::is_copy_constructible_v<PlaybackSession>);
static_assert(!std::is_copy_assignable_v<PlaybackSession>);
static_assert(!std::is_move_constructible_v<PlaybackSession>);
static_assert(!std::is_move_assignable_v<PlaybackSession>);
static_assert(std::is_trivially_destructible_v<PlaybackSession>);

static FixtureLibrary fixture;
static SpokenLibrary spoken;
static SettingsStore settings;
static WallClock clock_value;
static uint8_t ring[4 * HISTORY_SLOT_BYTES];
static const char HELLS_BELLS_PATH[] = "/AC DC/Back In Black/1-01 - Hells Bells.flac";
static const char SHOOT_TO_THRILL_PATH[] = "/AC DC/Back In Black/1-02 - Shoot to Thrill.flac";
static constexpr uint32_t SEED = 7;

static void start(PlaybackSession &session, const Library &library, SessionControls controls = {})
{
    fake_hal_reset();
    fake_hal_set_milliseconds(5000);
    memset(ring, 0, sizeof ring);
    fake_hal_add_file(LISTEN_HISTORY_PATH, ring, sizeof ring);
    fake_hal_add_file(RECENT_STORE_PATH, nullptr, RECENT_FILE_BYTES);
    fake_hal_add_file(HELLS_BELLS_PATH, nullptr, 0);
    settings_store_load(&settings);
    clock_value = {};
    session.reopen(library, settings, clock_value, SEED, controls);
}

static void play_music(PlaybackSession &session)
{
    BrowseQuery query{};
    query.kind = BROWSE_ALBUM_TRACKS;
    query.group = LIBRARY_ARTISTS;
    query.artist = LIBRARY_NONE;
    CHECK(player_play_list(&session.player(), query, 0, SEED));
}

static void play_spoken(PlaybackSession &session)
{
    char path[PLAYER_PATH_CAPACITY];
    snprintf(path, sizeof path, "/%s", SPOKEN_CHAPTER_ONE_PATH);
    fake_hal_add_file(path, nullptr, 0);
    CHECK(player_play_path(&session.player(), path, 0, SEED));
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
    start(music, *fixture_library_open(&fixture), {skip_track, nullptr});
    play_music(music);
    PlayerStatus changed = step(music, 5000, true);
    CHECK_EQUAL(1, changed.track);
    CHECK(strcmp(music.recent().entries[0].path, SHOOT_TO_THRILL_PATH) == 0);
    ListenHistory &history = music.history_for_export(6500);
    CHECK_EQUAL(changed.track, history.track);
    CHECK_EQUAL(1500, history.record.played_ms);
    CHECK(!history.open);

    PlaybackSession book;
    start(book, spoken.library, {pause_spoken, nullptr});
    play_spoken(book);
    PlayerStatus paused = step(book, 5000, true);
    CHECK_EQUAL(PLAYER_PAUSED, paused.state);
    CHECK_EQUAL(123000, paused.position_ms);
    CHECK_EQUAL(123000, book.recent().entries[0].position_ms);
    Bookmark bookmark;
    CHECK(spoken_store_track(&book.spoken(), paused.track, &bookmark));
    CHECK_EQUAL(123000, bookmark.position_ms);
    CHECK_EQUAL(0, book.history_for_export(6500).record.played_ms);
}

static void reopen_applies_settings_then_resume_then_path_fallback(void)
{
    PlaybackSession session;
    const Library &library = *fixture_library_open(&fixture);
    start(session, library);
    settings.settings.volume = 21;
    settings.settings.repeat = REPEAT_ALL;
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK_EQUAL(21, session.status().volume);
    CHECK_EQUAL(REPEAT_ALL, session.status().repeat);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 5000, false));
    play_music(session);
    player_change_volume(&session.player(), 8);
    fake_hal_audio_set_position(42000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready,
                session.checkpoint(CheckpointReason::Shutdown, 5000, false));
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
    CHECK_EQUAL(42000, session.status().position_ms);
    CHECK_EQUAL(29, session.status().volume);

    const uint8_t invalid = 0;
    CHECK(hal_file_write(PLAYER_RESUME_PATH, &invalid, sizeof invalid));
    settings.settings.volume = 17;
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK(session.status().has_track);
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
    CHECK_EQUAL(42000, session.status().position_ms);
    CHECK_EQUAL(17, session.status().volume);
}

static void spoken_resume_survives_repeated_reopen(void)
{
    PlaybackSession session;
    start(session, spoken.library);
    play_spoken(session);
    fake_hal_audio_set_position(123000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 5000, false));
    uint16_t track = session.status().track;
    for (int attempt = 0; attempt < 3; attempt++) {
        session.reopen(spoken.library, settings, clock_value, SEED, {});
        PlayerResume resume = session.player().resume;
        CHECK(resume.position_for != nullptr);
        CHECK_EQUAL(123000, resume.position_for(resume.context, track));
    }
}

static void reopen_keeps_the_history_recorder_and_updates_its_clock(void)
{
    PlaybackSession session;
    const Library &library = *fixture_library_open(&fixture);
    start(session, library);
    play_music(session);
    step(session, 5000, true);
    CHECK_EQUAL(CheckpointStatus::Ready,
                session.checkpoint(CheckpointReason::Shutdown, 6500, true));
    ListenHistory &first = session.history_for_export(6500);
    uint32_t lifetime = first.session;
    uint32_t sequence = first.sequence;
    CHECK(lifetime > 0);
    WallClock next_clock{};
    session.reopen(library, settings, next_clock, SEED, {});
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
    start(session, *fixture_library_open(&fixture));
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
    start(session, spoken.library);
    play_spoken(session);
    fake_hal_audio_set_position(123000);
    step(session, 5000, false);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::SpokenSaveFailed,
                session.checkpoint(CheckpointReason::Rescan, 5000, false));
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
    start(session, *fixture_library_open(&fixture));
    play_music(session);
    step(session, 5000, true);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::RecentSaveFailed,
                session.checkpoint(CheckpointReason::Rescan, 5000, true));
    CHECK(session.recent().dirty);
    CHECK_EQUAL(PLAYER_PLAYING, session.status().state);
    int writes = fake_hal_write_attempts();
    step(session, 5999, true);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    step(session, 6000, true);
    CHECK(!session.recent().dirty);
    CHECK_EQUAL(5000, session.history_for_export(10000).record.played_ms);
}

static void resume_checkpoint_failure_does_not_close_history(void)
{
    PlaybackSession session;
    start(session, *fixture_library_open(&fixture));
    play_music(session);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Usb, 5000, false));
    step(session, 5000, true);
    fake_hal_fail_writes(1);
    CHECK_EQUAL(CheckpointStatus::ResumeSaveFailed,
                session.checkpoint(CheckpointReason::Rescan, 5000, true));
    CHECK_EQUAL(PLAYER_PLAYING, session.status().state);
    CHECK(session.player().save_pending);
    CHECK_EQUAL(5000, session.history_for_export(10000).record.played_ms);
}

static void usb_closes_a_play_after_history_is_disabled(void)
{
    PlaybackSession session;
    start(session, *fixture_library_open(&fixture));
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
        start(session, spoken.library);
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
    start(session, *fixture_library_open(&fixture));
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

struct FailingRead {
    ByteSource source;
    bool pending;
};

static bool fail_once(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    auto *source = static_cast<FailingRead *>(context);
    if (source->pending) {
        source->pending = false;
        return false;
    }
    return source->source.read(source->source.context, offset, buffer, length);
}

static void failed_identity_reads_do_not_trust_or_overwrite_valid_zero_ids(void)
{
    PlaybackSession session;
    Library &library = *fixture_library_open(&fixture);
    start(session, library);
    play_music(session);
    session.player().fingerprint = 0;
    fake_hal_audio_set_position(42000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 5000, false));
    fake_hal_audio_set_position(9000);
    step(session, 5100, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Usb, 5100, false));
    uint32_t saved = saved_hash(PLAYER_RESUME_PATH);
    FailingRead source{library.source, true};
    library.source = {fail_once, &source};
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK(!session.player().fingerprint_valid);
    CHECK(session.status().has_track);
    CHECK_EQUAL(9000, session.status().position_ms);
    CHECK_EQUAL(CheckpointStatus::ResumeSaveFailed,
                session.checkpoint(CheckpointReason::Rescan, 5100, false));
    CHECK_EQUAL(saved, saved_hash(PLAYER_RESUME_PATH));
    library.source = source.source;
}

static void invalidation_discards_ids_without_writes_and_revalidates_recovery(void)
{
    PlaybackSession session;
    start(session, spoken.library);
    play_spoken(session);
    fake_hal_audio_set_position(123000);
    step(session, 5000, false);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 5000, false));
    Library &library = *fixture_library_open(&fixture);
    session.reopen(library, settings, clock_value, SEED, {});
    play_music(session);
    fake_hal_audio_set_position(42000);
    step(session, 5500, true);
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 5500, true));
    uint32_t resume = saved_hash(PLAYER_RESUME_PATH);
    uint32_t bookmarks = saved_hash(SPOKEN_STORE_PATH);
    player_seek(&session.player(), 9000);
    CHECK(session.player().save_pending);
    uint8_t volume = session.status().volume;
    hal_audio_shutdown();
    library = {};
    int writes = fake_hal_write_attempts();
    session.invalidate_library();
    session.flush_resume(true);
    PlayerStatus inactive = step(session, 6000, true);
    CHECK(!inactive.has_track);
    CHECK_EQUAL(PLAYER_IDLE, inactive.state);
    CHECK_EQUAL(volume, inactive.volume);
    CHECK_EQUAL(0, session.player().queue.count);
    CHECK_EQUAL(0, session.player().up_next.count);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    CHECK_EQUAL(resume, saved_hash(PLAYER_RESUME_PATH));
    CHECK_EQUAL(bookmarks, saved_hash(SPOKEN_STORE_PATH));

    fixture_library_open(&fixture);
    LibraryTrack track;
    CHECK(library_read_track(&library, 0, &track));
    char *path = reinterpret_cast<char *>(fixture.bytes + library.sections[LIBRARY_STRINGS].offset +
                                          track.path);
    char *name = strstr(path, "Hells");
    CHECK(name != nullptr);
    *name = 'B';
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK(!session.status().has_track);
    CHECK_EQUAL(resume, saved_hash(PLAYER_RESUME_PATH));
    char absolute[PLAYER_PATH_CAPACITY];
    snprintf(absolute, sizeof absolute, "/%s", path);
    fake_hal_add_file(absolute, nullptr, 0);
    CHECK(player_play_path(&session.player(), absolute, 0, SEED));
    CHECK_EQUAL(CheckpointStatus::Ready, session.checkpoint(CheckpointReason::Rescan, 6000, false));
    session.reopen(library, settings, clock_value, SEED, {});
    CHECK(session.status().has_track);
    CHECK_EQUAL(PLAYER_PAUSED, session.status().state);
}

int main()
{
    spoken_library_open(&spoken);
    const TestCase cases[] = {
        TEST_CASE(followers_observe_controls_after_player_update),
        TEST_CASE(reopen_applies_settings_then_resume_then_path_fallback),
        TEST_CASE(spoken_resume_survives_repeated_reopen),
        TEST_CASE(reopen_keeps_the_history_recorder_and_updates_its_clock),
        TEST_CASE(disabling_history_closes_the_play_record),
        TEST_CASE(spoken_checkpoint_failure_preserves_playback_and_retry_interval),
        TEST_CASE(recent_checkpoint_failure_preserves_playback_and_retry_interval),
        TEST_CASE(resume_checkpoint_failure_does_not_close_history),
        TEST_CASE(usb_closes_a_play_after_history_is_disabled),
        TEST_CASE(best_effort_checkpoints_attempt_the_remaining_records),
        TEST_CASE(deferred_resume_writes_wait_for_permission_and_service_audio),
        TEST_CASE(failed_identity_reads_do_not_trust_or_overwrite_valid_zero_ids),
        TEST_CASE(invalidation_discards_ids_without_writes_and_revalidates_recovery),
    };
    int result = test_run_all(cases, TEST_CASE_COUNT(cases));
    spoken_library_close(&spoken);
    return result;
}
