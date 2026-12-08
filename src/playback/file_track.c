#include "playback/file_track.h"

#include <string.h>

#include "core/utf8.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "library/track_fields.h"

static bool read_file(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    hal_audio_service();
    return hal_file_read(*(HalFile *)context, offset, buffer, length);
}

static void copy_text(char *out, const char *text, size_t capacity)
{
    size_t n = strlen(text);
    if (n >= capacity) {
        n = utf8_complete_length(text, capacity - 1);
    }
    memcpy(out, text, n);
    out[n] = '\0';
}

static void from_tags(const char *path, const TrackTags *tags, FileTrack *track)
{
    TrackFields fields;
    track_fields_from_tags(path, tags, &fields);
    *track = (FileTrack){0};
    copy_text(track->path, path, sizeof track->path);
    copy_text(track->title, fields.track.title, sizeof track->title);
    copy_text(track->artist, fields.track.artist, sizeof track->artist);
    copy_text(track->album, fields.track.album, sizeof track->album);
    copy_text(track->album_artist, fields.track.album_artist, sizeof track->album_artist);
    track->duration_ms = fields.track.duration_ms;
    track->chapters = tags->chapters;
    track->disc = fields.track.disc;
    track->number = fields.track.number;
    track->track_gain = fields.track.track_gain;
    track->album_gain = fields.track.album_gain;
    track->album_gain_known = fields.track.album_gain_known;
    track->picture = tags->picture;
}

bool file_track_read(const char *path, FileTrack *track)
{
    if (!path || !track || strlen(path) >= sizeof track->path || !file_track_audio_name(path)) {
        return false;
    }
    char requested[PLAYER_PATH_CAPACITY];
    memcpy(requested, path, strlen(path) + 1);
    path = requested;
    HalFile file;
    bool opened = hal_file_open(&file, path);
    TrackTags tags = {0};
    if (opened) {
        ByteSource source = {.read = read_file, .context = &file};
        if (!track_tags_read(source, file.size, track_tags_format_for_name(path), &tags)) {
            tags = (TrackTags){0};
        }
        hal_file_close(&file);
    }
    from_tags(path, &tags, track);
    return opened;
}

bool file_track_audio_name(const char *name)
{
    return name && track_tags_format_for_name(name) != TAG_FORMAT_UNKNOWN;
}

static bool suffix(const char *name, const char *extension)
{
    if (!name) {
        return false;
    }
    size_t n = strlen(name), e = strlen(extension);
    if (n <= e || name[n - e - 1] != '.') {
        return false;
    }
    name += n - e;
    while (*extension) {
        unsigned char c = (unsigned char)*name++;
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
        if (c != (unsigned char)*extension++) {
            return false;
        }
    }
    return true;
}

bool file_track_list_name(const char *name)
{
    return suffix(name, "m3u") || suffix(name, "m3u8");
}

bool file_track_cue_name(const char *name)
{
    return suffix(name, "cue");
}

static bool digit(unsigned char value)
{
    return value >= '0' && value <= '9';
}

int file_name_compare(const char *left, const char *right)
{
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    while (*a != '\0' && *b != '\0') {
        if (digit(*a) && digit(*b)) {
            while (*a == '0') {
                a++;
            }
            while (*b == '0') {
                b++;
            }
            const unsigned char *end_a = a;
            const unsigned char *end_b = b;
            while (digit(*end_a)) {
                end_a++;
            }
            while (digit(*end_b)) {
                end_b++;
            }
            if (end_a - a != end_b - b) {
                return end_a - a < end_b - b ? -1 : 1;
            }
            while (a < end_a) {
                if (*a != *b) {
                    return (int)*a - (int)*b;
                }
                a++;
                b++;
            }
            continue;
        }
        unsigned char x = *a >= 'A' && *a <= 'Z' ? (unsigned char)(*a + ('a' - 'A')) : *a;
        unsigned char y = *b >= 'A' && *b <= 'Z' ? (unsigned char)(*b + ('a' - 'A')) : *b;
        if (x != y) {
            return (int)x - (int)y;
        }
        a++;
        b++;
    }
    if (*a != *b) {
        return (int)*a - (int)*b;
    }
    a = (const unsigned char *)left;
    b = (const unsigned char *)right;
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)*a - (int)*b;
}
