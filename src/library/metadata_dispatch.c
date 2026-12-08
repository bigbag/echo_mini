#include "hal/system.h"
#include "library/metadata_overlay.h"

#define METADATA_ENTRY ((const MetadataOverlay *)0x03091010u)

const char metadata_unknown_artist[] = "Unknown Artist";
const char metadata_unknown_album[] = "Unknown Album";
const char metadata_unknown_genre[] = "Unknown Genre";

#define DISPATCH(type, name, args, member, call, failure)                                          \
    type name args                                                                                 \
    {                                                                                              \
        if (!hal_system_metadata_acquire())                                                        \
            return failure;                                                                        \
        type result = METADATA_ENTRY->member call;                                                 \
        hal_system_metadata_release();                                                             \
        return result;                                                                             \
    }

DISPATCH(CueResult, cue_reader_open, (CueReader * r, ByteSource s, uint32_t n), cue_open, (r, s, n),
         CUE_IO_ERROR)
DISPATCH(CueResult, cue_reader_next, (CueReader * r, CueTrack *t), cue_next, (r, t), CUE_IO_ERROR)
DISPATCH(bool, playlist_reader_open, (PlaylistReader * r, ByteSource s, uint32_t n), playlist_open,
         (r, s, n), false)
DISPATCH(bool, playlist_reader_next, (PlaylistReader * r, char *e, uint32_t n), playlist_next,
         (r, e, n), false)
DISPATCH(bool, mp4_chapters_read, (Mp4Chapters * c, ByteSource s, uint32_t n), chapters_read,
         (c, s, n), false)
DISPATCH(bool, track_tags_read, (ByteSource s, uint32_t n, TagFormat f, TrackTags *t), tags_read,
         (s, n, f, t), false)
DISPATCH(bool, tags_open_picture,
         (TagPictureReader * r, ByteSource s, uint32_t n, TagPicture *p, ByteSource *b),
         picture_open, (r, s, n, p, b), false)

void track_fields_from_tags(const char *path, const TrackTags *tags, TrackFields *fields)
{
    if (hal_system_metadata_acquire()) {
        METADATA_ENTRY->fields_from_tags(path, tags, fields);
        hal_system_metadata_release();
    } else {
        *fields = (TrackFields){.track = {
                                    .path = path,
                                    .title = path,
                                    .artist = metadata_unknown_artist,
                                    .album_artist = metadata_unknown_artist,
                                    .album = metadata_unknown_album,
                                    .genre = metadata_unknown_genre,
                                    .disc = 1,
                                    .duration_ms = tags->duration_ms,
                                }};
    }
}
