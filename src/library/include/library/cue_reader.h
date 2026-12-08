#pragma once

#include "library/byte_source.h"
#include <stdbool.h>
#include <stdint.h>

enum {
    CUE_TEXT = 256,
    CUE_LINE = 1025,
    CUE_CHUNK = 512
};

typedef enum CueResult {
    CUE_TRACK,
    CUE_END,
    CUE_INVALID,
    CUE_IO_ERROR
} CueResult;

typedef struct CueTrack {
    char file[CUE_TEXT];
    char title[CUE_TEXT];
    char performer[CUE_TEXT];
    char album[CUE_TEXT];
    char album_performer[CUE_TEXT];
    char genre[CUE_TEXT];
    char date[CUE_TEXT];
    char disc[CUE_TEXT];
    uint32_t start;
    uint32_t end;
    uint8_t number;
    uint32_t file_serial;
} CueTrack;

typedef struct CueReader {
    ByteSource source;
    uint32_t size, offset, chunk_start, chunk_length, checksum;
    uint8_t chunk[CUE_CHUNK];
    uint8_t encoding;
    bool failed, active, indexed, index00, file_has_track, have_pending, ended;
    uint8_t previous_number;
    uint32_t file_serial, index00_frame;
    char file[CUE_TEXT], album[CUE_TEXT], performer[CUE_TEXT];
    char genre[CUE_TEXT], date[CUE_TEXT], disc[CUE_TEXT];
    char line[CUE_LINE];
    CueTrack current, pending;
} CueReader;

CueResult cue_reader_open(CueReader *reader, ByteSource source, uint32_t size);
CueResult cue_reader_next(CueReader *reader, CueTrack *track);
