#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/utf8.h"
#include "default_theme.h"
#include "engine/recent_store.h"
#include "fake_hal.h"
#include "fixture_library.h"
#include "screens/file_manager_screen.h"
#include "screens/recent_screen.h"

static FixtureLibrary fixture;
static Player player;
static FileManagerScreen files;
static RecentScreen recent;
static RecentStore store;
static Toast toast;
static Screen now_playing;
static uint32_t now_ms;
static const char FIRST[] = "/AC DC/Back In Black/1-01 - Hells Bells.flac";

static void start(void)
{
    fake_hal_reset();
    now_ms = 0;
    player_init(&player, fixture_library_open(&fixture));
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
    CHECK(strcmp(files.model.label(&files, 0), "Music") == 0);
    CHECK(strcmp(files.model.label(&files, 1), "notes.txt") == 0);
    CHECK(files.model.opens(&files, 2));
    key(&files.screen, KEY_VOLUME_UP);
    key(&files.screen, KEY_VOLUME_UP);
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/:internal") == 0);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/") == 0);
    CHECK_EQUAL(2, files.list.selected);
}

static void pages_restore_the_parent_selection_after_leaving_a_folder(void)
{
    start();
    char names[30][12];
    for (int index = 0; index < 30; index++) {
        snprintf(names[index], sizeof names[index], "Folder %02d", index);
        fake_hal_add_directory_entry("/", names[index], true, false);
    }
    enter();
    for (int index = 0; index < 20; index++) {
        key(&files.screen, KEY_VOLUME_UP);
    }
    CHECK_EQUAL(20, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 20), names[20]) == 0);
    key(&files.screen, KEY_PLAY);
    CHECK(strcmp(files.path, "/Folder 20") == 0);
    key(&files.screen, KEY_BACK);
    CHECK_EQUAL(20, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 20), names[20]) == 0);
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

static void selecting_an_indexed_file_starts_its_folder_queue(void)
{
    start();
    fake_hal_add_directory_entry("/", "AC DC", true, false);
    fake_hal_add_directory_entry("/AC DC", "Back In Black", true, false);
    fake_hal_add_directory_entry("/AC DC/Back In Black", "1-01 - Hells Bells.flac", false, false);
    enter();
    key(&files.screen, KEY_PLAY);
    key(&files.screen, KEY_PLAY);
    ScreenAction action = key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(SCREEN_ACTION_PUSH, action.type);
    CHECK(action.target == &now_playing);
    CHECK(strcmp(fake_hal_audio_playing_path(), FIRST) == 0);
    CHECK_EQUAL(BROWSE_FOLDER, player.queue.plan.source.kind);
    CHECK_EQUAL(PLAYER_PLAYING, player_status(&player).state);
}

static void unsupported_and_unindexed_files_keep_playback_unchanged(void)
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
    CHECK(strlen(label) < FILE_MANAGER_LABEL_BYTES);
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
    recent_store_load(&store, player.library);
    recent_store_put(&store, FIRST, 42000);
    recent_store_put(&store, "/missing/track.mp3", 8000);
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
    CHECK_EQUAL(42000, fake_hal_audio_last_seek());
}

static void recent_selection_follows_its_folder_when_playback_reorders_the_list(void)
{
    recent_selection_resumes_and_missing_entries_are_retained();
    CHECK_EQUAL(1, recent.list.selected);
    recent_store_put(&store, FIRST, 43000);
    recent.screen.update(&recent, 1000);
    CHECK_EQUAL(0, recent.list.selected);
    recent_store_put(&store, "/third/new.mp3", 0);
    recent.screen.update(&recent, 2000);
    CHECK_EQUAL(1, recent.list.selected);
    CHECK_EQUAL(3, store.count);
}

static void a_position_beyond_a_shortened_file_restarts_from_the_beginning(void)
{
    start();
    CHECK(player_play_path(&player, FIRST, UINT32_MAX, 42));
    CHECK_EQUAL(0, fake_hal_audio_last_seek());
}

static void cue_files_open_titles_and_return_to_the_physical_directory(void)
{
    start();
    player_init(&player, fixture_cue_library_open(&fixture));
    fake_hal_add_directory_entry("/", "CUE", true, false);
    fake_hal_add_directory_entry("/CUE", "album.wav", false, false);
    fake_hal_add_directory_entry("/CUE", "album.cue", false, false);
    enter();
    key(&files.screen, KEY_PLAY);
    CHECK_EQUAL(2, files.count);
    CHECK(strcmp(files.model.label(&files, 0), "album.wav") == 0);
    key(&files.screen, KEY_VOLUME_UP);
    CHECK(files.model.opens(&files, 1));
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
    CHECK_EQUAL(BROWSE_PLAYLIST_TRACKS, player.queue.plan.source.kind);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/CUE") == 0);
    CHECK_EQUAL(2, files.count);
    CHECK_EQUAL(1, files.list.selected);
    CHECK(strcmp(files.model.label(&files, 1), "album.cue") == 0);
    key(&files.screen, KEY_BACK);
    CHECK(strcmp(files.path, "/") == 0);
}

static void an_unindexed_cue_does_not_replace_current_playback(void)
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

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(cue_files_open_titles_and_return_to_the_physical_directory),
        TEST_CASE(an_unindexed_cue_does_not_replace_current_playback),
        TEST_CASE(browsing_lists_both_volumes_and_hides_system_files),
        TEST_CASE(pages_restore_the_parent_selection_after_leaving_a_folder),
        TEST_CASE(browsing_other_folders_does_not_change_the_playing_queue),
        TEST_CASE(selecting_an_indexed_file_starts_its_folder_queue),
        TEST_CASE(unsupported_and_unindexed_files_keep_playback_unchanged),
        TEST_CASE(a_failed_explicit_play_does_not_skip_to_another_track),
        TEST_CASE(a_long_unicode_label_opens_the_complete_directory_name),
        TEST_CASE(empty_or_missing_storage_is_safe_to_select_and_leave),
        TEST_CASE(recent_selection_resumes_and_missing_entries_are_retained),
        TEST_CASE(recent_selection_follows_its_folder_when_playback_reorders_the_list),
        TEST_CASE(a_position_beyond_a_shortened_file_restarts_from_the_beginning),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
