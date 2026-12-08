#include <string.h>

#include "check.h"
#include "fake_hal.h"
#include "playback/file_track.h"
#include "tags_internal.h"

static void unreadable_tags_keep_the_audio_file_playable(void)
{
    static const uint8_t bytes[] = {0, 1, 2, 3};
    FileTrack track;
    fake_hal_reset();
    fake_hal_add_file("/Album/02 - Example.mp3", bytes, sizeof bytes);
    CHECK(file_track_read("/Album/02 - Example.mp3", &track));
    CHECK(strcmp(track.title, "Example") == 0);
    CHECK(strcmp(track.album, "Album") == 0);
    CHECK_EQUAL(2, track.number);
    CHECK(!file_track_read("/Album/missing.mp3", &track));
}

static void natural_order_distinguishes_numeric_and_case_ties(void)
{
    CHECK(file_name_compare("song2.mp3", "song10.mp3") < 0);
    CHECK(file_name_compare("Song2.mp3", "song2.mp3") < 0);
    CHECK(file_name_compare("song02.mp3", "song2.mp3") < 0);
}

static bool read_test_file(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    return hal_file_read(*(HalFile *)context, offset, buffer, length);
}

static void flac_vorbis_comment_pictures_read_from_the_file_source(void)
{
    static const uint8_t data[] = "fLaCAAAAAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAT/2P/Z";
    static const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
    fake_hal_reset();
    fake_hal_add_file("/picture.flac", data, sizeof data - 1);
    HalFile file;
    CHECK(hal_file_open(&file, "/picture.flac"));
    ByteSource source = {.read = read_test_file, .context = &file};
    TagPictureReader reader;
    TagPicture picture = {.kind = TAG_PICTURE_BASE64_FLAC_BLOCK,
                          .front = true,
                          .offset = 4,
                          .length = sizeof data - 5};
    ByteSource bytes;
    CHECK(tags_open_picture(&reader, source, file.size, &picture, &bytes));
    CHECK_EQUAL(4, picture.length);
    uint8_t actual[4];
    CHECK(bytes.read(bytes.context, picture.offset, actual, sizeof actual));
    CHECK(memcmp(actual, jpeg, sizeof jpeg) == 0);
    CHECK(!bytes.read(bytes.context, picture.offset + picture.length, actual, 1));
    hal_file_close(&file);
}

static void an_id3_prefixed_flac_opens_its_base64_picture(void)
{
    static const uint8_t prefix[] = "ID3\4\0\0\0\0\0\0fLaC";
    static const char comment[] =
        "METADATA_BLOCK_PICTURE=AAAAAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAT/2P/Z";
    static const uint8_t jpeg[] = {0xff, 0xd8, 0xff, 0xd9};
    uint8_t data[256] = {0};
    memcpy(data, prefix, sizeof prefix - 1);
    data[17] = 34;
    data[52] = 0x84;
    data[55] = (uint8_t)(12 + sizeof comment - 1);
    data[60] = 1;
    data[64] = sizeof comment - 1;
    memcpy(data + 68, comment, sizeof comment - 1);
    fake_hal_reset();
    fake_hal_add_file("/prefixed.flac", data, 68 + sizeof comment - 1);
    HalFile file;
    CHECK(hal_file_open(&file, "/prefixed.flac"));
    ByteSource source = {.read = read_test_file, .context = &file};
    TagPictureReader reader;
    TrackTags tags;
    CHECK(track_tags_read(source, file.size, TAG_FORMAT_FLAC, &tags));
    TagPicture picture = tags.picture;
    CHECK_EQUAL(TAG_PICTURE_BASE64_FLAC_BLOCK, picture.kind);
    ByteSource bytes;
    CHECK(tags_open_picture(&reader, source, file.size, &picture, &bytes));
    uint8_t actual[4];
    CHECK_EQUAL(sizeof jpeg, picture.length);
    CHECK(bytes.read(bytes.context, picture.offset, actual, sizeof actual));
    CHECK(memcmp(actual, jpeg, sizeof jpeg) == 0);
    hal_file_close(&file);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(unreadable_tags_keep_the_audio_file_playable),
        TEST_CASE(natural_order_distinguishes_numeric_and_case_ties),
        TEST_CASE(flac_vorbis_comment_pictures_read_from_the_file_source),
        TEST_CASE(an_id3_prefixed_flac_opens_its_base64_picture),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
