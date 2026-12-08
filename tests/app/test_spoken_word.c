#include <stdio.h>
#include <string.h>

#include "check.h"
#include "default_theme.h"
#include "engine/player.h"
#include "engine/spoken_store.h"
#include "fake_hal.h"
#include "screens/now_playing_screen.h"
#include "settings/settings.h"
#include "theme_store.h"
#include "ui/marquee.h"

enum {
    SEED = 11,
    MIDWAY_MS = 123000,
    SPOKEN_CHAPTER_MS = 1200000,
    NEAR_END_MS = SPOKEN_CHAPTER_MS - 5000,
    STRIP_WIDTH = 320,
    STRIP_ROWS = 34,
    FACE_POSITION_MS = 61230
};

static const char SPOKEN_CHAPTER_ONE_PATH[] = "Audiobooks/Book/01.wav";
static const char SPOKEN_CHAPTER_TWO_PATH[] = "Audiobooks/Book/02.wav";
static const char SPOKEN_CHAPTERED_BOOK_PATH[] = "Audiobooks/Chaptered Book/book.m4b";
static const char SPOKEN_EPISODE_A_PATH[] = "Podcasts/Show/episode.wav";
static const char SPOKEN_SONG_PATH[] = "Music/song.wav";
static const uint8_t WAV[9600044] = {'R', 'I', 'F',  'F',  0x24, 0x7c, 0x92, 0,    'W',  'A',  'V',
                                     'E', 'f', 'm',  't',  ' ',  16,   0,    0,    0,    1,    0,
                                     1,   0,   0x40, 0x1f, 0,    0,    0x40, 0x1f, 0,    0,    1,
                                     0,   8,   0,    'd',  'a',  't',  'a',  0,    0x7c, 0x92, 0};
static uint8_t book_file[60000];
static Player player;
static SpokenStore store;

static bool path_is(const char *actual, const char *expected)
{
    return actual != NULL && actual[0] == '/' && strcmp(expected, actual + 1) == 0;
}

static void start(void)
{
    fake_hal_reset();
    fake_hal_add_file("/Audiobooks/Book/01.wav", WAV, sizeof WAV);
    fake_hal_add_file("/Audiobooks/Book/02.wav", WAV, sizeof WAV);
    fake_hal_add_file("/Podcasts/Show/episode.wav", WAV, sizeof WAV);
    fake_hal_add_file("/Music/song.wav", WAV, sizeof WAV);
    fake_hal_add_directory_entry("/Audiobooks/Book", "01.wav", false, false);
    fake_hal_add_directory_entry("/Audiobooks/Book", "02.wav", false, false);
    fake_hal_add_directory_entry("/Audiobooks/Chaptered Book", "book.m4b", false, false);
    fake_hal_add_directory_entry("/Podcasts/Show", "episode.wav", false, false);
    fake_hal_add_directory_entry("/Music", "song.wav", false, false);
    player = (Player){0};
    player_init(&player);
    spoken_store_load(&store);
    player_set_resume(&player, spoken_store_resume(&store));
}

static void play(const char *path, bool in_order)
{
    char absolute[PLAYER_PATH_CAPACITY];
    snprintf(absolute, sizeof absolute, "/%s", path);
    (void)in_order;
    CHECK(player_play_path(&player, absolute, 0, SEED));
}

static void follow(uint32_t now_ms)
{
    spoken_store_follow(&store, player_status(&player), now_ms);
}

static void books_play_in_order_even_with_shuffle_on(void)
{
    start();
    player_set_shuffle(&player, SHUFFLE_SONGS, SEED);
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    CHECK(player_status(&player).spoken);
    CHECK(path_is(fake_hal_audio_queued_path(), SPOKEN_CHAPTER_TWO_PATH));
    player_set_shuffle(&player, SHUFFLE_SONGS, SEED + 1);
    CHECK(path_is(fake_hal_audio_queued_path(), SPOKEN_CHAPTER_TWO_PATH));
}

static void holding_volume_jumps_within_a_chapter(void)
{
    start();
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    fake_hal_audio_set_position(100000);
    player_skip(&player, 1);
    CHECK_EQUAL(100000 + SPOKEN_JUMP_FORWARD_MS, fake_hal_audio_last_seek());
    fake_hal_audio_set_position(100000);
    player_skip(&player, -1);
    CHECK_EQUAL(100000 - SPOKEN_JUMP_BACK_MS, fake_hal_audio_last_seek());
    fake_hal_audio_set_position(5000);
    player_skip(&player, -1);
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
}

static void jumping_past_the_end_starts_the_next_chapter(void)
{
    start();
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    fake_hal_audio_set_position(SPOKEN_CHAPTER_MS - 10000);
    player_skip(&player, 1);
    CHECK(path_is(fake_hal_audio_playing_path(), SPOKEN_CHAPTER_TWO_PATH));
}

static const char BOOK_FILE_PATH[] = "/Audiobooks/Chaptered Book/book.m4b";

static void provide_book_file(void)
{
    FILE *file = fopen(ECHO_FIXTURE_DIR "/tags/chapters.m4b", "rb");
    CHECK(file != NULL);
    size_t size = fread(book_file, 1, sizeof book_file, file);
    CHECK(!ferror(file) && feof(file));
    fclose(file);
    fake_hal_add_file(BOOK_FILE_PATH, book_file, (uint32_t)size);
}

static void a_book_with_chapters_reports_the_current_one(void)
{
    start();
    provide_book_file();
    play(SPOKEN_CHAPTERED_BOOK_PATH, true);
    PlayerStatus status = player_status(&player);
    CHECK_EQUAL(3, status.chapters);
    CHECK_EQUAL(0, status.chapter);
}

static void holding_volume_still_jumps_in_time_in_a_book_with_chapters(void)
{
    start();
    provide_book_file();
    play(SPOKEN_CHAPTERED_BOOK_PATH, true);
    fake_hal_audio_set_position(500);
    player_skip(&player, -1);
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
    fake_hal_audio_set_position(5000);
    player_skip(&player, -1);
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
}

static void a_book_whose_chapters_cannot_be_read_keeps_the_time_jumps(void)
{
    start();
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    CHECK_EQUAL(0, player_status(&player).chapters);
    fake_hal_audio_set_position(100000);
    player_skip(&player, 1);
    CHECK_EQUAL(100000 + SPOKEN_JUMP_FORWARD_MS, fake_hal_audio_last_seek());
}

static void music_still_skips_tracks(void)
{
    start();
    play(SPOKEN_SONG_PATH, false);
    CHECK(!player_status(&player).spoken);
    fake_hal_audio_set_position(100000);
    player_skip(&player, -1);
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
}

static void a_chapter_resumes_where_it_stopped(void)
{
    start();
    play(SPOKEN_CHAPTER_TWO_PATH, true);
    follow(0);
    fake_hal_audio_set_position(MIDWAY_MS);
    follow(1000);
    play(SPOKEN_SONG_PATH, false);
    follow(2000);
    play(SPOKEN_CHAPTER_TWO_PATH, true);
    CHECK_EQUAL(MIDWAY_MS, fake_hal_audio_play_start());
}

static void the_bookmark_is_saved_to_the_card(void)
{
    start();
    play(SPOKEN_CHAPTER_TWO_PATH, true);
    follow(0);
    fake_hal_audio_set_position(MIDWAY_MS);
    player_toggle_pause(&player);
    follow(1000);
    uint32_t size = 0;
    const uint8_t *bytes = fake_hal_file_bytes(SPOKEN_STORE_PATH, &size);
    Bookmarks saved;
    Bookmark found;
    CHECK(bytes != NULL && bookmarks_decode(bytes, size, &saved));
    CHECK(bookmarks_find(&saved, spoken_bookmark_key(SPOKEN_CHAPTER_TWO_PATH), &found));
    CHECK_EQUAL(MIDWAY_MS, found.position_ms);
    CHECK_EQUAL(1, found.chapter);
}

static void a_finished_episode_is_marked_played(void)
{
    start();
    play(SPOKEN_EPISODE_A_PATH, true);
    follow(0);
    fake_hal_audio_set_position(NEAR_END_MS);
    follow(1000);
    fake_hal_audio_finish_track();
    player_update(&player, 2000);
    follow(2000);
    Bookmark found;
    FileTrack episode;
    CHECK(file_track_read("/Podcasts/Show/episode.wav", &episode));
    CHECK(spoken_store_track(&store, &episode, &found));
    CHECK(bookmark_finished(found));
}

static void a_failed_bookmark_save_retries_while_paused(void)
{
    start();
    play(SPOKEN_CHAPTER_TWO_PATH, true);
    follow(0);
    fake_hal_audio_set_position(MIDWAY_MS);
    player_toggle_pause(&player);
    fake_hal_fail_writes(1);
    follow(UINT32_MAX - 500);
    CHECK(store.dirty);
    CHECK(store.save_failed);
    int attempts = fake_hal_write_attempts();
    follow(498);
    CHECK_EQUAL(attempts, fake_hal_write_attempts());
    follow(499);
    CHECK_EQUAL(attempts + 1, fake_hal_write_attempts());
    CHECK(!store.dirty);
    CHECK(!store.save_failed);
    spoken_store_load(&store);
    Bookmark found;
    FileTrack chapter;
    CHECK(file_track_read("/Audiobooks/Book/02.wav", &chapter));
    CHECK(spoken_store_track(&store, &chapter, &found));
    CHECK_EQUAL(MIDWAY_MS, found.position_ms);
}

static void a_played_episode_starts_from_the_top(void)
{
    start();
    play(SPOKEN_EPISODE_A_PATH, true);
    follow(0);
    fake_hal_audio_set_position(NEAR_END_MS);
    follow(1000);
    play(SPOKEN_SONG_PATH, false);
    follow(2000);
    play(SPOKEN_EPISODE_A_PATH, true);
    CHECK_EQUAL(0, fake_hal_audio_play_start());
}

static Color face_strip[STRIP_WIDTH * STRIP_ROWS];
static NowPlayingScreen face_screen;
static uint8_t face_options[SETTINGS_OPTION_COUNT];

static void show_a_face_at(uint32_t position_ms)
{
    memset(face_options, 0, sizeof face_options);
    theme_store_start(THEME_CASSETTE);
    NowPlayingConfig config = {.player = &player, .theme = &DEFAULT_THEME, .options = face_options};
    Screen *screen = now_playing_screen_init(&face_screen, config);
    fake_hal_audio_set_position(position_ms);
    screen->enter(screen->context, 0);
}

static uint32_t frame_wait_after_drawing_the_face(void)
{
    Canvas canvas = canvas_make(face_strip, (Rect){0, 0, STRIP_WIDTH, STRIP_ROWS});
    marquee_frame_start();
    face_screen.screen.draw(face_screen.screen.context, &canvas);
    return marquee_frame_wait_ms();
}

static uint32_t ticks_to_the_next_hundred(void)
{
    return 100 - player_status(&player).position_ms % 100;
}

static void a_playing_face_asks_for_the_next_tick_of_the_position(void)
{
    start();
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    show_a_face_at(FACE_POSITION_MS);
    CHECK(ticks_to_the_next_hundred() <= 100);
    CHECK_EQUAL(ticks_to_the_next_hundred(), frame_wait_after_drawing_the_face());
    fake_hal_audio_set_position(FACE_POSITION_MS + 40);
    face_screen.screen.update(face_screen.screen.context, 40);
    CHECK_EQUAL(ticks_to_the_next_hundred(), frame_wait_after_drawing_the_face());
}

static void a_paused_face_asks_for_no_frame(void)
{
    start();
    play(SPOKEN_CHAPTER_ONE_PATH, true);
    show_a_face_at(FACE_POSITION_MS);
    CHECK(frame_wait_after_drawing_the_face() > 0);
    player_toggle_pause(&player);
    face_screen.screen.update(face_screen.screen.context, 1);
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(0u, frame_wait_after_drawing_the_face());
}

static void cue_bookmarks_keep_absolute_disk_time_and_relative_resume(void)
{
    static const uint8_t cue[] = "FILE \"album.wav\" WAVE\n"
                                 "  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n"
                                 "  TRACK 02 AUDIO\n    INDEX 01 10:00:00\n";
    start();
    fake_hal_add_file("/Audiobooks/Cue Book/album.wav", WAV, sizeof WAV);
    fake_hal_add_file("/Audiobooks/Cue Book/album.cue", cue, sizeof cue - 1);
    fake_hal_add_directory_entry("/Audiobooks/Cue Book", "album.wav", false, false);
    fake_hal_add_directory_entry("/Audiobooks/Cue Book", "album.cue", false, false);
    CHECK(player_play_entry(&player, "/Audiobooks/Cue Book/album.cue", 1, SEED));
    follow(0);
    fake_hal_audio_set_position(MIDWAY_MS);
    player_toggle_pause(&player);
    follow(1000);
    uint32_t size = 0;
    const uint8_t *bytes = fake_hal_file_bytes(SPOKEN_STORE_PATH, &size);
    Bookmarks saved;
    Bookmark bookmark;
    CHECK(bytes != NULL && bookmarks_decode(bytes, size, &saved));
    CHECK(bookmarks_find(&saved, spoken_bookmark_key("/Audiobooks/Cue Book/album.wav"), &bookmark));
    CHECK_EQUAL(723000, bookmark.position_ms);
    CHECK(spoken_store_track(&store, player_status(&player).file, &bookmark));
    CHECK_EQUAL(MIDWAY_MS, bookmark.position_ms);
}

static void selected_spoken_entries_resume_within_their_ranges(void)
{
    static const uint8_t cue[] = "FILE \"album.wav\" WAVE\n"
                                 " TRACK 01 AUDIO\n INDEX 01 00:00:00\n"
                                 " TRACK 02 AUDIO\n INDEX 01 10:00:00\n";
    static const uint8_t list[] = "album.wav\n02.wav\n";
    const char *path = "/Audiobooks/Book/album.wav";
    start();
    fake_hal_add_file(path, WAV, sizeof WAV);
    fake_hal_add_file("/Audiobooks/Book/album.cue", cue, sizeof cue - 1);
    fake_hal_add_file("/Audiobooks/Book/list.m3u", list, sizeof list - 1);
    Bookmark bookmark = {.key = spoken_bookmark_key(path),
                         .track_key = spoken_track_key(path),
                         .position_ms = 723000};
    bookmarks_put(&store.bookmarks, bookmark);
    player_set_shuffle(&player, SHUFFLE_SONGS, SEED);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/album.cue", 1, SEED));
    CHECK_EQUAL(123000, fake_hal_audio_play_start());
    CHECK_EQUAL(SHUFFLE_OFF, player.queue.shuffle);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/album.cue", 0, SEED));
    CHECK_EQUAL(0, fake_hal_audio_play_start());
    bookmark.position_ms = 600000;
    bookmarks_put(&store.bookmarks, bookmark);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/album.cue", 0, SEED));
    CHECK_EQUAL(0, fake_hal_audio_play_start());
    bookmark.position_ms = 123000;
    bookmarks_put(&store.bookmarks, bookmark);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/list.m3u", 0, SEED));
    CHECK_EQUAL(123000, fake_hal_audio_play_start());
    CHECK_EQUAL(SHUFFLE_OFF, player.queue.shuffle);
    bookmark.position_ms = 1200000;
    bookmarks_put(&store.bookmarks, bookmark);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/list.m3u", 0, SEED));
    CHECK_EQUAL(0, fake_hal_audio_play_start());
    bookmark.position_ms = 123000;
    bookmark.flags = BOOKMARK_FINISHED;
    bookmarks_put(&store.bookmarks, bookmark);
    CHECK(player_play_entry(&player, "/Audiobooks/Book/list.m3u", 0, SEED));
    CHECK_EQUAL(0, fake_hal_audio_play_start());
}

static void cue_ranges_do_not_expose_embedded_book_chapters(void)
{
    static const uint8_t cue[] = "FILE \"book.m4b\" WAVE\n"
                                 " TRACK 01 AUDIO\n TITLE \"Part One\"\n INDEX 01 00:00:00\n";
    start();
    provide_book_file();
    play(SPOKEN_CHAPTERED_BOOK_PATH, true);
    CHECK_EQUAL(3, player_status(&player).chapters);
    fake_hal_add_file("/Audiobooks/Chaptered Book/book.cue", cue, sizeof cue - 1);
    CHECK(player_play_entry(&player, "/Audiobooks/Chaptered Book/book.cue", 0, SEED));
    CHECK_EQUAL(0, player_status(&player).chapters);
    CHECK_EQUAL(0, player_status(&player).file->chapters);
    CHECK_EQUAL(1, player_status(&player).file->number);
    CHECK(strcmp("Part One", player_status(&player).file->title) == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(selected_spoken_entries_resume_within_their_ranges),
        TEST_CASE(cue_ranges_do_not_expose_embedded_book_chapters),
        TEST_CASE(cue_bookmarks_keep_absolute_disk_time_and_relative_resume),
        TEST_CASE(books_play_in_order_even_with_shuffle_on),
        TEST_CASE(holding_volume_jumps_within_a_chapter),
        TEST_CASE(jumping_past_the_end_starts_the_next_chapter),
        TEST_CASE(music_still_skips_tracks),
        TEST_CASE(a_chapter_resumes_where_it_stopped),
        TEST_CASE(the_bookmark_is_saved_to_the_card),
        TEST_CASE(a_failed_bookmark_save_retries_while_paused),
        TEST_CASE(a_finished_episode_is_marked_played),
        TEST_CASE(a_played_episode_starts_from_the_top),
        TEST_CASE(a_book_with_chapters_reports_the_current_one),
        TEST_CASE(holding_volume_still_jumps_in_time_in_a_book_with_chapters),
        TEST_CASE(a_book_whose_chapters_cannot_be_read_keeps_the_time_jumps),
        TEST_CASE(a_playing_face_asks_for_the_next_tick_of_the_position),
        TEST_CASE(a_paused_face_asks_for_no_frame),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
