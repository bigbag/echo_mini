#pragma once

#include "library/cue_reader.h"
#include "library/mp4_chapters.h"
#include "library/playlist_reader.h"
#include "library/track_fields.h"
#include "tags_internal.h"

typedef struct MetadataOverlay {
    CueResult (*cue_open)(CueReader *, ByteSource, uint32_t);
    CueResult (*cue_next)(CueReader *, CueTrack *);
    bool (*playlist_open)(PlaylistReader *, ByteSource, uint32_t);
    bool (*playlist_next)(PlaylistReader *, char *, uint32_t);
    bool (*chapters_read)(Mp4Chapters *, ByteSource, uint32_t);
    void (*fields_from_tags)(const char *, const TrackTags *, TrackFields *);
    bool (*tags_read)(ByteSource, uint32_t, TagFormat, TrackTags *);
    bool (*picture_open)(TagPictureReader *, ByteSource, uint32_t, TagPicture *, ByteSource *);
} MetadataOverlay;
