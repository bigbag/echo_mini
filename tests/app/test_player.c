#include <stdio.h>
#include <string.h>

#include "check.h"
#include "engine/player.h"
#include "fake_hal.h"

static Player player;
static uint8_t tagged_audio[65536];
static uint32_t tagged_audio_size;
static const uint8_t cue[] = "TITLE \"Album\"\n"
                             "FILE \"image.mp3\" MP3\n"
                             "  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n"
                             "  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:00:25\n"
                             "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:00:50\n";
static const uint8_t list[] = "1.mp3\n2.mp3\n";

static void add(const char *folder, const char *name, const char *path)
{
    fake_hal_add_directory_entry(folder, name, false, false);
    fake_hal_add_file(path, tagged_audio, tagged_audio_size);
}

static void setup(void)
{
    if (!tagged_audio_size) {
        FILE *file = fopen(ECHO_FIXTURE_DIR "/tags/id3v24.mp3", "rb");
        CHECK(file != NULL);
        tagged_audio_size = (uint32_t)fread(tagged_audio, 1, sizeof tagged_audio, file);
        CHECK(tagged_audio_size > 0 && !ferror(file) && feof(file));
        fclose(file);
    }
    fake_hal_reset();
    fake_hal_add_file(PLAYER_RESUME_PATH, NULL, 4096);
    add("/Album", "1.mp3", "/Album/1.mp3");
    add("/Album", "2.mp3", "/Album/2.mp3");
    add("/Other", "3.mp3", "/Other/3.mp3");
    add("/Album", "image.mp3", "/Album/image.mp3");
    fake_hal_add_file("/Album/album.cue", cue, sizeof cue - 1);
    fake_hal_add_file("/Album/list.m3u", list, sizeof list - 1);
    player_init(&player);
    player.folder_order = FOLDER_ORDER_NAMES;
}

static void start(void)
{
    setup();
    CHECK(player_play_path(&player, "/Album/1.mp3", 0, 7));
}

static void direct_playback_uses_folder_and_gapless_handover(void)
{
    start();
    PlayerStatus before = player_status(&player);
    CHECK_EQUAL(PLAYER_PLAYING, before.state);
    CHECK(before.has_track);
    CHECK_EQUAL(1045, before.duration_ms);
    CHECK_EQUAL(1, before.place.number);
    CHECK_EQUAL(3, before.place.total);
    CHECK(before.file && strcmp(before.file->path, "/Album/1.mp3") == 0);
    CHECK(strcmp(before.file->title, "Svefn-g-englar \xe2\x9c\x93") == 0);
    CHECK(strcmp(before.file->artist, "Sigur R\xc3\xb3s") == 0);
    CHECK(strcmp(before.file->album, "\xc3\x81g\xc3\xa6tis byrjun") == 0);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/2.mp3") == 0);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    PlayerStatus after = player_status(&player);
    CHECK(after.file && strcmp(after.file->path, "/Album/2.mp3") == 0);
    CHECK(before.track != after.track);
    CHECK_EQUAL(1, fake_hal_audio_play_count());
}

static void failed_selection_preserves_the_active_queue(void)
{
    start();
    uint32_t token = player_status(&player).track;
    fake_hal_add_directory_entry("/Album", "missing.mp3", false, false);
    CHECK(!player_play_path(&player, "/Album/missing.mp3", 0, 7));
    CHECK(!player_play_path(&player, "/Missing/no.mp3", 0, 7));
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
    CHECK_EQUAL(token, player_status(&player).track);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/2.mp3") == 0);
    player_skip(&player, 1);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/Album/2.mp3") == 0);
}

static void missing_files_do_not_block_gapless_or_manual_navigation(void)
{
    setup();
    add("/Gaps", "1.mp3", "/Gaps/1.mp3");
    fake_hal_add_directory_entry("/Gaps", "2.mp3", false, false);
    add("/Gaps", "3.mp3", "/Gaps/3.mp3");
    CHECK(player_play_path(&player, "/Gaps/1.mp3", 0, 7));
    CHECK(!player_play_path(&player, "/Gaps/2.mp3", 0, 7));
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Gaps/3.mp3") == 0);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK(strcmp(player_status(&player).file->path, "/Gaps/3.mp3") == 0);
    player_skip(&player, -1);
    CHECK(strcmp(player_status(&player).file->path, "/Gaps/1.mp3") == 0);
    player_skip(&player, 1);
    CHECK(strcmp(player_status(&player).file->path, "/Gaps/3.mp3") == 0);
    player_skip(&player, -1);
    fake_hal_audio_fail_track();
    player_update(&player, 200);
    CHECK(strcmp(player_status(&player).file->path, "/Gaps/3.mp3") == 0);
}

static void missing_remaining_files_terminate_lookahead_and_navigation(void)
{
    setup();
    add("/Gaps", "1.mp3", "/Gaps/1.mp3");
    fake_hal_add_directory_entry("/Gaps", "2.mp3", false, false);
    fake_hal_add_directory_entry("/Gaps", "3.mp3", false, false);
    CHECK(player_play_path(&player, "/Gaps/1.mp3", 0, 7));
    CHECK(fake_hal_audio_queued_path() == NULL);
    player_skip(&player, 1);
    CHECK(strcmp(player_status(&player).file->path, "/Gaps/1.mp3") == 0);
    player_set_repeat(&player, REPEAT_ALL);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Gaps/1.mp3") == 0);
}

static void shuffled_navigation_skips_an_unreadable_fat_entry(void)
{
    bool found = false;
    FileTrack later;
    for (uint32_t seed = 0; seed < 256; seed++) {
        setup();
        add("/Gaps", "1.mp3", "/Gaps/1.mp3");
        fake_hal_add_directory_entry("/Gaps", "2.mp3", false, false);
        add("/Gaps", "3.mp3", "/Gaps/3.mp3");
        CHECK(player_play_path(&player, "/Gaps/1.mp3", 0, seed));
        player_set_shuffle(&player, SHUFFLE_SONGS, seed);
        PlayQueueCursor missing, next;
        FileTrack unavailable;
        if (play_queue_neighbor(&player.queue, 1, false, &missing) &&
            !play_queue_track_at(&player.queue, missing, &unavailable) &&
            play_queue_step(&player.queue, missing, 1, false, &next) &&
            play_queue_track_at(&player.queue, next, &later)) {
            found = true;
            break;
        }
    }
    CHECK(found);
    CHECK(strcmp(later.path, "/Gaps/3.mp3") == 0);
    CHECK(strcmp(fake_hal_audio_queued_path(), later.path) == 0);
    player_skip(&player, 1);
    CHECK(strcmp(player_status(&player).file->path, later.path) == 0);
}

static void missing_playlist_entry_is_skipped_but_not_selected_explicitly(void)
{
    static const uint8_t entries[] = "1.mp3\nmissing.mp3\n2.mp3\n";
    setup();
    fake_hal_add_file("/Album/gaps.m3u", entries, sizeof entries - 1);
    CHECK(player_play_entry(&player, "/Album/gaps.m3u", 0, 7));
    CHECK(!player_play_entry(&player, "/Album/gaps.m3u", 1, 7));
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/2.mp3") == 0);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    player_skip(&player, -1);
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
}

static void unicode_paths_and_shuffle_keep_the_selected_file(void)
{
    setup();
    add("/Bj\xc3\xb6rk", "J\xc3\xb3ga.mp3", "/Bj\xc3\xb6rk/J\xc3\xb3ga.mp3");
    CHECK(player_play_path(&player, "/Bj\xc3\xb6rk/J\xc3\xb3ga.mp3", 500, 7));
    CHECK(strcmp(player_status(&player).file->path, "/Bj\xc3\xb6rk/J\xc3\xb3ga.mp3") == 0);
    CHECK_EQUAL(500, player_status(&player).position_ms);
    CHECK(player_play_path(&player, "/Album/2.mp3", 0, 7));
    uint32_t token = player_status(&player).track;
    int plays = fake_hal_audio_play_count();
    player_set_shuffle(&player, SHUFFLE_SONGS, 17);
    CHECK_EQUAL(token, player_status(&player).track);
    CHECK_EQUAL(plays, fake_hal_audio_play_count());
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    CHECK(fake_hal_audio_queued_path() != NULL);
    player_set_shuffle(&player, SHUFFLE_OFF, 17);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/image.mp3") == 0);
}

static void previous_restart_and_paused_skip_keep_their_positions(void)
{
    start();
    player_skip(&player, 1);
    fake_hal_audio_set_position(5000);
    player_skip(&player, -1);
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
    fake_hal_audio_set_position(1000);
    player_toggle_pause(&player);
    player_skip(&player, -1);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
    player_seek(&player, 9000);
    player_toggle_pause(&player);
    CHECK_EQUAL(9000, fake_hal_audio_play_start());
}

static void repeat_changes_preserve_a_taken_next_track(void)
{
    start();
    fake_hal_audio_take_next();
    player_set_repeat(&player, REPEAT_ONE);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/2.mp3") == 0);
}

static void shuffle_changes_preserve_a_taken_next_track(void)
{
    start();
    fake_hal_audio_take_next();
    player_set_shuffle(&player, SHUFFLE_SONGS, 17);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    CHECK_EQUAL(SHUFFLE_SONGS, player_status(&player).shuffle);
    CHECK_EQUAL(SHUFFLE_SONGS, player.queue.shuffle);
}

static void failed_shuffle_changes_keep_the_prepared_successor(void)
{
    for (unsigned disable = 0; disable < 2; disable++) {
        start();
        if (disable) {
            player_set_shuffle(&player, SHUFFLE_SONGS, 17);
        }
        char next[PLAYER_PATH_CAPACITY];
        strcpy(next, fake_hal_audio_queued_path());
        ShuffleMode before = player.queue.shuffle;
        ShuffleMode wanted = disable ? SHUFFLE_OFF : SHUFFLE_SONGS;
        uint32_t token = player_status(&player).track;
        fake_hal_set_empty_card(true);
        player_set_shuffle(&player, wanted, 23);
        CHECK_EQUAL(before, player.queue.shuffle);
        CHECK_EQUAL(token, player_status(&player).track);
        CHECK(strcmp(next, fake_hal_audio_queued_path()) == 0);
        fake_hal_set_empty_card(false);
        fake_hal_audio_finish_track();
        player_update(&player, 100);
        CHECK(strcmp(next, player_status(&player).file->path) == 0);
        CHECK_EQUAL(wanted, player.queue.shuffle);
        CHECK_EQUAL(1, fake_hal_audio_play_count());
    }
}

static void shuffle_preparation_preserves_a_successor_that_becomes_current(void)
{
    start();
    uint32_t token = player_status(&player).track;
    fake_hal_audio_finish_on_service();
    player_set_shuffle(&player, SHUFFLE_SONGS, 17);
    PlayerStatus status = player_status(&player);
    CHECK(strcmp(status.file->path, "/Album/2.mp3") == 0);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/Album/2.mp3") == 0);
    CHECK(token != status.track);
    CHECK_EQUAL(SHUFFLE_SONGS, player.queue.shuffle);
    CHECK_EQUAL(1, fake_hal_audio_play_count());
}

static void eof_resets_replay_and_saved_positions(void)
{
    static const PlaybackLocation cases[] = {
        {.path = "/Other/3.mp3", .position_ms = 500},
        {.path = "/Album/image.mp3", .source = "/Album/album.cue", .position_ms = 766, .entry = 2}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        setup();
        CHECK(player_play_location(&player, &cases[i], 7, false));
        CHECK(fake_hal_audio_queued_path() == NULL);
        fake_hal_audio_finish_track();
        player_update(&player, 100);
        CHECK_EQUAL(PLAYER_IDLE, player_status(&player).state);
        CHECK_EQUAL(0, player_status(&player).position_ms);
        CHECK(player_save(&player));
        Player restored;
        player_init(&restored);
        CHECK(player_restore(&restored));
        CHECK_EQUAL(0, player_status(&restored).position_ms);
        CHECK_EQUAL(cases[i].entry, player_status(&restored).entry);
        player_toggle_pause(&player);
        CHECK_EQUAL(0, fake_hal_audio_play_start());
        CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
    }
}

static void shuffled_gapless_handover_keeps_the_source_ordinal(void)
{
    bool found = false;
    for (uint32_t seed = 0; seed < 256; seed++) {
        start();
        player_set_shuffle(&player, SHUFFLE_SONGS, seed);
        if (player.queue.shuffle_offset != 0 && fake_hal_audio_queued_path()) {
            found = true;
            break;
        }
    }
    CHECK(found);
    char selected[PLAYER_PATH_CAPACITY];
    strcpy(selected, fake_hal_audio_queued_path());
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK(strcmp(player_status(&player).file->path, selected) == 0);
    player_set_shuffle(&player, SHUFFLE_OFF, 0);
    if (strcmp(selected, "/Album/2.mp3") == 0) {
        CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/image.mp3") == 0);
    } else {
        CHECK(strcmp(selected, "/Album/image.mp3") == 0);
        CHECK(fake_hal_audio_queued_path() == NULL);
    }
}

static void jumping_past_a_paused_spoken_file_keeps_the_next_file_paused(void)
{
    setup();
    add("/Audiobooks/Book", "1.mp3", "/Audiobooks/Book/1.mp3");
    add("/Audiobooks/Book", "2.mp3", "/Audiobooks/Book/2.mp3");
    CHECK(player_play_path(&player, "/Audiobooks/Book/1.mp3", 0, 7));
    CHECK(player_status(&player).spoken);
    player_toggle_pause(&player);
    player_jump(&player, 30000);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK(strcmp(player_status(&player).file->path, "/Audiobooks/Book/2.mp3") == 0);
    CHECK_EQUAL(1, fake_hal_audio_play_count());
    player_toggle_pause(&player);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/Audiobooks/Book/2.mp3") == 0);
}

static void pause_seek_queue_jump_and_repeat_obey_folder_order(void)
{
    start();
    player_toggle_pause(&player);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(HAL_AUDIO_PAUSED, fake_hal_audio_state());
    CHECK(player_jump_to_queue(&player, (PlayQueueCursor){.position = 1}));
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    CHECK_EQUAL(1, fake_hal_audio_play_count());
    player_seek(&player, 900);
    player_toggle_pause(&player);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
    CHECK_EQUAL(900, fake_hal_audio_play_start());
    player_set_repeat(&player, REPEAT_ONE);
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/2.mp3") == 0);
    player_set_repeat(&player, REPEAT_ALL);
    CHECK(player_jump_to_queue(&player, (PlayQueueCursor){.position = 2}));
    CHECK(strcmp(fake_hal_audio_queued_path(), "/Album/1.mp3") == 0);
    player_set_repeat(&player, REPEAT_OFF);
    CHECK(fake_hal_audio_queued_path() == NULL);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK_EQUAL(PLAYER_IDLE, player_status(&player).state);
}

static void queue_jumps_skip_refused_files_and_obey_repeat(void)
{
    static const struct {
        uint16_t position;
        RepeatMode repeat;
        bool started;
        const char *path;
    } cases[] = {{1, REPEAT_OFF, true, "/Album/image.mp3"},
                 {2, REPEAT_OFF, false, "/Album/image.mp3"},
                 {2, REPEAT_ALL, true, "/Album/1.mp3"}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        start();
        player_set_repeat(&player, cases[i].repeat);
        fake_hal_audio_refuse_plays(1);
        CHECK_EQUAL(
            cases[i].started,
            player_jump_to_queue(&player, (PlayQueueCursor){.position = cases[i].position}));
        PlayerStatus status = player_status(&player);
        CHECK_EQUAL(cases[i].started ? PLAYER_PLAYING : PLAYER_IDLE, status.state);
        CHECK(strcmp(status.file->path, cases[i].path) == 0);
        CHECK_EQUAL(1, player.refusal_count);
    }
}

static void format_belongs_only_to_the_current_audio_token(void)
{
    start();
    HalAudioFormat format = {.codec = HAL_AUDIO_CODEC_FLAC,
                             .sample_rate = 96000,
                             .bits_per_sample = 24,
                             .channels = 2,
                             .bitrate_kbps = 2304};
    fake_hal_audio_set_format(format);
    PlayerStatus status = player_status(&player);
    CHECK_EQUAL(HAL_AUDIO_CODEC_FLAC, status.format.codec);
    CHECK_EQUAL(96000, status.format.sample_rate);
    CHECK_EQUAL(24, status.format.bits_per_sample);
    CHECK_EQUAL(2304, status.format.bitrate_kbps);
    fake_hal_audio_set_token(status.track + 100);
    CHECK_EQUAL(HAL_AUDIO_CODEC_UNKNOWN, player_status(&player).format.codec);
}

static void browsing_another_folder_does_not_change_playback_neighbors(void)
{
    start();
    HalDir dir;
    HalDirEntry entry;
    CHECK(hal_dir_open(&dir, "/Other"));
    CHECK(hal_dir_next(&dir, &entry));
    hal_dir_close(&dir);
    player_skip(&player, 1);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    player_skip(&player, -1);
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
}

static void failed_tracks_are_skipped_and_exhaustion_stops(void)
{
    start();
    fake_hal_audio_fail_track();
    player_update(&player, 100);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
    CHECK(strcmp(player_status(&player).file->path, "/Album/2.mp3") == 0);
    player_set_repeat(&player, REPEAT_ALL);
    fake_hal_audio_fail_track();
    fake_hal_audio_refuse_plays(10);
    player_update(&player, 200);
    CHECK_EQUAL(PLAYER_IDLE, player_status(&player).state);
    CHECK_EQUAL(3, player.refusal_count);
}

static void cue_ranges_survive_pause_seek_repeat_and_handover(void)
{
    setup();
    CHECK(player_play_entry(&player, "/Album/album.cue", 0, 7));
    CHECK_EQUAL(333, player_status(&player).duration_ms);
    CHECK_EQUAL(0, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(25, fake_hal_audio_playing_range().end_cd_frame);
    CHECK_EQUAL(25, fake_hal_audio_queued_range().start_cd_frame);
    CHECK_EQUAL(50, fake_hal_audio_queued_range().end_cd_frame);
    player_seek(&player, 250);
    CHECK_EQUAL(250, player_status(&player).position_ms);
    player_toggle_pause(&player);
    player_skip(&player, 1);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(0, player_status(&player).position_ms);
    CHECK(strcmp(player_status(&player).file->title, "Second") == 0);
    player_toggle_pause(&player);
    CHECK_EQUAL(25, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(50, fake_hal_audio_playing_range().end_cd_frame);
    player_set_repeat(&player, REPEAT_ONE);
    CHECK_EQUAL(25, fake_hal_audio_queued_range().start_cd_frame);
    CHECK_EQUAL(50, fake_hal_audio_queued_range().end_cd_frame);
    player_set_repeat(&player, REPEAT_OFF);
    fake_hal_audio_finish_track();
    player_update(&player, 100);
    CHECK_EQUAL(50, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(3, player_status(&player).place.number);
    CHECK(strcmp(player_status(&player).file->title, "Third") == 0);
}

static void cue_entry_seek_and_resume_keep_the_absolute_location(void)
{
    setup();
    CHECK(player_play_entry(&player, "/Album/album.cue", 1, 7));
    CHECK_EQUAL(25, fake_hal_audio_playing_range().start_cd_frame);
    player_seek(&player, 234);
    CHECK(player_save(&player));
    Player restored;
    player_init(&restored);
    restored.folder_order = FOLDER_ORDER_NAMES;
    CHECK(player_restore(&restored));
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&restored).state);
    CHECK_EQUAL(234, player_status(&restored).position_ms);
    CHECK_EQUAL(1, player_status(&restored).entry);
    player_toggle_pause(&restored);
    CHECK_EQUAL(234, fake_hal_audio_play_start());
    CHECK_EQUAL(25, fake_hal_audio_playing_range().start_cd_frame);
}

static void changed_playlist_never_restores_the_wrong_file(void)
{
    setup();
    PlaybackLocation location = {
        .path = "/Album/1.mp3", .source = "/Album/list.m3u", .position_ms = 234, .entry = 1};
    CHECK(player_play_location(&player, &location, 7, true));
    CHECK(strcmp(player_status(&player).file->path, "/Album/1.mp3") == 0);
    CHECK_EQUAL(234, player_status(&player).position_ms);
}

static void save_failure_keeps_the_previous_bank_and_retries(void)
{
    start();
    fake_hal_audio_set_position(100);
    CHECK(player_save(&player));
    fake_hal_audio_set_position(900);
    fake_hal_fail_writes(1);
    fake_hal_set_milliseconds(UINT32_MAX - 500);
    CHECK(!player_save(&player));
    Player restored;
    player_init(&restored);
    CHECK(player_restore(&restored));
    CHECK_EQUAL(100, player_status(&restored).position_ms);
    int attempts = fake_hal_write_attempts();
    fake_hal_set_milliseconds(498);
    player_flush_save(&player);
    CHECK_EQUAL(attempts, fake_hal_write_attempts());
    fake_hal_set_milliseconds(499);
    player_flush_save(&player);
    CHECK_EQUAL(attempts + 1, fake_hal_write_attempts());
    player_init(&restored);
    CHECK(player_restore(&restored));
    CHECK_EQUAL(900, player_status(&restored).position_ms);
}

static void paused_seek_survives_another_restore(void)
{
    start();
    fake_hal_audio_set_position(500);
    player_toggle_pause(&player);
    CHECK(player_save(&player));
    Player restored;
    player_init(&restored);
    CHECK(player_restore(&restored));
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&restored).state);
    player_seek(&restored, 900);
    CHECK(player_save(&restored));
    Player restarted;
    player_init(&restarted);
    CHECK(player_restore(&restarted));
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&restarted).state);
    CHECK_EQUAL(900, player_status(&restarted).position_ms);
    player_toggle_pause(&restarted);
    CHECK_EQUAL(900, fake_hal_audio_play_start());
    CHECK(strcmp(fake_hal_audio_playing_path(), "/Album/1.mp3") == 0);
}

static void periodic_and_paused_saves_wait_for_flush(void)
{
    start();
    player_flush_save(&player);
    int writes = fake_hal_write_attempts();
    fake_hal_audio_set_position(200);
    player_toggle_pause(&player);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    player_flush_save(&player);
    CHECK_EQUAL(writes + 1, fake_hal_write_attempts());
    player_flush_save(&player);
    CHECK_EQUAL(writes + 1, fake_hal_write_attempts());
    player_toggle_pause(&player);
    fake_hal_audio_set_position(400);
    player_update(&player, PLAYER_SAVE_INTERVAL_MS);
    player_flush_save(&player);
    CHECK_EQUAL(writes + 2, fake_hal_write_attempts());
    Player restored;
    player_init(&restored);
    CHECK(player_restore(&restored));
    CHECK_EQUAL(400, player_status(&restored).position_ms);
}

static void release_and_jack_unplug_pause_without_writing(void)
{
    start();
    uint32_t token = player_status(&player).track;
    player_toggle_pause(&player);
    CHECK_EQUAL(token, player_status(&player).track);
    player_toggle_pause(&player);
    CHECK_EQUAL(token, player_status(&player).track);
    fake_hal_audio_set_position(42000);
    int writes = fake_hal_write_attempts();
    player_release_output(&player);
    CHECK_EQUAL(writes, fake_hal_write_attempts());
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(42000, player_status(&player).position_ms);
    CHECK_EQUAL(token, player_status(&player).track);
    player_toggle_pause(&player);
    CHECK_EQUAL(42000, fake_hal_audio_play_start());
    CHECK_EQUAL(token, player_status(&player).track);
    fake_hal_audio_set_jack(HAL_AUDIO_JACK_NONE);
    player_update(&player, 100);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    fake_hal_audio_set_jack(HAL_AUDIO_JACK_SINGLE_ENDED);
    player_update(&player, 200);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
}

static void refused_files_and_volume_clamping_are_reported(void)
{
    setup();
    fake_hal_audio_set_refusal((HalAudioRefusal){.problem = HAL_AUDIO_PROBLEM_FORMAT});
    fake_hal_audio_refuse_plays(1);
    CHECK(!player_play_path(&player, "/Album/1.mp3", 0, 7));
    CHECK_EQUAL(1, player.refusal_count);
    CHECK_EQUAL(HAL_AUDIO_PROBLEM_FORMAT, player.refusal.problem);
    player_change_volume(&player, 100);
    CHECK_EQUAL(HAL_AUDIO_VOLUME_MAX, fake_hal_audio_volume());
    player_change_volume(&player, -100);
    CHECK_EQUAL(0, fake_hal_audio_volume());
}

static void jack_switching_and_starting_unplugged_do_not_pause(void)
{
    start();
    fake_hal_audio_set_jack(HAL_AUDIO_JACK_BALANCED);
    player_update(&player, 100);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
    setup();
    fake_hal_audio_set_jack(HAL_AUDIO_JACK_NONE);
    player_init(&player);
    CHECK(player_play_path(&player, "/Album/1.mp3", 0, 7));
    player_update(&player, 100);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
}

static void refusal_messages_explain_the_problem(void)
{
    char text[48];
    player_refusal_text((HalAudioRefusal){.problem = HAL_AUDIO_PROBLEM_RATE, .sample_rate = 192000},
                        text, sizeof text);
    CHECK(strcmp(text, "192 kHz isn't supported yet") == 0);
    player_refusal_text((HalAudioRefusal){.problem = HAL_AUDIO_PROBLEM_FORMAT}, text, sizeof text);
    CHECK(strcmp(text, "This file type isn't supported yet") == 0);
    player_refusal_text((HalAudioRefusal){.problem = HAL_AUDIO_PROBLEM_UNREADABLE}, text,
                        sizeof text);
    CHECK(strcmp(text, "Couldn't read the track") == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(direct_playback_uses_folder_and_gapless_handover),
        TEST_CASE(failed_selection_preserves_the_active_queue),
        TEST_CASE(missing_files_do_not_block_gapless_or_manual_navigation),
        TEST_CASE(missing_remaining_files_terminate_lookahead_and_navigation),
        TEST_CASE(shuffled_navigation_skips_an_unreadable_fat_entry),
        TEST_CASE(missing_playlist_entry_is_skipped_but_not_selected_explicitly),
        TEST_CASE(unicode_paths_and_shuffle_keep_the_selected_file),
        TEST_CASE(previous_restart_and_paused_skip_keep_their_positions),
        TEST_CASE(repeat_changes_preserve_a_taken_next_track),
        TEST_CASE(shuffle_changes_preserve_a_taken_next_track),
        TEST_CASE(failed_shuffle_changes_keep_the_prepared_successor),
        TEST_CASE(shuffle_preparation_preserves_a_successor_that_becomes_current),
        TEST_CASE(eof_resets_replay_and_saved_positions),
        TEST_CASE(shuffled_gapless_handover_keeps_the_source_ordinal),
        TEST_CASE(jumping_past_a_paused_spoken_file_keeps_the_next_file_paused),
        TEST_CASE(cue_entry_seek_and_resume_keep_the_absolute_location),
        TEST_CASE(pause_seek_queue_jump_and_repeat_obey_folder_order),
        TEST_CASE(queue_jumps_skip_refused_files_and_obey_repeat),
        TEST_CASE(format_belongs_only_to_the_current_audio_token),
        TEST_CASE(browsing_another_folder_does_not_change_playback_neighbors),
        TEST_CASE(failed_tracks_are_skipped_and_exhaustion_stops),
        TEST_CASE(cue_ranges_survive_pause_seek_repeat_and_handover),
        TEST_CASE(changed_playlist_never_restores_the_wrong_file),
        TEST_CASE(save_failure_keeps_the_previous_bank_and_retries),
        TEST_CASE(release_and_jack_unplug_pause_without_writing),
        TEST_CASE(paused_seek_survives_another_restore),
        TEST_CASE(periodic_and_paused_saves_wait_for_flush),
        TEST_CASE(refused_files_and_volume_clamping_are_reported),
        TEST_CASE(jack_switching_and_starting_unplugged_do_not_pause),
        TEST_CASE(refusal_messages_explain_the_problem),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
