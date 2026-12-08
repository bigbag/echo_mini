#include "library/mp4_chapters.h"

enum {
    MS_PER_SECOND = 1000
};

uint32_t mp4_chapter_start_ms(const Mp4Chapters *chapters, uint16_t index)
{
    uint32_t seconds = 0;
    for (uint16_t at = 0; at <= index && at < MP4_CHAPTERS_KEPT; at++) {
        seconds += chapters->gap_seconds[at];
    }
    return seconds * MS_PER_SECOND;
}

uint16_t mp4_chapter_at(const Mp4Chapters *chapters, uint32_t position_ms)
{
    uint32_t seconds = 0;
    uint16_t found = 0;
    for (uint16_t index = 0; index < chapters->count && index < MP4_CHAPTERS_KEPT; index++) {
        seconds += chapters->gap_seconds[index];
        if (index > 0 && seconds * MS_PER_SECOND > position_ms) {
            break;
        }
        found = index;
    }
    return found;
}
