#pragma once

#include "codec/ape_filters.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    APE_CHUNK = 1024,
    APE_WORKSPACE_LIMIT = 57344
};

typedef struct {
    uint16_t version, compression, bits, channels;
} ApeConfig;

typedef struct {
    size_t (*read)(void *, uint32_t, uint8_t *, size_t);
    bool (*cancelled)(void *);
    void *context;
} ApeInput;

typedef struct {
    bool (*start)(void *, uint16_t);
    bool (*apply)(void *, unsigned, int32_t *, unsigned);
    void *context;
} ApeFilterHook;

typedef struct {
    uint32_t k, sum;
} ApeRice;
typedef struct {
    int64_t last[2], a[2], b[2], history[562];
    uint64_t ca[2][4], cb[2][5];
    unsigned pos;
} ApePredictor;
typedef struct {
    ApeConfig cfg;
    ApeInput input;
    ApeFilterHook hook;
    uint32_t offset, bytes, next, cache_pos, cache_len, remaining;
    uint32_t crc, expected, flags, low, range, help, buffer;
    ApeRice rice[2];
    ApeFilters filters;
    ApePredictor pred;
    int32_t pcm[2][APE_CHUNK];
    uint8_t cache[4096];
    int mode, error, crc_mismatch, opened, active;
} ApeDecoder;

bool ape_open(ApeDecoder *, ApeConfig, ApeInput);
void ape_set_filter_hook(ApeDecoder *, ApeFilterHook);
bool ape_frame(ApeDecoder *, uint32_t offset, uint32_t bytes, uint32_t skip, uint32_t samples);
int ape_decode(ApeDecoder *, const int32_t **left, const int32_t **right);
