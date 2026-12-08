#pragma once

#include "codec/ape.h"

typedef struct ApeFile {
    ApeInput input;
    ApeConfig config;
    uint32_t size;
    uint32_t rate;
    uint32_t blocks;
    uint32_t final_blocks;
    uint32_t frames;
    uint32_t seek_offset;
    uint32_t audio_start;
    uint32_t audio_end;
    uint64_t samples;
} ApeFile;

typedef struct ApeFrame {
    uint32_t offset;
    uint32_t bytes;
    uint32_t skip;
    uint32_t samples;
} ApeFrame;

bool ape_file_open(ApeFile *file, ApeInput input, uint32_t size);
bool ape_file_frame(const ApeFile *file, uint32_t index, ApeFrame *frame);
