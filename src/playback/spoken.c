#include "playback/spoken.h"

#include <stddef.h>

#include "core/hash.h"

static const char *relative(const char *path)
{
    while (*path == '/') {
        path++;
    }
    return path;
}

static size_t text_length(const char *text)
{
    size_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static size_t last_slash(const char *text)
{
    size_t found = text_length(text);
    for (size_t index = 0; text[index] != '\0'; index++) {
        if (text[index] == '/') {
            found = index;
        }
    }
    return found;
}

static uint32_t slash_count(const char *text)
{
    uint32_t count = 0;
    for (size_t index = 0; text[index] != '\0'; index++) {
        count += text[index] == '/' ? 1u : 0u;
    }
    return count;
}

uint32_t spoken_track_key(const char *path)
{
    const char *start = relative(path);
    return hash_update(HASH_START, start, text_length(start));
}

uint32_t spoken_bookmark_key(const char *path)
{
    const char *start = relative(path);
    if (spoken_kind_of(start) != SPOKEN_AUDIOBOOK || slash_count(start) < 2) {
        return spoken_track_key(start);
    }
    return hash_update(HASH_START, start, last_slash(start));
}

bool spoken_near_end(uint32_t position_ms, uint32_t duration_ms)
{
    if (duration_ms == 0) {
        return false;
    }
    uint32_t margin = duration_ms / SPOKEN_FINISH_DIVISOR;
    margin = margin < SPOKEN_FINISH_MARGIN_MS ? margin : SPOKEN_FINISH_MARGIN_MS;
    return position_ms + margin >= duration_ms;
}
