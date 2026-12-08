#include <string.h>

#include "check.h"
#include "core/hash.h"
#include "engine/recent_store.h"
#include "fake_hal.h"
#include "fixture_library.h"

static FixtureLibrary fixture;
static RecentStore store;
static Player player;
static uint8_t disk[RECENT_FILE_BYTES];
static const char FIRST[] = "/AC DC/Back In Black/1-01 - Hells Bells.flac";
static const char SECOND[] = "/AC DC/Back In Black/1-02 - Shoot to Thrill.flac";

static void start(void)
{
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, NULL, RECENT_FILE_BYTES);
    Library *library = fixture_library_open(&fixture);
    player_init(&player, library);
    recent_store_load(&store, library);
}

static bool flush(uint32_t now_ms)
{
    return recent_store_flush(&store, (PlayerStatus){0}, now_ms);
}

static void capture(void)
{
    HalFile file;
    CHECK(hal_file_open(&file, RECENT_STORE_PATH));
    CHECK(hal_file_read(file, 0, disk, sizeof disk));
    hal_file_close(&file);
}

static void reload_disk(uint32_t length)
{
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, disk, length);
    recent_store_load(&store, player.library);
}

static void recent_keeps_five_folders_and_moves_the_selected_folder_first(void)
{
    start();
    const char *paths[] = {"/one/a.mp3",  "/two/a.mp3",  "/three/a.mp3",
                           "/four/a.mp3", "/five/a.mp3", "/six/a.mp3"};
    for (unsigned index = 0; index < sizeof paths / sizeof paths[0]; index++) {
        recent_store_put(&store, paths[index], index);
    }
    CHECK_EQUAL(5, store.count);
    CHECK(strcmp(store.entries[4].path, paths[1]) == 0);
    recent_store_put(&store, "/four/b.flac", 123000);
    CHECK_EQUAL(5, store.count);
    CHECK(strcmp(store.entries[0].path, "/four/b.flac") == 0);
    CHECK(strcmp(store.entries[1].path, paths[5]) == 0);
    CHECK_EQUAL(123000, store.entries[0].position_ms);
}

static void roots_prefixes_unicode_and_internal_storage_are_distinct(void)
{
    start();
    recent_store_put(&store, "/song.mp3", 1);
    recent_store_put(&store, "/other.flac", 2);
    CHECK_EQUAL(1, store.count);
    recent_store_put(&store, "/Music/a.mp3", 3);
    recent_store_put(&store, "/Music 2/a.mp3", 4);
    recent_store_put(&store, "/:internal/Music/a.mp3", 5);
    recent_store_put(&store, "/Музыка/Трек.flac", 6);
    CHECK_EQUAL(5, store.count);
    CHECK(!recent_same_folder("/Music/a.mp3", "/Music 2/a.mp3"));
    CHECK(!recent_same_folder("/Music/a.mp3", "/:internal/Music/a.mp3"));
    CHECK(flush(100));
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(5, store.count);
    CHECK(strcmp(store.entries[0].path, "/Музыка/Трек.flac") == 0);
}

static void invalid_and_overlong_paths_do_not_replace_a_valid_entry(void)
{
    start();
    recent_store_put(&store, FIRST, 1);
    char long_path[PLAYER_PATH_CAPACITY + 1];
    memset(long_path, 'a', sizeof long_path);
    long_path[0] = '/';
    long_path[sizeof long_path - 1] = '\0';
    recent_store_put(&store, long_path, 2);
    recent_store_put(&store, "", 3);
    recent_store_put(&store, "/", 4);
    recent_store_put(&store, "relative.mp3", 5);
    recent_store_put(&store, "/directory/", 6);
    CHECK_EQUAL(1, store.count);
    CHECK(strcmp(store.entries[0].path, FIRST) == 0);
}

static void two_banks_load_the_newest_complete_save(void)
{
    start();
    recent_store_put(&store, FIRST, 1000);
    CHECK(flush(1));
    recent_store_put(&store, SECOND, 2000);
    CHECK(flush(2));
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(2, store.sequence);
    CHECK(strcmp(store.entries[0].path, SECOND) == 0);
    CHECK_EQUAL(2000, store.entries[0].position_ms);
}

static void corrupt_or_torn_new_bank_preserves_the_previous_save(void)
{
    two_banks_load_the_newest_complete_save();
    disk[RECENT_BANK_BYTES + 100] ^= 1;
    reload_disk(sizeof disk);
    CHECK_EQUAL(1, store.sequence);
    CHECK(strcmp(store.entries[0].path, FIRST) == 0);
    CHECK_EQUAL(1000, store.entries[0].position_ms);
    reload_disk(RECENT_BANK_BYTES + 150);
    CHECK_EQUAL(1, store.sequence);
    CHECK_EQUAL(1, store.count);
    disk[20] ^= 1;
    reload_disk(sizeof disk);
    CHECK_EQUAL(0, store.count);
}

static void failed_writes_keep_changes_and_retry_without_a_write_storm(void)
{
    start();
    recent_store_put(&store, FIRST, 1234);
    fake_hal_fail_writes(2);
    CHECK(!flush(100));
    CHECK(store.dirty && store.failed);
    CHECK_EQUAL(0, store.sequence);
    int attempts = fake_hal_write_attempts();
    recent_store_follow(&store, (PlayerStatus){0}, 1099);
    CHECK_EQUAL(attempts, fake_hal_write_attempts());
    recent_store_follow(&store, (PlayerStatus){0}, 1100);
    CHECK_EQUAL(attempts + 1, fake_hal_write_attempts());
    CHECK(store.dirty);
    recent_store_follow(&store, (PlayerStatus){0}, 2100);
    CHECK(!store.dirty && !store.failed);
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(1234, store.entries[0].position_ms);
}

static void retry_timer_handles_clock_wrap(void)
{
    start();
    recent_store_put(&store, FIRST, 1);
    fake_hal_fail_writes(1);
    CHECK(!flush(UINT32_MAX - 499));
    int attempts = fake_hal_write_attempts();
    recent_store_follow(&store, (PlayerStatus){0}, 499);
    CHECK_EQUAL(attempts, fake_hal_write_attempts());
    recent_store_follow(&store, (PlayerStatus){0}, 500);
    CHECK_EQUAL(attempts + 1, fake_hal_write_attempts());
    CHECK(!store.dirty);
}

static void playback_updates_positions_and_pause_flushes_them(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 1234, 42));
    recent_store_follow(&store, player_status(&player), 100);
    CHECK_EQUAL(1, store.count);
    fake_hal_audio_set_position(5678);
    recent_store_follow(&store, player_status(&player), 200);
    CHECK_EQUAL(5678, store.entries[0].position_ms);
    CHECK(store.dirty);
    player_toggle_pause(&player);
    recent_store_follow(&store, player_status(&player), 300);
    CHECK(!store.dirty);
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(5678, store.entries[0].position_ms);
}

static void recent_resume_resolves_paths_after_track_ids_change(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 0, 42));
    uint16_t first = player_status(&player).track;
    CHECK(player_play_path(&player, SECOND, 0, 42));
    uint16_t second = player_status(&player).track;
    recent_store_put(&store, FIRST, 42000);
    CHECK(flush(10));
    LibrarySectionInfo section = player.library->sections[LIBRARY_TRACKS];
    uint8_t temp[64];
    CHECK(section.record_size <= sizeof temp);
    uint8_t *a = fixture.bytes + section.offset + (uint32_t)first * section.record_size;
    uint8_t *b = fixture.bytes + section.offset + (uint32_t)second * section.record_size;
    memcpy(temp, a, section.record_size);
    memcpy(a, b, section.record_size);
    memcpy(b, temp, section.record_size);
    recent_store_load(&store, player.library);
    CHECK(player_play_path(&player, store.entries[0].path, store.entries[0].position_ms, 42));
    CHECK_EQUAL(second, player_status(&player).track);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(42000, fake_hal_audio_last_seek());
}

static void missing_recent_file_keeps_the_current_playback(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 1000, 42));
    CHECK(!player_play_path(&player, "/deleted/track.flac", 2000, 42));
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(1000, fake_hal_audio_last_seek());
}

static void cue_recent_positions_survive_a_reload_as_absolute_media_time(void)
{
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, NULL, RECENT_FILE_BYTES);
    player_init(&player, fixture_cue_library_open(&fixture));
    recent_store_load(&store, player.library);
    CHECK(player_play_path(&player, "/CUE/album.wav", 1247, 42));
    CHECK_EQUAL(234, player_status(&player).position_ms);
    recent_store_follow(&store, player_status(&player), 100);
    CHECK_EQUAL(1247, store.entries[0].position_ms);
    fake_hal_audio_set_position(567);
    player_toggle_pause(&player);
    recent_store_follow(&store, player_status(&player), 200);
    CHECK_EQUAL(1580, store.entries[0].position_ms);
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(1580, store.entries[0].position_ms);
    CHECK(player_play_path(&player, store.entries[0].path, store.entries[0].position_ms, 42));
    CHECK_EQUAL(76, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(567, player_status(&player).position_ms);
    fake_hal_audio_finish_track();
    player_update(&player, 300);
    recent_store_follow(&store, player_status(&player), 300);
    CHECK_EQUAL(2013, store.entries[0].position_ms);
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(cue_recent_positions_survive_a_reload_as_absolute_media_time),
        TEST_CASE(recent_keeps_five_folders_and_moves_the_selected_folder_first),
        TEST_CASE(roots_prefixes_unicode_and_internal_storage_are_distinct),
        TEST_CASE(invalid_and_overlong_paths_do_not_replace_a_valid_entry),
        TEST_CASE(two_banks_load_the_newest_complete_save),
        TEST_CASE(corrupt_or_torn_new_bank_preserves_the_previous_save),
        TEST_CASE(failed_writes_keep_changes_and_retry_without_a_write_storm),
        TEST_CASE(retry_timer_handles_clock_wrap),
        TEST_CASE(playback_updates_positions_and_pause_flushes_them),
        TEST_CASE(recent_resume_resolves_paths_after_track_ids_change),
        TEST_CASE(missing_recent_file_keeps_the_current_playback),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
