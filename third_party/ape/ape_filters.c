/*
 * Monkey's Audio decoder, adapted from FFmpeg apedec.c.
 * Copyright (c) 2007 Benjamin Zores <ben@geexbox.org>
 * Based upon libdemac by Dave Chapman.
 * Licensed under LGPL 2.1 or later; see COPYING.LGPLv2.1.
 */
#include "codec/ape_filters.h"
#include <limits.h>
#include <string.h>

#define HIST 512
static const uint16_t orders[5][3] = {
    {0, 0, 0}, {16, 0, 0}, {64, 0, 0}, {32, 256, 0}, {16, 256, 1280}};
static const uint8_t frac[5][3] = {{0, 0, 0}, {11, 0, 0}, {11, 0, 0}, {10, 13, 0}, {11, 13, 15}};

static int32_t s32(uint32_t x)
{
    int32_t y;
    __builtin_memcpy(&y, &x, sizeof(y));
    return y;
}
static int16_t s16(uint16_t x)
{
    int16_t y;
    __builtin_memcpy(&y, &x, sizeof(y));
    return y;
}
static int sign32(int32_t x)
{
    return (x < 0) - (x > 0);
}

void ape_filters_init(ApeFilters *filters, uint16_t compression)
{
    unsigned fset = compression / 1000 - 1, off = 0;
    filters->compression = compression;
    for (unsigned i = 0; i < 3; i++) {
        unsigned order = orders[fset][i];
        if (!order) {
            break;
        }
        for (unsigned ch = 0; ch < 2; ch++) {
            ApeFilterState *f = &filters->levels[i][ch];
            f->coeff = filters->storage + off;
            f->hist = f->coeff + order;
            f->adapt = f->hist + order;
            f->delay = f->hist + 2 * order;
            f->avg = 0;
            memset(f->coeff, 0, 3 * order * sizeof(int16_t));
            off += 3 * order + HIST;
        }
    }
}

void ape_filters_apply(ApeFilters *filters, unsigned channel, int32_t *data, unsigned count,
                       bool interim)
{
    unsigned fset = filters->compression / 1000 - 1;
    for (unsigned level = 0; level < 3 && orders[fset][level]; level++) {
        unsigned order = orders[fset][level], shift = frac[fset][level];
        ApeFilterState *f = &filters->levels[level][channel];
        for (unsigned i = 0; i < count; i++) {
            uint32_t dot = 0;
            int sign = sign32(data[i]);
            for (unsigned j = 0; j < order; j++) {
                dot += (uint32_t)((int32_t)f->coeff[j] * f->delay[(int)j - (int)order]);
                f->coeff[j] =
                    s16((uint16_t)((int32_t)f->coeff[j] + sign * f->adapt[(int)j - (int)order]));
            }
            int32_t d = s32(dot);
            int32_t rounded = interim ? (int32_t)(((int64_t)d + (1u << (shift - 1))) >> shift)
                                      : s32(dot + (1u << (shift - 1))) >> shift;
            int32_t res = s32((uint32_t)rounded + (uint32_t)data[i]);
            data[i] = res;
            *f->delay++ = res > INT16_MAX ? INT16_MAX : res < INT16_MIN ? INT16_MIN : (int16_t)res;
            int32_t absres = res < 0 ? s32(0u - (uint32_t)res) : res;
            int32_t high = s32((uint32_t)f->avg * 3);
            int32_t mid = s32((uint32_t)f->avg * 4) / 3;
            *f->adapt = absres > high  ? (int16_t)(((res >> 25) & 64) - 32)
                        : absres > mid ? (int16_t)(((res >> 26) & 32) - 16)
                        : absres > 0   ? (int16_t)(((res >> 27) & 16) - 8)
                                       : 0;
            f->avg =
                s32((uint32_t)f->avg + (uint32_t)(s32((uint32_t)absres - (uint32_t)f->avg) / 16));
            f->adapt[-1] >>= 1;
            f->adapt[-2] >>= 1;
            f->adapt[-8] >>= 1;
            f->adapt++;
            if (f->delay == f->hist + HIST + 2 * order) {
                memmove(f->hist, f->delay - 2 * order, 2 * order * sizeof(int16_t));
                f->delay = f->hist + 2 * order;
                f->adapt = f->hist + order;
            }
        }
    }
}
