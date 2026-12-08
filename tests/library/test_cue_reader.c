#include <string.h>

#include "check.h"
#include "library/cue_reader.h"
#include "memory_source.h"

static CueResult parse(const char *text, CueTrack *first, CueTrack *second)
{
    MemorySource memory = {.bytes = (const uint8_t *)text, .size = (uint32_t)strlen(text)};
    CueReader reader;
    CueResult result = cue_reader_open(&reader, memory_source(&memory), memory.size);
    if (result == CUE_TRACK) {
        result = cue_reader_next(&reader, first);
    }
    if (result == CUE_TRACK) {
        result = cue_reader_next(&reader, second);
    }
    if (result == CUE_TRACK) {
        result = cue_reader_next(&reader, second);
    }
    return result;
}

static void boundaries_and_metadata_follow_index_one(void)
{
    static const char TEXT[] =
        "PERFORMER \"Band\"\nTITLE \"Album\"\n"
        "FILE \"image.flac\" WAVE\nTRACK 01 AUDIO\nTITLE \"First\"\n"
        "PREGAP 00:03:00\nINDEX 01 00:00:01\n"
        "TRACK 02 AUDIO\nINDEX 00 00:00:70\nINDEX 01 00:01:01\npostgap 00:02:00\n";
    CueTrack first, second;
    CHECK(parse(TEXT, &first, &second) == CUE_END);
    CHECK(strcmp(first.file, "image.flac") == 0);
    CHECK(strcmp(first.album, "Album") == 0);
    CHECK(strcmp(first.performer, "Band") == 0);
    CHECK(strcmp(first.title, "First") == 0);
    CHECK(first.number == 1 && first.start == 1 && first.end == 76);
    CHECK(second.number == 2 && second.start == 76 && second.end == 0);
}

static void invalid_times_and_track_order_reject_the_sheet(void)
{
    static const char *const TEXT[] = {
        "FILE \"x.wav\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:60:00\n",
        "FILE \"x.wav\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\nINDEX 01 00:01:00\n",
        "FILE \"x.wav\" BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n",
        "FILE \"x.wav\" WAVE\nTRACK 02 AUDIO\nINDEX 01 00:00:00\nTRACK 01 AUDIO\nINDEX 01 "
        "00:01:00\n",
    };
    for (unsigned i = 0; i < sizeof TEXT / sizeof TEXT[0]; i++) {
        CueTrack first, second;
        CHECK(parse(TEXT[i], &first, &second) == CUE_INVALID);
    }
}

static void multiple_files_end_at_eof(void)
{
    CueTrack first, second;
    CHECK(parse("FILE \"a.wav\" WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:01\n"
                "FILE \"b.mp3\" MP3\nTRACK 02 AUDIO\nINDEX 01 00:00:02\n",
                &first, &second) == CUE_END);
    CHECK(strcmp(first.file, "a.wav") == 0 && first.end == 0);
    CHECK(strcmp(second.file, "b.mp3") == 0 && second.start == 2 && second.end == 0);
}

static void utf16_and_legacy_text_are_decoded(void)
{
    static const uint8_t UTF16[] = {
        0xff, 0xfe, 'F', 0, 'I', 0, 'L', 0, 'E',  0, ' ',  0, 'x',  0, '.',  0, 'w', 0,
        'a',  0,    'v', 0, ' ', 0, 'W', 0, 'A',  0, 'V',  0, 'E',  0, '\n', 0, 'T', 0,
        'R',  0,    'A', 0, 'C', 0, 'K', 0, ' ',  0, '0',  0, '1',  0, ' ',  0, 'A', 0,
        'U',  0,    'D', 0, 'I', 0, 'O', 0, '\n', 0, 'T',  0, 'I',  0, 'T',  0, 'L', 0,
        'E',  0,    ' ', 0, 'C', 0, 'a', 0, 'f',  0, 0xe9, 0, '\n', 0, 'I',  0, 'N', 0,
        'D',  0,    'E', 0, 'X', 0, ' ', 0, '0',  0, '1',  0, ' ',  0, '0',  0, '0', 0,
        ':',  0,    '0', 0, '0', 0, ':', 0, '0',  0, '0',  0, '\n', 0};
    MemorySource memory = {.bytes = UTF16, .size = sizeof UTF16};
    CueReader reader;
    CueTrack track;
    CHECK(cue_reader_open(&reader, memory_source(&memory), memory.size) == CUE_TRACK);
    CHECK(cue_reader_next(&reader, &track) == CUE_TRACK);
    CHECK(strcmp(track.title, "Caf\xc3\xa9") == 0);
    CHECK(cue_reader_next(&reader, &track) == CUE_END);
    uint8_t big_endian[sizeof UTF16];
    big_endian[0] = 0xfe;
    big_endian[1] = 0xff;
    for (size_t i = 2; i < sizeof UTF16; i += 2) {
        big_endian[i] = UTF16[i + 1];
        big_endian[i + 1] = UTF16[i];
    }
    memory.bytes = big_endian;
    CHECK(cue_reader_open(&reader, memory_source(&memory), memory.size) == CUE_TRACK);
    CHECK(cue_reader_next(&reader, &track) == CUE_TRACK);
    CHECK(strcmp(track.title, "Caf\xc3\xa9") == 0);
    CueTrack first, second;
    CHECK(parse("FILE x.wav WAVE\nTRACK 01 AUDIO\nTITLE Caf\xe9\nINDEX 01 00:00:00\n", &first,
                &second) == CUE_END);
    CHECK(strcmp(first.title, "Caf\xc3\xa9") == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(boundaries_and_metadata_follow_index_one),
        TEST_CASE(invalid_times_and_track_order_reject_the_sheet),
        TEST_CASE(utf16_and_legacy_text_are_decoded),
        TEST_CASE(multiple_files_end_at_eof),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
