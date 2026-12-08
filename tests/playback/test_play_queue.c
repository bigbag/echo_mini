#include <string.h>

#include "check.h"
#include "fake_hal.h"
#include "playback/play_queue.h"

static PlayQueue queue;

static void add(const char *name, const char *path)
{
    static const uint8_t bytes[] = {0};
    fake_hal_add_directory_entry("/Album", name, false, false);
    fake_hal_add_file(path, bytes, sizeof bytes);
}

static void folder_queue_uses_natural_order_and_retains_anchor(void)
{
    fake_hal_reset();
    add("10.mp3", "/Album/10.mp3");
    add("2.mp3", "/Album/2.mp3");
    add("1.mp3", "/Album/1.mp3");
    CHECK(play_queue_open(&queue, "/Album/2.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 1));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/2.mp3") == 0);
    PlayQueueCursor next;
    CHECK(play_queue_neighbor(&queue, 1, false, &next));
    CHECK(play_queue_move_to(&queue, next));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/10.mp3") == 0);
    CHECK(!play_queue_neighbor(&queue, 1, false, &next));
    CHECK(play_queue_neighbor(&queue, 1, true, &next));
    CHECK(play_queue_move_to(&queue, next));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/1.mp3") == 0);
}

static void malformed_cue_does_not_play_its_valid_prefix(void)
{
    static const uint8_t cue[] = "FILE \"1.mp3\" MP3\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n  "
                                 "TRACK 02 AUDIO\n    INDEX 01 99:99:99\n";
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    fake_hal_add_file("/Album/bad.cue", cue, sizeof cue - 1);
    CHECK(!play_queue_open(&queue, "/Album/bad.cue", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
}

static void cue_rejects_reused_file_with_decreasing_positions(void)
{
    static const uint8_t cue[] = "FILE \"1.mp3\" MP3\n"
                                 " TRACK 01 AUDIO\n"
                                 " INDEX 01 00:10:00\n"
                                 "FILE \"2.mp3\" MP3\n"
                                 " TRACK 02 AUDIO\n"
                                 " INDEX 01 00:00:00\n"
                                 "FILE \"1.mp3\" MP3\n"
                                 " TRACK 03 AUDIO\n"
                                 " INDEX 01 00:05:00\n";
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    add("2.mp3", "/Album/2.mp3");
    fake_hal_add_file("/Album/reused.cue", cue, sizeof cue - 1);
    CHECK(!play_queue_open(&queue, "/Album/reused.cue", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
}

static void cue_tracks_keep_their_titles_ranges_and_relative_durations(void)
{
    static const uint8_t cue[] = "FILE \"1.mp3\" MP3\n"
                                 " TRACK 01 AUDIO\n"
                                 " TITLE \"First\"\n"
                                 " INDEX 01 00:00:00\n"
                                 " TRACK 02 AUDIO\n"
                                 " TITLE \"Second\"\n"
                                 " INDEX 01 00:01:00\n";
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    fake_hal_add_file("/Album/good.cue", cue, sizeof cue - 1);
    CHECK(play_queue_open(&queue, "/Album/good.cue", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(strcmp(play_queue_current(&queue)->title, "First") == 0);
    CHECK_EQUAL(75, play_queue_current(&queue)->range.end_cd_frame);
    CHECK_EQUAL(1000, play_queue_current(&queue)->duration_ms);
    PlayQueueCursor next;
    CHECK(play_queue_neighbor(&queue, 1, false, &next));
    CHECK(play_queue_move_to(&queue, next));
    CHECK(strcmp(play_queue_current(&queue)->title, "Second") == 0);
    CHECK_EQUAL(75, play_queue_current(&queue)->range.start_cd_frame);
}

static void missing_playlist_entries_keep_their_own_positions(void)
{
    static const uint8_t list[] = "missing.mp3\n1.mp3\n/Album/2.mp3\n";
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    add("2.mp3", "/Album/2.mp3");
    fake_hal_add_file("/Album/list.m3u", list, sizeof list - 1);
    CHECK(!play_queue_open(&queue, "/Album/list.m3u", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(play_queue_browse(&queue, "/Album/list.m3u"));
    CHECK_EQUAL(3, queue.count);
    FileTrack missing;
    CHECK(!play_queue_track_at(&queue, (PlayQueueCursor){0}, &missing));
    CHECK(strcmp(missing.path, "/Album/missing.mp3") == 0);
    CHECK(play_queue_open(&queue, "/Album/list.m3u", 2, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/2.mp3") == 0);
    CHECK_EQUAL(3, play_queue_place(&queue).total);
    CHECK(!play_queue_open(&queue, "/Album/list.m3u", 3, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
}

static void changing_shuffle_keeps_the_current_file(void)
{
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    add("2.mp3", "/Album/2.mp3");
    CHECK(play_queue_open(&queue, "/Album/2.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    CHECK(play_queue_set_shuffle(&queue, SHUFFLE_SONGS, 123));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/2.mp3") == 0);
    CHECK(play_queue_set_shuffle(&queue, SHUFFLE_OFF, 0));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Album/2.mp3") == 0);
}

static void title_order_uses_titles_instead_of_filename_prefixes(void)
{
    fake_hal_reset();
    add("1 - Zebra.mp3", "/Album/1 - Zebra.mp3");
    add("2 - Apple.mp3", "/Album/2 - Apple.mp3");
    CHECK(play_queue_open(&queue, "/Album/1 - Zebra.mp3", 0, FOLDER_ORDER_TITLE, SHUFFLE_OFF, 0));
    PlayQueueCursor previous;
    CHECK(play_queue_neighbor(&queue, -1, false, &previous));
    CHECK(play_queue_move_to(&queue, previous));
    CHECK(strcmp(play_queue_current(&queue)->title, "Apple") == 0);
}

static void a_folder_named_like_a_playlist_is_still_a_folder(void)
{
    static const uint8_t bytes[] = {0};
    fake_hal_reset();
    fake_hal_add_directory_entry("/mix.cue", "1.mp3", false, false);
    fake_hal_add_directory_entry("/mix.cue", "2.mp3", false, false);
    fake_hal_add_file("/mix.cue/1.mp3", bytes, sizeof bytes);
    fake_hal_add_file("/mix.cue/2.mp3", bytes, sizeof bytes);
    CHECK(play_queue_open(&queue, "/mix.cue/1.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    PlayQueueCursor next;
    CHECK(play_queue_neighbor(&queue, 1, false, &next));
    CHECK(play_queue_move_to(&queue, next));
    CHECK(strcmp(play_queue_current(&queue)->path, "/mix.cue/2.mp3") == 0);
}

static void shuffled_playback_starts_at_the_anchor_and_visits_the_rest(void)
{
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    add("2.mp3", "/Album/2.mp3");
    add("3.mp3", "/Album/3.mp3");
    CHECK(play_queue_open(&queue, "/Album/2.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_SONGS, 42));
    CHECK_EQUAL(1, play_queue_place(&queue).number);
    unsigned seen = 0;
    for (int i = 0; i < 3; i++) {
        const char *name = path_name(play_queue_current(&queue)->path);
        seen |= 1u << (name[0] - '1');
        PlayQueueCursor next;
        if (i < 2) {
            CHECK(play_queue_neighbor(&queue, 1, false, &next));
            CHECK(play_queue_move_to(&queue, next));
        } else {
            CHECK(!play_queue_neighbor(&queue, 1, false, &next));
        }
    }
    CHECK_EQUAL(7, seen);
}

static void unavailable_folder_items_do_not_shift_other_shuffle_positions(void)
{
    fake_hal_reset();
    add("1.mp3", "/Album/1.mp3");
    fake_hal_add_directory_entry("/Album", "missing.mp3", false, false);
    add("2.mp3", "/Album/2.mp3");
    CHECK(play_queue_open(&queue, "/Album/1.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_SONGS, 42));
    unsigned found = 0, unavailable = 0;
    for (uint16_t i = 0; i < queue.count; i++) {
        FileTrack track;
        if (!play_queue_track_at(&queue, (PlayQueueCursor){i}, &track)) {
            unavailable++;
        } else if (strcmp(track.path, "/Album/2.mp3") == 0) {
            found++;
        }
    }
    CHECK_EQUAL(1, found);
    CHECK_EQUAL(1, unavailable);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(folder_queue_uses_natural_order_and_retains_anchor),
        TEST_CASE(malformed_cue_does_not_play_its_valid_prefix),
        TEST_CASE(cue_rejects_reused_file_with_decreasing_positions),
        TEST_CASE(cue_tracks_keep_their_titles_ranges_and_relative_durations),
        TEST_CASE(missing_playlist_entries_keep_their_own_positions),
        TEST_CASE(changing_shuffle_keeps_the_current_file),
        TEST_CASE(a_folder_named_like_a_playlist_is_still_a_folder),
        TEST_CASE(shuffled_playback_starts_at_the_anchor_and_visits_the_rest),
        TEST_CASE(title_order_uses_titles_instead_of_filename_prefixes),
        TEST_CASE(unavailable_folder_items_do_not_shift_other_shuffle_positions),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
