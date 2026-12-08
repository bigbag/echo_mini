#pragma once

#include "codec/ape_file.h"
#include "device/core1_input.h"
#include "device/core1_stream.h"

typedef struct Core1Ape {
    ApeDecoder *decoder;
    Core1InputReader *reader;
    ApeFilterHook filter;
    ApeFile file;
    uint32_t frame_index;
    uint32_t position;
    uint32_t first_sample;
    bool active;
    bool failed;
} Core1Ape;

Core1Decoder core1_ape_decoder(Core1Ape *ape, ApeDecoder *decoder, Core1InputReader *reader,
                               ApeFilterHook filter);
