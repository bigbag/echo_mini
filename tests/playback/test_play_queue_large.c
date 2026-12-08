#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "playback/play_queue.h"

enum {
    FILES = 128
};

static unsigned directory_opens;
static unsigned file_opens;
static unsigned directory_reads;
static unsigned file_reads;
static unsigned audio_reads;
static char playlist[256];
static char sheet[1024];

bool hal_dir_open(HalDir *dir, const char *path)
{
    directory_opens++;
    if (strcmp(path, "/Music") != 0) {
        return false;
    }
    dir->handle = 0;
    return true;
}

bool hal_dir_next(HalDir *dir, HalDirEntry *entry)
{
    directory_reads++;
    if (dir->handle >= FILES) {
        return false;
    }
    *entry = (HalDirEntry){0};
    snprintf(entry->name, sizeof entry->name, "%04d.mp3", dir->handle++);
    return true;
}

void hal_dir_close(HalDir *dir)
{
    (void)dir;
}

bool hal_file_open(HalFile *file, const char *path)
{
    file_opens++;
    if (strcmp(path, "/Music/list.m3u") == 0) {
        *file = (HalFile){.handle = FILES, .size = (uint32_t)strlen(playlist)};
        return true;
    }
    if (strcmp(path, "/Music/disc.cue") == 0) {
        *file = (HalFile){.handle = FILES + 1, .size = (uint32_t)strlen(sheet)};
        return true;
    }
    int index, end = 0;
    if (sscanf(path, "/Music/%d.mp3%n", &index, &end) != 1 || path[end] || index < 0 ||
        index >= FILES) {
        return false;
    }
    *file = (HalFile){.handle = index, .size = 128};
    return true;
}

bool hal_file_read(HalFile file, uint32_t offset, void *buffer, uint32_t length)
{
    file_reads++;
    if (file.handle == FILES || file.handle == FILES + 1) {
        const char *text = file.handle == FILES ? playlist : sheet;
        uint32_t size = (uint32_t)strlen(text);
        if (offset > size || length > size - offset) {
            return false;
        }
        memcpy(buffer, text + offset, length);
        return true;
    }
    audio_reads++;
    if (offset > 128 || length > 128 - offset) {
        return false;
    }
    if (length) {
        memset(buffer, 0, length);
    }
    return true;
}

void hal_file_close(HalFile *file)
{
    file->handle = -1;
}

void hal_audio_service(void)
{
}

static PlayQueue queue;

static void shuffled_target_uses_one_directory_pass(uint16_t ordinal, const char *expected)
{
    PlayQueueCursor cursor = {0};
    while (cursor.position < queue.count &&
           permutation_at(&queue.order, ((uint32_t)cursor.position + queue.shuffle_offset) %
                                            queue.count) != ordinal) {
        cursor.position++;
    }
    CHECK(cursor.position < queue.count);
    directory_opens = 0;
    file_opens = 0;
    directory_reads = 0;
    file_reads = 0;
    FileTrack track;
    CHECK(play_queue_track_at(&queue, cursor, &track));
    CHECK(strcmp(track.path, expected) == 0);
    CHECK_EQUAL(1, directory_opens);
    CHECK_EQUAL(1, file_opens);
    CHECK(directory_reads <= FILES + 1);
    CHECK(file_reads <= 10);
    CHECK(play_queue_commit(&queue, cursor, &track));
    CHECK(strcmp(play_queue_current(&queue)->path, expected) == 0);
}

static void filename_orders_open_only_the_selected_file(void)
{
    const FolderOrder orders[] = {FOLDER_ORDER_NAMES, FOLDER_ORDER_NEWEST};
    for (size_t i = 0; i < sizeof orders / sizeof orders[0]; i++) {
        file_opens = 0;
        CHECK(play_queue_open(&queue, "/Music/0000.mp3", 0, orders[i], SHUFFLE_OFF, 0));
        CHECK_EQUAL(1, file_opens);
        file_opens = 0;
        FileTrack track;
        CHECK(play_queue_track_at(&queue, (PlayQueueCursor){1}, &track));
        CHECK(strcmp(track.path, "/Music/0001.mp3") == 0);
        CHECK_EQUAL(1, file_opens);
    }
}

static void visible_rows_near_a_late_anchor_share_a_sorted_window(void)
{
    CHECK(play_queue_open(&queue, "/Music/0080.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
    directory_opens = 0;
    directory_reads = 0;
    for (uint16_t position = 81; position < 89; position++) {
        FileTrack track;
        char expected[32];
        snprintf(expected, sizeof expected, "/Music/%04u.mp3", position);
        CHECK(play_queue_track_at(&queue, (PlayQueueCursor){position}, &track));
        CHECK(strcmp(track.path, expected) == 0);
    }
    CHECK(directory_opens <= 2);
    CHECK(directory_reads <= 2 * (FILES + 1));
}

static void sorted_wraparound_uses_one_directory_pass(void)
{
    const char *paths[] = {"/Music/0000.mp3", "/Music/0127.mp3"};
    for (unsigned from = 0; from < 2; from++) {
        CHECK(play_queue_open(&queue, paths[from], 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
        PlayQueueCursor cursor;
        CHECK(play_queue_neighbor(&queue, from == 0 ? -1 : 1, true, &cursor));
        directory_opens = 0;
        directory_reads = 0;
        file_opens = 0;
        FileTrack track;
        CHECK(play_queue_track_at(&queue, cursor, &track));
        CHECK(strcmp(track.path, paths[1 - from]) == 0);
        CHECK_EQUAL(1, directory_opens);
        CHECK(directory_reads <= FILES + 1);
        CHECK_EQUAL(1, file_opens);
    }
}

static void list_rows_read_only_the_selected_audio_metadata(void)
{
    size_t list_length = 0, cue_length = 0;
    cue_length +=
        (size_t)snprintf(sheet + cue_length, sizeof sheet - cue_length, "FILE \"0000.mp3\" MP3\n");
    for (int i = 0; i < 8; i++) {
        list_length += (size_t)snprintf(playlist + list_length, sizeof playlist - list_length,
                                        "%04d.mp3\n", i);
        cue_length += (size_t)snprintf(sheet + cue_length, sizeof sheet - cue_length,
                                       " TRACK %02d AUDIO\n INDEX 01 00:%02d:00\n", i + 1, i);
    }
    const char *sources[] = {"/Music/list.m3u", "/Music/disc.cue"};
    for (unsigned source = 0; source < 2; source++) {
        CHECK(play_queue_open(&queue, sources[source], 0, FOLDER_ORDER_NAMES, SHUFFLE_OFF, 0));
        audio_reads = 0;
        for (uint16_t position = 1; position < 8; position++) {
            FileTrack track;
            CHECK(play_queue_track_at(&queue, (PlayQueueCursor){position}, &track));
        }
        CHECK(audio_reads <= 32);
    }
}

static void shuffled_targets_use_one_directory_pass(void)
{
    CHECK(play_queue_open(&queue, "/Music/0000.mp3", 0, FOLDER_ORDER_NAMES, SHUFFLE_SONGS, 29));
    shuffled_target_uses_one_directory_pass(63, "/Music/0063.mp3");
    shuffled_target_uses_one_directory_pass(127, "/Music/0127.mp3");
    CHECK(play_queue_set_shuffle(&queue, SHUFFLE_OFF, 0));
    CHECK(strcmp(play_queue_current(&queue)->path, "/Music/0127.mp3") == 0);
    CHECK_EQUAL(128, play_queue_place(&queue).number);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(shuffled_targets_use_one_directory_pass),
        TEST_CASE(filename_orders_open_only_the_selected_file),
        TEST_CASE(visible_rows_near_a_late_anchor_share_a_sorted_window),
        TEST_CASE(sorted_wraparound_uses_one_directory_pass),
        TEST_CASE(list_rows_read_only_the_selected_audio_metadata),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
