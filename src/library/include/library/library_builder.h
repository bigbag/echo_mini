#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/audio_range.h"

typedef struct BuilderTrack {
    const char *path;
    const char *title;
    const char *artist;
    const char *album_artist;
    const char *album;
    const char *genre;
    uint16_t year;
    uint8_t disc;
    uint8_t number;
    uint32_t duration_ms;
    uint32_t modified;
    bool album_artist_guessed;
    uint8_t chapters;
    int8_t track_gain;
    int8_t album_gain;
    bool album_gain_known;
    AudioRange range;
    const char *cue_path;
} BuilderTrack;

typedef struct ByteSink {
    bool (*write)(void *context, uint32_t offset, const void *bytes, uint32_t length);
    void *context;
} ByteSink;

typedef struct BuilderScratch {
    bool (*read)(void *context, uint32_t offset, void *bytes, uint32_t length);
    bool (*write)(void *context, uint32_t offset, const void *bytes, uint32_t length);
    void *context;
    uint32_t size;
} BuilderScratch;

typedef enum BuilderResult {
    BUILDER_OK,
    BUILDER_OUT_OF_MEMORY,
    BUILDER_TOO_MANY,
    BUILDER_WRITE_FAILED,
    BUILDER_NO_ROOM
} BuilderResult;

typedef struct LibraryBuilder {
    void *state;
} LibraryBuilder;

typedef enum FolderOrder {
    FOLDER_ORDER_AUTO,
    FOLDER_ORDER_NAMES,
    FOLDER_ORDER_TAGS,
    FOLDER_ORDER_TITLE,
    FOLDER_ORDER_NEWEST
} FolderOrder;

#ifdef __cplusplus
extern "C" {
#endif

void library_builder_init(LibraryBuilder *builder, void *memory, uint32_t size,
                          BuilderScratch scratch);
void library_builder_folder_order(LibraryBuilder *builder, FolderOrder order);
BuilderResult library_builder_add_track(LibraryBuilder *builder, const BuilderTrack *track);
BuilderResult library_builder_find_file(LibraryBuilder *builder, const char *root_relative_path,
                                        uint16_t *track);
BuilderResult library_builder_file_modified(LibraryBuilder *builder, uint16_t track,
                                            uint32_t *modified);
BuilderResult library_builder_replace_file(LibraryBuilder *builder, uint16_t track);
BuilderResult library_builder_prepare(LibraryBuilder *builder);
BuilderResult library_builder_begin_playlist(LibraryBuilder *builder, const char *name,
                                             const char *folder);
BuilderResult library_builder_begin_cue_playlist(LibraryBuilder *builder, const char *name,
                                                 const char *folder, const char *cue_path);
BuilderResult library_builder_playlist_entry(LibraryBuilder *builder, const char *entry);
BuilderResult library_builder_finish(LibraryBuilder *builder, ByteSink sink, uint32_t capacity,
                                     uint32_t *length);

#ifdef __cplusplus
}
#endif
