#include <string.h>

#include "check.h"
#include "core/hash.h"
#include "engine/recent_store.h"
#include "fake_hal.h"
static RecentStore store;
static Player player;
static uint8_t disk[RECENT_FILE_BYTES];
static const char FIRST[] = "/Music/one.wav";
static const char SECOND[] = "/Music/two.wav";
static const uint8_t WAV[1440044] = {'R', 'I', 'F',  'F',  0x24, 0xf9, 0x15, 0,    'W',  'A',  'V',
                                     'E', 'f', 'm',  't',  ' ',  16,   0,    0,    0,    1,    0,
                                     1,   0,   0x40, 0x1f, 0,    0,    0x40, 0x1f, 0,    0,    1,
                                     0,   8,   0,    'd',  'a',  't',  'a',  0,    0xf9, 0x15, 0};
static const uint8_t CUE[] = "FILE \"album.wav\" WAVE\n"
                             "  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n"
                             "  TRACK 02 AUDIO\n    INDEX 01 00:01:01\n";

static void files(void)
{
    fake_hal_add_file(FIRST, WAV, sizeof WAV);
    fake_hal_add_file(SECOND, WAV, sizeof WAV);
    fake_hal_add_file("/CUE/album.wav", WAV, sizeof WAV);
    fake_hal_add_file("/CUE/album.cue", CUE, sizeof CUE - 1);
    fake_hal_add_directory_entry("/Music", "one.wav", false, false);
    fake_hal_add_directory_entry("/Music", "two.wav", false, false);
    fake_hal_add_directory_entry("/CUE", "album.wav", false, false);
    fake_hal_add_directory_entry("/CUE", "album.cue", false, false);
}

static void put(const char *path, uint32_t position)
{
    PlaybackLocation location = {.position_ms = position};
    size_t length = strlen(path);
    memcpy(location.path, path, length < sizeof location.path ? length + 1 : sizeof location.path);
    recent_store_put(&store, &location);
}

static void start(void)
{
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, NULL, RECENT_FILE_BYTES);
    files();
    player = (Player){0};
    player_init(&player);
    recent_store_load(&store);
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
    files();
    recent_store_load(&store);
}

static void recent_keeps_five_folders_and_moves_the_selected_folder_first(void)
{
    start();
    const char *paths[] = {"/one/a.mp3",  "/two/a.mp3",  "/three/a.mp3",
                           "/four/a.mp3", "/five/a.mp3", "/six/a.mp3"};
    for (unsigned index = 0; index < sizeof paths / sizeof paths[0]; index++) {
        put(paths[index], index);
    }
    CHECK_EQUAL(5, store.count);
    CHECK(strcmp(store.entries[4].path, paths[1]) == 0);
    put("/four/b.flac", 123000);
    CHECK_EQUAL(5, store.count);
    CHECK(strcmp(store.entries[0].path, "/four/b.flac") == 0);
    CHECK(strcmp(store.entries[1].path, paths[5]) == 0);
    CHECK_EQUAL(123000, store.entries[0].position_ms);
}

static void roots_prefixes_unicode_and_internal_storage_are_distinct(void)
{
    start();
    put("/song.mp3", 1);
    put("/other.flac", 2);
    CHECK_EQUAL(1, store.count);
    put("/Music/a.mp3", 3);
    put("/Music 2/a.mp3", 4);
    put("/:internal/Music/a.mp3", 5);
    put("/Музыка/Трек.flac", 6);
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
    put(FIRST, 1);
    char long_path[PLAYER_PATH_CAPACITY + 1];
    memset(long_path, 'a', sizeof long_path);
    long_path[0] = '/';
    long_path[sizeof long_path - 1] = '\0';
    put(long_path, 2);
    put("", 3);
    put("/", 4);
    put("relative.mp3", 5);
    put("/directory/", 6);
    CHECK_EQUAL(1, store.count);
    CHECK(strcmp(store.entries[0].path, FIRST) == 0);
}

static void two_banks_load_the_newest_complete_save(void)
{
    start();
    put(FIRST, 1000);
    CHECK(flush(1));
    put(SECOND, 2000);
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
    disk[100] ^= 1;
    reload_disk(sizeof disk);
    CHECK_EQUAL(1, store.sequence);
    CHECK(strcmp(store.entries[0].path, FIRST) == 0);
    CHECK_EQUAL(1000, store.entries[0].position_ms);
    disk[RECENT_BANK_BYTES + 20] ^= 1;
    reload_disk(sizeof disk);
    CHECK_EQUAL(0, store.count);

    two_banks_load_the_newest_complete_save();
    put(FIRST, 3000);
    CHECK(flush(3));
    capture();
    reload_disk(RECENT_BANK_BYTES + 150);
    CHECK_EQUAL(2, store.sequence);
    CHECK_EQUAL(1, store.count);
    CHECK(strcmp(store.entries[0].path, SECOND) == 0);
    CHECK_EQUAL(2000, store.entries[0].position_ms);
}

static void failed_writes_keep_changes_and_retry_without_a_write_storm(void)
{
    start();
    put(FIRST, 1234);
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
    put(FIRST, 1);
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

static void recent_resume_preserves_the_exact_path_and_position(void)
{
    start();
    put(FIRST, 42000);
    CHECK(flush(10));
    capture();
    reload_disk(sizeof disk);
    CHECK(player_play_location(&player, &store.entries[0], 42, false));
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(42000, fake_hal_audio_play_start());
}

static void missing_recent_file_keeps_the_current_playback(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 1000, 42));
    CHECK(!player_play_path(&player, "/deleted/track.flac", 2000, 42));
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(1000, fake_hal_audio_play_start());
}

static void cue_recent_positions_survive_a_reload_as_absolute_media_time(void)
{
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, NULL, RECENT_FILE_BYTES);
    files();
    player = (Player){0};
    player_init(&player);
    recent_store_load(&store);
    CHECK(player_play_entry(&player, "/CUE/album.cue", 1, 42));
    fake_hal_audio_set_position(234);
    recent_store_follow(&store, player_status(&player), 100);
    CHECK_EQUAL(1247, store.entries[0].position_ms);
    fake_hal_audio_set_position(567);
    player_toggle_pause(&player);
    recent_store_follow(&store, player_status(&player), 200);
    CHECK_EQUAL(1580, store.entries[0].position_ms);
    capture();
    reload_disk(sizeof disk);
    CHECK_EQUAL(1580, store.entries[0].position_ms);
    CHECK(player_play_location(&player, &store.entries[0], 42, false));
    CHECK_EQUAL(76, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(567, player_status(&player).position_ms);
}

static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) {
        bytes[i] = (uint8_t)(value >> (8 * i));
    }
}

static void legacy_migration_keeps_old_banks_when_the_new_write_fails(void)
{
    memset(disk, 0, sizeof disk);
    uint8_t *legacy = disk + 2048;
    memcpy(legacy, "ERCT", 4);
    put_u32(legacy + 4, 1);
    put_u32(legacy + 8, 7);
    put_u32(legacy + 12, 1);
    memcpy(legacy + 16, FIRST, sizeof FIRST);
    put_u32(legacy + 16 + PLAYER_PATH_CAPACITY, 42000);
    put_u32(legacy + 2044, hash_update(HASH_START, legacy, 2044));
    uint32_t original = hash_update(HASH_START, disk, 4096);
    reload_disk(4096);
    fake_hal_set_grow_limit(4096);
    CHECK_EQUAL(HAL_RESERVE_NO_SPACE, hal_file_grow(RECENT_STORE_PATH, RECENT_FILE_BYTES));
    recent_store_load(&store);
    CHECK_EQUAL(7, store.sequence);
    CHECK_EQUAL(42000, store.entries[0].position_ms);
    CHECK(store.entries[0].source[0] == 0);
    CHECK(player_play_location(&player, &store.entries[0], 42, true));
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(42000, player_status(&player).position_ms);
    fake_hal_set_grow_limit(0);
    CHECK_EQUAL(HAL_RESERVE_CREATED, hal_file_grow(RECENT_STORE_PATH, RECENT_FILE_BYTES));
    put(FIRST, 43000);
    fake_hal_fail_writes(1);
    CHECK(!flush(100));
    capture();
    CHECK_EQUAL(original, hash_update(HASH_START, disk, 4096));
    reload_disk(sizeof disk);
    CHECK_EQUAL(42000, store.entries[0].position_ms);
    put(FIRST, 43000);
    CHECK(flush(200));
    capture();
    CHECK_EQUAL(original, hash_update(HASH_START, disk, 4096));
    CHECK(memcmp(disk + 4096, "ERCT", 4) == 0);
    reload_disk(sizeof disk);
    CHECK_EQUAL(43000, store.entries[0].position_ms);
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(legacy_migration_keeps_old_banks_when_the_new_write_fails),
        TEST_CASE(cue_recent_positions_survive_a_reload_as_absolute_media_time),
        TEST_CASE(recent_keeps_five_folders_and_moves_the_selected_folder_first),
        TEST_CASE(roots_prefixes_unicode_and_internal_storage_are_distinct),
        TEST_CASE(invalid_and_overlong_paths_do_not_replace_a_valid_entry),
        TEST_CASE(two_banks_load_the_newest_complete_save),
        TEST_CASE(corrupt_or_torn_new_bank_preserves_the_previous_save),
        TEST_CASE(failed_writes_keep_changes_and_retry_without_a_write_storm),
        TEST_CASE(retry_timer_handles_clock_wrap),
        TEST_CASE(playback_updates_positions_and_pause_flushes_them),
        TEST_CASE(recent_resume_preserves_the_exact_path_and_position),
        TEST_CASE(missing_recent_file_keeps_the_current_playback),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
