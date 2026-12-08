#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/audio_range.h"
#include "core/path.h"
#include "library/track_tags.h"

enum {
    FILE_TRACK_TEXT_CAPACITY = 128
};

typedef struct FileTrack {
    char path[PLAYER_PATH_CAPACITY];
    char title[FILE_TRACK_TEXT_CAPACITY];
    char artist[FILE_TRACK_TEXT_CAPACITY];
    char album[FILE_TRACK_TEXT_CAPACITY];
    char album_artist[FILE_TRACK_TEXT_CAPACITY];
    AudioRange range;
    uint32_t duration_ms, modified;
    uint16_t chapters;
    uint8_t disc, number;
    int8_t track_gain, album_gain;
    bool album_gain_known;
    TagPicture picture;
} FileTrack;

#ifdef __cplusplus
extern "C" {
#endif

bool file_track_read(const char *path, FileTrack *track);
bool file_track_audio_name(const char *name);
bool file_track_list_name(const char *name);
bool file_track_cue_name(const char *name);
int file_name_compare(const char *a, const char *b);

#ifdef __cplusplus
}
#endif
