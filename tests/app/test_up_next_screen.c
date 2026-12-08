#include <string.h>

#include "check.h"
#include "default_theme.h"
#include "engine/player.h"
#include "fake_hal.h"
#include "mp4_book.h"
#include "screens/up_next_screen.h"

static Player player;
static UpNextScreen up_next;
static Screen *screen;
static const uint8_t audio[] = {0};
static uint8_t book_file[512];
static const Mp4BookChapter CHAPTERS[] = {{0, "Part 1"}, {200000, "Part 2"}, {400000, "Part 3"}};

static void play_album_from(int position)
{
    fake_hal_reset();
    fake_hal_add_file("/album/First.flac", audio, sizeof audio);
    fake_hal_add_file("/album/Second.flac", audio, sizeof audio);
    fake_hal_add_directory_entry("/album", "First.flac", false, false);
    fake_hal_add_directory_entry("/album", "Second.flac", false, false);
    player_init(&player);
    CHECK(player_play_path(&player, position ? "/album/Second.flac" : "/album/First.flac", 0, 7));
}

static void play_chaptered_book(void)
{
    fake_hal_reset();
    uint32_t size = mp4_book_build(book_file, sizeof book_file, CHAPTERS, 3);
    fake_hal_add_file("/Audiobooks/Book/Book.m4b", book_file, size);
    fake_hal_add_directory_entry("/Audiobooks/Book", "Book.m4b", false, false);
    player_init(&player);
    CHECK(player_play_path(&player, "/Audiobooks/Book/Book.m4b", 0, 7));
}

static void open_up_next(void)
{
    screen =
        up_next_screen_init(&up_next, (UpNextConfig){.theme = &DEFAULT_THEME, .player = &player});
    screen->enter(screen->context, 100);
}

static int row_count(void)
{
    return up_next.model.count(up_next.model.context);
}

static bool row_is(int index, const char *label, const char *detail)
{
    const char *shown_label = up_next.model.label(up_next.model.context, index);
    const char *shown_detail = up_next.model.detail(up_next.model.context, index);
    return strcmp(label, shown_label) == 0 && shown_detail != NULL &&
           strcmp(detail, shown_detail) == 0;
}

static ScreenAction press(Key key)
{
    return screen->handle_key(screen->context, (KeyEvent){.key = key, .gesture = KEY_GESTURE_PRESS},
                              200);
}

static ScreenAction choose_row(int index)
{
    for (int step = 0; step < index; step++) {
        press(KEY_VOLUME_UP);
    }
    return press(KEY_PLAY);
}

static void a_book_with_chapters_lists_them_with_their_start_times(void)
{
    play_chaptered_book();
    open_up_next();
    CHECK_EQUAL(3, row_count());
    CHECK(row_is(0, "Chapter 1 of 3", "0:00"));
    CHECK(row_is(1, "Chapter 2 of 3", "3:20"));
    CHECK(row_is(2, "Chapter 3 of 3", "6:40"));
}

static void the_chapter_list_starts_on_the_chapter_being_played(void)
{
    play_chaptered_book();
    fake_hal_audio_set_position(250000);
    open_up_next();
    CHECK_EQUAL(1, up_next.list.selected);
}

static void choosing_a_chapter_seeks_to_it_and_leaves(void)
{
    play_chaptered_book();
    open_up_next();
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(2).type);
    CHECK_EQUAL(400000, fake_hal_audio_last_seek());
}

static void the_chapter_list_follows_a_track_change_while_it_is_open(void)
{
    play_chaptered_book();
    open_up_next();
    player.chapters.count = 0;
    screen->update(screen->context, 150);
    CHECK(!up_next.chapters);
    CHECK(row_is(0, "Book", "Playing"));
}

static void a_stale_chapter_row_never_seeks(void)
{
    play_chaptered_book();
    open_up_next();
    uint32_t before = fake_hal_audio_last_seek();
    player.chapters.count = 1;
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(2).type);
    CHECK_EQUAL(before, fake_hal_audio_last_seek());
}

static void the_playing_song_comes_first_then_the_list(void)
{
    play_album_from(0);
    open_up_next();
    CHECK_EQUAL(2, row_count());
    CHECK(row_is(0, "First", "Playing"));
    CHECK(strcmp(up_next.model.label(up_next.model.context, 1), "Second") == 0);
}

static void a_paused_song_says_so(void)
{
    play_album_from(0);
    player_toggle_pause(&player);
    open_up_next();
    CHECK(row_is(0, "First", "Paused"));
}

static void the_last_song_has_nothing_after_it(void)
{
    play_album_from(1);
    open_up_next();
    CHECK_EQUAL(1, row_count());
}

static void repeat_all_shows_the_list_wrapping_round(void)
{
    play_album_from(1);
    player_set_repeat(&player, REPEAT_ALL);
    open_up_next();
    CHECK_EQUAL(2, row_count());
    CHECK(strcmp(up_next.model.label(up_next.model.context, 1), "First") == 0);
}

static void choosing_a_list_song_plays_it_and_returns(void)
{
    play_album_from(0);
    open_up_next();
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(1).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/album/Second.flac") == 0);
}

static void choosing_the_playing_song_just_returns(void)
{
    play_album_from(0);
    open_up_next();
    int plays = fake_hal_audio_play_count();
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(0).type);
    CHECK_EQUAL(plays, fake_hal_audio_play_count());
}

static void back_returns_to_now_playing(void)
{
    play_album_from(0);
    open_up_next();
    CHECK_EQUAL(SCREEN_ACTION_POP, press(KEY_BACK).type);
}

static void refreshing_rows_does_not_scan_the_folder_again(void)
{
    play_album_from(0);
    open_up_next();
    int opens = fake_hal_dir_open_count();
    screen->update(screen->context, 150);
    screen->update(screen->context, 200);
    CHECK_EQUAL(opens, fake_hal_dir_open_count());
    player_skip(&player, 1);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/album/Second.flac") == 0);
}

static void cue_rows_keep_track_titles_and_ranges_when_selected(void)
{
    static const uint8_t cue[] =
        "FILE \"album.flac\" WAVE\n"
        "  TRACK 01 AUDIO\n    TITLE \"Part One\"\n    INDEX 01 00:00:00\n"
        "  TRACK 02 AUDIO\n    TITLE \"Part Two\"\n    INDEX 01 00:03:00\n";
    fake_hal_reset();
    fake_hal_add_file("/album/album.flac", audio, sizeof audio);
    fake_hal_add_file("/album/album.cue", cue, sizeof cue - 1);
    player_init(&player);
    CHECK(player_play_entry(&player, "/album/album.cue", 0, 7));
    open_up_next();
    CHECK_EQUAL(2, row_count());
    CHECK(strcmp(up_next.model.label(up_next.model.context, 1), "Part Two") == 0);
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(1).type);
    CHECK_EQUAL(225, fake_hal_audio_playing_range().start_cd_frame);
}

static void playlist_rows_jump_to_the_selected_file(void)
{
    static const uint8_t list[] = "#EXTM3U\nSecond.flac\nFirst.flac\n";
    play_album_from(0);
    fake_hal_add_file("/album/list.m3u", list, sizeof list - 1);
    CHECK(player_play_entry(&player, "/album/list.m3u", 0, 7));
    open_up_next();
    CHECK(strcmp(up_next.model.label(up_next.model.context, 1), "First") == 0);
    CHECK_EQUAL(SCREEN_ACTION_POP, choose_row(1).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/album/First.flac") == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(a_book_with_chapters_lists_them_with_their_start_times),
        TEST_CASE(the_chapter_list_starts_on_the_chapter_being_played),
        TEST_CASE(choosing_a_chapter_seeks_to_it_and_leaves),
        TEST_CASE(the_chapter_list_follows_a_track_change_while_it_is_open),
        TEST_CASE(a_stale_chapter_row_never_seeks),
        TEST_CASE(cue_rows_keep_track_titles_and_ranges_when_selected),
        TEST_CASE(playlist_rows_jump_to_the_selected_file),
        TEST_CASE(the_playing_song_comes_first_then_the_list),
        TEST_CASE(a_paused_song_says_so),
        TEST_CASE(the_last_song_has_nothing_after_it),
        TEST_CASE(repeat_all_shows_the_list_wrapping_round),
        TEST_CASE(choosing_a_list_song_plays_it_and_returns),
        TEST_CASE(choosing_the_playing_song_just_returns),
        TEST_CASE(back_returns_to_now_playing),
        TEST_CASE(refreshing_rows_does_not_scan_the_folder_again),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
