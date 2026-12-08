#include "library/track_tags.h"

#include <stddef.h>

typedef struct FormatName {
    const char *extension;
    TagFormat format;
} FormatName;

static const FormatName FORMATS[] = {
    {"flac", TAG_FORMAT_FLAC}, {"ogg", TAG_FORMAT_OGG}, {"opus", TAG_FORMAT_OGG},
    {"mp3", TAG_FORMAT_MP3},   {"m4a", TAG_FORMAT_MP4}, {"m4b", TAG_FORMAT_MP4},
    {"wav", TAG_FORMAT_WAV},   {"wma", TAG_FORMAT_WMA}, {"ape", TAG_FORMAT_APE},
    {"dsf", TAG_FORMAT_DSF},   {"dff", TAG_FORMAT_DFF}, {"qoa", TAG_FORMAT_QOA},
};

static bool same_folded(const char *text, const char *wanted)
{
    for (; *wanted != '\0'; text++, wanted++) {
        char character = *text;
        char folded =
            character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a') : character;
        if (folded != *wanted) {
            return false;
        }
    }
    return *text == '\0';
}

TagFormat track_tags_format_for_name(const char *name)
{
    const char *dot = NULL;
    for (const char *cursor = name; *cursor != '\0'; cursor++) {
        dot = *cursor == '.' ? cursor : dot;
    }
    if (dot == NULL || dot == name) {
        return TAG_FORMAT_UNKNOWN;
    }
    for (size_t index = 0; index < sizeof FORMATS / sizeof FORMATS[0]; index++) {
        if (same_folded(dot + 1, FORMATS[index].extension)) {
            return FORMATS[index].format;
        }
    }
    return TAG_FORMAT_UNKNOWN;
}
