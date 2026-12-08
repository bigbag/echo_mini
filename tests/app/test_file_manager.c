#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/utf8.h"
#include "default_theme.h"
#include "engine/recent_store.h"
#include "fake_hal.h"
#include "screens/file_manager_screen.h"
#include "screens/recent_screen.h"

static Player player;
static FileManagerScreen files;
static RecentScreen recent;
static RecentStore store;
static Toast toast;
static Screen now_playing;
static uint32_t now_ms;
static const char FIRST[] = "/AC DC/Back In Black/1-01 - Hells Bells.wav";
static const uint8_t AUDIO[480044] = {
    'R', 'I', 'F', 'F', 0x24, 0x53, 0x07, 0x00, 'W', 'A',  'V',  'E',  'f',  'm',  't',
    ' ', 16,  0,   0,   0,    1,    0,    1,    0,   0x40, 0x1f, 0,    0,    0x40, 0x1f,
    0,   0,   1,   0,   8,    0,    'd',  'a',  't', 'a',  0x00, 0x53, 0x07, 0x00};

static void start(void)
{
    fake_hal_reset();
    now_ms = 0;
    player_init(&player);
    fake_hal_add_file(FIRST, AUDIO, sizeof AUDIO);
    fake_hal_add_directory_entry("/AC DC/Back In Black", "1-01 - Hells Bells.wav", false, false);
    toast = (Toast){0};
    file_manager_screen_init(&files, (FileManagerConfig){.player = &player,
                                                         .now_playing = &now_playing,
                                                         .theme = &DEFAULT_THEME,
                                                         .toast = &toast});
}

static ScreenAction key(Screen *screen, Key key_code)
{
    KeyEvent event = {.key = key_code, .gesture = KEY_GESTURE_PRESS};
    ScreenAction action = screen->handle_key(screen->context, event, ++now_ms);
    screen->update(screen->context, now_ms);
    return action;
}

static void enter(void)
{
    files.screen.enter(&files, now_ms);
    files.screen.update(&files, now_ms);
}

static void browsing_lists_both_volumes_and_hides_system_files(void)
{
    start();
    fake_hal_add_directory_entry("/", ".echo", true, false);
    fake_hal_add_directory_entry("/", "hidden", true, true);
    fake_hal_add_directory_entry("/", "Music", true, false);
    fake_hal_add_directory_entry("/", "notes.txt", false, false);
    fake_hal_add_directory_entry("/", ":internal", true, false);
    enter();
    CHECK_EQUAL(3, files.count);
    CHECK(strcmp(files.model.label(&files, 0), "Internal storage") == 0);
    CHECK(strcmp(files.model.label(&files, 1), "Music") == 0);
    CHECK(strcmp(files.model.label(&files, 2), "notes.txt") == 0);
    CHECK(files.model.opens(&files, 0));
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/:internal") == 0);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/") == 0);
    CHECK_EQUAL(0, files.list.selected);
}

static void pages_restore_the_parent_selection_after_leaving_a_folder(void)
{
    start();
    char names[30][12];
    for (int index = 29; index >= 0; index--) {
        snprintf(names[index], sizeof names[index], "Folder %d", index);
        fake_hal_add_directory_entry("/", names[index], true, false);
    }
    enter();
    for (int index = 0; index < 20; index++) {
        key(&files.screen, KEY_VOLUME_UP);
        int top = list_view_top(&files.list);
        for (int row = top; row < top + files.list.visible_rows && row < files.count; row++) {
            CHECK(strcmp(files.model.label(&files, row), names[row]) == 0);
        }
    }
    CHECK_EQUAL(20, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 20), names[20]) == 0);
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/Folder 20") == 0);
    key(&files.screen, KEY_BACK);
    CHECK_EQUAL(20, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 20), names[20]) == 0);
    for (int index = 19; index >= 0; index--) {
        key(&files.screen, KEY_VOLUME_DOWN);
        CHECK(strcmp(files.model.label(&files, index), names[index]) == 0);
    }
    key(&files.screen, KEY_VOLUME_DOWN);
    CHECK(strcmp(files.model.label(&files, 29), names[29]) == 0);
    int opens_before_wrap = fake_hal_dir_open_count();
    key(&files.screen, KEY_VOLUME_UP);
    CHECK(strcmp(files.model.label(&files, 0), names[0]) == 0);
    CHECK_EQUAL(opens_before_wrap + 1, fake_hal_dir_open_count());
    CHECK(fake_hal_audio_service_count() >= 30);
}

static void browsing_other_folders_does_not_change_the_playing_queue(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 0, 42));
    PlayQueue queue = player.queue;
    fake_hal_add_directory_entry("/", "Elsewhere", true, false);
    fake_hal_add_directory_entry("/Elsewhere", "Deeper", true, false);
    enter();
    key(&files.screen, KEY_PLAY);
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/Elsewhere/Deeper") == 0);
    CHECK(memcmp(&queue, &player.queue, sizeof queue) == 0);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
}

static void selecting_an_unindexed_file_starts_its_folder_queue(void)
{
    start();
    fake_hal_add_directory_entry("/", "AC DC", true, false);
    fake_hal_add_directory_entry("/AC DC", "Back In Black", true, false);
    enter();
    key(&files.screen, KEY_PLAY);
    key(&files.screen, KEY_PLAY);
    ScreenAction action = key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK(action.target == &now_playing);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK(strcmp(player.queue.source, "/AC DC/Back In Black") == 0);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
}

static void unsupported_and_missing_files_keep_playback_unchanged(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 0, 42));
    fake_hal_add_directory_entry("/", "readme.txt", false, false);
    fake_hal_add_directory_entry("/", "new.mp3", false, false);
    enter();
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    key(&files.screen, KEY_VOLUME_UP);
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
}

static void a_failed_explicit_play_does_not_skip_to_another_track(void)
{
    start();
    fake_hal_audio_refuse_plays(1);
    CHECK(!player_play_path(&player, FIRST, 42000, 42));
    CHECK_EQUAL(PLAYER_IDLE, player_status(&player).state);
    CHECK_EQUAL(0, fake_hal_audio_seek_count());
}

static void a_long_unicode_label_opens_the_complete_directory_name(void)
{
    start();
    char name[201];
    for (int index = 0; index < 100; index++) {
        name[index * 2] = (char)0xD0;
        name[index * 2 + 1] = (char)0xAF;
    }
    name[200] = '\0';
    fake_hal_add_directory_entry("/", name, true, false);
    enter();
    const char *label = files.model.label(&files, 0);
    CHECK(strcmp(label, name) == 0);
    CHECK_EQUAL(strlen(label), utf8_complete_length(label, strlen(label)));
    key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(201, strlen(files.path));
    CHECK(strcmp(files.path + 1, name) == 0);
    fake_hal_add_directory_entry(files.path, name, true, false);
    enter();
    key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(1, files.depth);
    CHECK_EQUAL(201, strlen(files.path));
}

static void empty_or_missing_storage_is_safe_to_select_and_leave(void)
{
    start();
    fake_hal_set_empty_card(true);
    enter();
    CHECK_EQUAL(0, files.count);
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK_EQUAL(SCREEN_ACTION_POP, key(&files.screen, KEY_BACK).type);
    fake_hal_set_card_missing(true);
    enter();
    CHECK_EQUAL(0, files.count);
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
}

static void recent_selection_resumes_and_missing_entries_are_retained(void)
{
    start();
    recent_store_load(&store);
    recent_store_put(&store,
                     &(PlaybackLocation){.path = "/AC DC/Back In Black/1-01 - Hells Bells.wav",
                                         .position_ms = 42000});
    recent_store_put(&store,
                     &(PlaybackLocation){.path = "/missing/track.mp3", .position_ms = 8000});
    recent_screen_init(&recent, (RecentConfig){.store = &store,
                                               .player = &player,
                                               .now_playing = &now_playing,
                                               .theme = &DEFAULT_THEME,
                                               .toast = &toast});
    recent.screen.enter(&recent, 0);
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&recent.screen, KEY_PLAY).type);
    CHECK_EQUAL(2, store.count);
    key(&recent.screen, KEY_VOLUME_UP);
    ScreenAction action = key(&recent.screen, KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK(action.target == &now_playing);
    CHECK_EQUAL(42000, fake_hal_audio_play_start());
}

static void recent_selection_follows_its_folder_when_playback_reorders_the_list(void)
{
    recent_selection_resumes_and_missing_entries_are_retained();
    CHECK_EQUAL(1, recent.list.selected);
    recent_store_put(&store,
                     &(PlaybackLocation){.path = "/AC DC/Back In Black/1-01 - Hells Bells.wav",
                                         .position_ms = 43000});
    recent.screen.update(&recent, 1000);
    CHECK_EQUAL(0, recent.list.selected);
    recent_store_put(&store, &(PlaybackLocation){.path = "/third/new.mp3"});
    recent.screen.update(&recent, 2000);
    CHECK_EQUAL(1, recent.list.selected);
    CHECK_EQUAL(3, store.count);
}

static void a_position_beyond_a_shortened_file_restarts_from_the_beginning(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, UINT32_MAX, 42));
    CHECK_EQUAL(0, fake_hal_audio_play_start());
}

static void cue_files_open_titles_and_return_to_the_physical_directory(void)
{
    start();
    static const uint8_t cue[] = "FILE \"album.wav\" WAVE\n"
                                 "  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n"
                                 "  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:01:01\n"
                                 "  TRACK 03 AUDIO\n    TITLE \"Last\"\n    INDEX 01 00:02:00\n";
    fake_hal_add_file("/CUE/album.cue", cue, sizeof cue - 1);
    fake_hal_add_file("/CUE/album.wav", AUDIO, sizeof AUDIO);
    fake_hal_add_directory_entry("/", "CUE", true, false);
    fake_hal_add_directory_entry("/CUE", "album.wav", false, false);
    fake_hal_add_directory_entry("/CUE", "album.cue", false, false);
    enter();
    key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(2, files.count);
    CHECK(strcmp(files.model.label(&files, 0), "album.cue") == 0);
    CHECK(files.model.opens(&files, 0));
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK_EQUAL(3, files.count);
    CHECK(strcmp(files.model.label(&files, 0), "First") == 0);
    CHECK(strcmp(files.model.label(&files, 1), "Second") == 0);
    CHECK(strcmp(files.model.label(&files, 2), "Last") == 0);
    CHECK(!files.model.opens(&files, 1));
    key(&files.screen, KEY_VOLUME_UP);
    ScreenAction action = key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK(action.target == &now_playing);
    CHECK_EQUAL(76, fake_hal_audio_playing_range().start_cd_frame);
    CHECK_EQUAL(0, player_status(&player).position_ms);
    CHECK(strcmp(player.queue.source, "/CUE/album.cue") == 0);
    player_seek(&player, 500);
    player_toggle_pause(&player);
    int plays = fake_hal_audio_play_count();
    action = key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK_EQUAL(plays, fake_hal_audio_play_count());
    CHECK_EQUAL(PLAYER_PAUSED, player_status(&player).state);
    CHECK_EQUAL(500, player_status(&player).position_ms);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/CUE") == 0);
    CHECK_EQUAL(2, files.count);
    CHECK_EQUAL(0, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 0), "album.cue") == 0);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/") == 0);
}

static void cue_titles_keep_complete_utf8_when_selected(void)
{
    start();
    char expected[127];
    memset(expected, 'A', sizeof expected - 1);
    expected[sizeof expected - 1] = '\0';
    char cue[256];
    int size = snprintf(cue, sizeof cue,
                        "FILE \"album.wav\" WAVE\n  TRACK 01 AUDIO\n"
                        "    TITLE \"%s\xc3\xa9tail\"\n    INDEX 01 00:00:00\n",
                        expected);
    fake_hal_add_file("/CUE/album.cue", (const uint8_t *)cue, (uint32_t)size);
    fake_hal_add_file("/CUE/album.wav", AUDIO, sizeof AUDIO);
    fake_hal_add_directory_entry("/", "CUE", true, false);
    fake_hal_add_directory_entry("/CUE", "album.cue", false, false);
    enter();
    key(&files.screen, KEY_PLAY);
    key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(1, files.count);
    CHECK(strcmp(expected, files.model.label(&files, 0)) == 0);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, key(&files.screen, KEY_PLAY).type);
    CHECK(player_status(&player).file != NULL);
    CHECK(strcmp(expected, player_status(&player).file->title) == 0);
}

static void browsing_a_playlist_keeps_the_playing_queue_until_selection(void)
{
    start();
    fake_hal_add_file("/AC DC/Back In Black/second.wav", AUDIO, sizeof AUDIO);
    fake_hal_add_directory_entry("/AC DC/Back In Black", "second.wav", false, false);
    CHECK(player_play_path(&player, FIRST, 0, 42));
    static const uint8_t playlist[] = "AC DC/Back In Black/1-01 - Hells Bells.wav\n";
    fake_hal_add_file("/list.m3u", playlist, sizeof playlist - 1);
    fake_hal_add_directory_entry("/", "list.m3u", false, false);
    PlayQueue queue = player.queue;
    enter();
    CHECK(files.model.opens(&files, 0));
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK_EQUAL(1, files.count);
    CHECK(memcmp(&queue, &player.queue, sizeof queue) == 0);
    player_skip(&player, 1);
    CHECK(strcmp(fake_hal_audio_playing_path(), "/AC DC/Back In Black/second.wav") == 0);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, key(&files.screen, KEY_PLAY).type);
    CHECK(strcmp(player.queue.source, "/list.m3u") == 0);
}

static void a_playlist_with_a_missing_first_file_shows_and_plays_later_entries(void)
{
    static const uint8_t playlist[] = "missing.wav\nAC DC/Back In Black/1-01 - Hells Bells.wav\n";
    start();
    fake_hal_add_file("/list.m3u", playlist, sizeof playlist - 1);
    fake_hal_add_directory_entry("/", "list.m3u", false, false);
    enter();
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK_EQUAL(2, files.count);
    CHECK(strcmp(files.model.label(&files, 0), "missing") == 0);
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK_EQUAL(0, fake_hal_audio_play_count());
    key(&files.screen, KEY_VOLUME_UP);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, key(&files.screen, KEY_PLAY).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
}

static void a_missing_cue_does_not_replace_current_playback(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, 1000, 42));
    fake_hal_add_directory_entry("/", "new.CUE", false, false);
    enter();
    CHECK(files.model.opens(&files, 0));
    CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(1000, player_status(&player).position_ms);
    CHECK(strcmp(files.path, "/") == 0);
}

static void names_sort_letters_and_numbers_with_stable_ties(void)
{
    start();
    static const char *const input[] = {"chapter 10.mp3", "Zoo",      "chapter 2.mp3", "alpha.mp3",
                                        "chapter 01.mp3", "Album 10", "chapter 1.mp3", "Album 2"};
    static const char *const expected[] = {"Album 2",       "Album 10",       "Zoo",
                                           "alpha.mp3",     "chapter 01.mp3", "chapter 1.mp3",
                                           "chapter 2.mp3", "chapter 10.mp3"};
    for (int i = 0; i < 8; i++) {
        fake_hal_add_directory_entry("/", input[i], strchr(input[i], '.') == NULL, false);
    }
    enter();
    for (int i = 0; i < 8; i++) {
        CHECK(strcmp(files.model.label(&files, i), expected[i]) == 0);
    }
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/Album 2") == 0);
}

static void cached_names_do_not_select_a_new_directory_ordinal(void)
{
    start();
    fake_hal_add_directory_entry("/", "B", true, false);
    fake_hal_add_directory_entry("/", "C", true, false);
    enter();
    fake_hal_add_directory_entry("/", "A", true, false);
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/B") == 0);
}

static void play_after_queued_navigation_loads_the_selected_window(void)
{
    start();
    char names[30][12];
    for (int i = 29; i >= 0; i--) {
        snprintf(names[i], sizeof names[i], "Folder %d", i);
        fake_hal_add_directory_entry("/", names[i], true, false);
    }
    enter();
    KeyEvent next = {.key = KEY_VOLUME_UP, .gesture = KEY_GESTURE_PRESS};
    for (int i = 0; i < 11; i++) {
        files.screen.handle_key(&files, next, ++now_ms);
    }
    KeyEvent play = {.key = KEY_PLAY, .gesture = KEY_GESTURE_PRESS};
    files.screen.handle_key(&files, play, ++now_ms);
    CHECK(strcmp(files.path, "/Folder 11") == 0);
}

static void every_window_size_keeps_global_order_and_handles_refresh(void)
{
    for (int rows = 1; rows <= FILE_MANAGER_ROWS; rows++) {
        start();
        Theme theme = DEFAULT_THEME;
        theme.metrics.screen_height = theme.metrics.header_height + rows * theme.metrics.row_height;
        files.config.theme = &theme;
        files.list.theme = &theme;
        char names[40][16];
        for (int i = 0; i < 40; i++) {
            snprintf(names[i], sizeof names[i], "Chapter %d.mp3", i);
        }
        for (int i = 0; i < 40; i++) {
            fake_hal_add_directory_entry("/", names[(i * 17) % 40], false, false);
        }
        enter();
        for (int jump = 0; jump < 80; jump++) {
            int selected = (jump * 23) % 40;
            list_view_select(&files.list, selected, ++now_ms);
            files.screen.update(&files, now_ms);
            int top = list_view_top(&files.list);
            for (int row = top; row < top + rows && row < files.count; row++) {
                CHECK(strcmp(files.model.label(&files, row), names[row]) == 0);
            }
        }
        fake_hal_reset();
        fake_hal_add_directory_entry("/", "Remaining.mp3", false, false);
        enter();
        CHECK_EQUAL(1, files.count);
        CHECK_EQUAL(0, files.list.selected);
        CHECK(strcmp(files.model.label(&files, 0), "Remaining.mp3") == 0);
        fake_hal_reset();
        enter();
        CHECK_EQUAL(0, files.count);
        CHECK_EQUAL(SCREEN_ACTION_NONE, key(&files.screen, KEY_PLAY).type);
    }
}

static void numeric_runs_do_not_overflow_and_unicode_names_are_preserved(void)
{
    start();
    static const char *const expected[] = {
        "a0.mp3",
        "a00.mp3",
        "a2.mp3",
        "a999999999999999999999999999999.mp3",
        "a1000000000000000000000000000000.mp3",
        "The Book.mp3",
        "Глава 2.mp3",
        "Глава 10.mp3",
    };
    for (int i = 7; i >= 0; i--) {
        fake_hal_add_directory_entry("/", expected[i], false, false);
    }
    enter();
    for (int i = 0; i < 8; i++) {
        CHECK(strcmp(files.model.label(&files, i), expected[i]) == 0);
    }
}

static void reselecting_the_active_file_preserves_playing_and_paused_positions(void)
{
    for (int paused = 0; paused < 2; paused++) {
        start();
        fake_hal_add_directory_entry("/", "AC DC", true, false);
        fake_hal_add_directory_entry("/AC DC", "Back In Black", true, false);
        CHECK(player_play_path(&player, FIRST, 12000, 42));
        if (paused) {
            player_toggle_pause(&player);
        }
        enter();
        key(&files.screen, KEY_PLAY);
        key(&files.screen, KEY_PLAY);
        int plays = fake_hal_audio_play_count();
        PlayerStatus before = player_status(&player);
        ScreenAction action = key(&files.screen, KEY_PLAY);
        CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
        CHECK(action.target == &now_playing);
        CHECK_EQUAL(plays, fake_hal_audio_play_count());
        CHECK_EQUAL(before.track, player_status(&player).track);
        CHECK_EQUAL(before.state, player_status(&player).state);
        CHECK_EQUAL(12000, player_status(&player).position_ms);
    }
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(reselecting_the_active_file_preserves_playing_and_paused_positions),
        TEST_CASE(cue_files_open_titles_and_return_to_the_physical_directory),
        TEST_CASE(cue_titles_keep_complete_utf8_when_selected),
        TEST_CASE(browsing_a_playlist_keeps_the_playing_queue_until_selection),
        TEST_CASE(a_playlist_with_a_missing_first_file_shows_and_plays_later_entries),
        TEST_CASE(names_sort_letters_and_numbers_with_stable_ties),
        TEST_CASE(every_window_size_keeps_global_order_and_handles_refresh),
        TEST_CASE(numeric_runs_do_not_overflow_and_unicode_names_are_preserved),
        TEST_CASE(cached_names_do_not_select_a_new_directory_ordinal),
        TEST_CASE(play_after_queued_navigation_loads_the_selected_window),
        TEST_CASE(a_missing_cue_does_not_replace_current_playback),
        TEST_CASE(browsing_lists_both_volumes_and_hides_system_files),
        TEST_CASE(pages_restore_the_parent_selection_after_leaving_a_folder),
        TEST_CASE(browsing_other_folders_does_not_change_the_playing_queue),
        TEST_CASE(selecting_an_unindexed_file_starts_its_folder_queue),
        TEST_CASE(unsupported_and_missing_files_keep_playback_unchanged),
        TEST_CASE(a_failed_explicit_play_does_not_skip_to_another_track),
        TEST_CASE(a_long_unicode_label_opens_the_complete_directory_name),
        TEST_CASE(empty_or_missing_storage_is_safe_to_select_and_leave),
        TEST_CASE(recent_selection_resumes_and_missing_entries_are_retained),
        TEST_CASE(recent_selection_follows_its_folder_when_playback_reorders_the_list),
        TEST_CASE(a_position_beyond_a_shortened_file_restarts_from_the_beginning),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
