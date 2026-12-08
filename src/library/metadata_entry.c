#include "library/metadata_overlay.h"

__attribute__((used, section(".overlay.entry"))) const MetadataOverlay METADATA_OVERLAY_ENTRY = {
    cue_reader_open,   cue_reader_next,        playlist_reader_open, playlist_reader_next,
    mp4_chapters_read, track_fields_from_tags, track_tags_read,      tags_open_picture};
