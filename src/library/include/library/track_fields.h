#pragma once

#include <stdint.h>

#include "core/audio_range.h"
#include "library/track_tags.h"

enum {
    TRACK_FIELD_TEXT_CAPACITY = 768
};

typedef struct TrackFieldValues {
    const char *path, *title, *artist, *album_artist, *album, *genre;
    uint16_t year;
    uint8_t disc, number;
    uint32_t duration_ms, modified;
    bool album_artist_guessed;
    uint8_t chapters;
    int8_t track_gain, album_gain;
    bool album_gain_known;
    AudioRange range;
    const char *cue_path;
} TrackFieldValues;

typedef struct TrackFields {
    char title[TRACK_FIELD_TEXT_CAPACITY];
    char album[TRACK_FIELD_TEXT_CAPACITY];
    TrackFieldValues track;
} TrackFields;

uint32_t track_fields_number(const char *text);
uint32_t track_fields_year(const char *text);
bool track_fields_gain(const char *text, int8_t *half_db);
void track_fields_from_tags(const char *path, const TrackTags *tags, TrackFields *fields);
