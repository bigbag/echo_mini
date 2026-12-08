/*
 * Monkey's Audio decoder, adapted from FFmpeg apedec.c.
 * Copyright (c) 2007 Benjamin Zores <ben@geexbox.org>
 * Based upon libdemac by Dave Chapman.
 * Licensed under LGPL 2.1 or later; see COPYING.LGPLv2.1.
 */
#include "codec/ape.h"
#include "codec/ape_filters.h"
#include <limits.h>
#include <string.h>

enum {
    HIST = 512,
    PSIZE = 50,
    CACHE = 4096
};
static const uint16_t counts[22] = {0,     19578, 36160, 48417, 56323, 60899, 63265, 64435,
                                    64971, 65232, 65351, 65416, 65447, 65466, 65476, 65482,
                                    65485, 65488, 65490, 65491, 65492, 65493};
static const uint16_t diffs[21] = {19578, 16582, 12257, 7906, 4576, 2366, 1170, 536, 261, 119, 65,
                                   31,    19,    10,    6,    3,    3,    2,    1,   1,   1};

_Static_assert(sizeof(ApeDecoder) <= APE_WORKSPACE_LIMIT, "APE workspace exceeds limit");

static int32_t s32(uint32_t x)
{
    int32_t y;
    __builtin_memcpy(&y, &x, sizeof(y));
    return y;
}
static int64_t s64(uint64_t x)
{
    int64_t y;
    __builtin_memcpy(&y, &x, sizeof(y));
    return y;
}
static int sign32(int32_t x)
{
    return (x < 0) - (x > 0);
}
/* FFmpeg's APESIGN takes a 32-bit argument, including in the wide predictor. */
static int sign64(int64_t x)
{
    return sign32(s32((uint32_t)x));
}

static bool cancelled(ApeDecoder *w)
{
    if (w->input.cancelled && w->input.cancelled(w->input.context)) {
        w->error = 1;
    }
    return w->error != 0;
}

static uint8_t getbyte(ApeDecoder *w)
{
    if (w->error) {
        return 0;
    }
    if (w->cache_pos == w->cache_len) {
        uint32_t len = w->bytes - w->next;
        if (!len) {
            w->error = 1;
            return 0;
        }
        if (len > CACHE) {
            len = CACHE;
        }
        uint32_t got = 0;
        while (got < len) {
            if (cancelled(w)) {
                return 0;
            }
            size_t n = w->input.read(w->input.context, w->offset + w->next + got, w->cache + got,
                                     len - got);
            if (cancelled(w)) {
                return 0;
            }
            if (!n || n > len - got) {
                w->error = 1;
                return 0;
            }
            got += (uint32_t)n;
        }
        for (uint32_t i = 0; i < len; i += 4) {
            uint8_t a = w->cache[i], b = w->cache[i + 1];
            w->cache[i] = w->cache[i + 3];
            w->cache[i + 1] = w->cache[i + 2];
            w->cache[i + 2] = b;
            w->cache[i + 3] = a;
        }
        w->next += len;
        w->cache_pos = 0;
        w->cache_len = len;
    }
    return w->cache[w->cache_pos++];
}
static uint32_t getbe32(ApeDecoder *w)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        v = (v << 8) | getbyte(w);
    }
    return v;
}
static void normalize(ApeDecoder *w)
{
    while (!w->error && w->range <= 0x800000) {
        if (!w->range) {
            w->error = 1;
            return;
        }
        w->buffer = (w->buffer << 8) | getbyte(w);
        w->low = (w->low << 8) | ((w->buffer >> 1) & 255);
        w->range <<= 8;
    }
}
static uint32_t cumulative(ApeDecoder *w, uint32_t total)
{
    normalize(w);
    if (w->error || !total || !(w->help = w->range / total)) {
        w->error = 1;
        return 0;
    }
    uint32_t v = w->low / w->help;
    if (v >= total) {
        w->error = 1;
        return 0;
    }
    return v;
}
static void update(ApeDecoder *w, uint32_t freq, uint32_t lower)
{
    uint64_t lower_range = (uint64_t)w->help * lower;
    uint64_t width = (uint64_t)w->help * freq;
    if (w->error || !freq || lower_range > w->low || lower_range + width > w->range) {
        w->error = 1;
        return;
    }
    w->low -= (uint32_t)lower_range;
    w->range = (uint32_t)width;
    if (w->low >= w->range) {
        w->error = 1;
    }
}
static uint32_t bits(ApeDecoder *w, unsigned n)
{
    uint32_t v = cumulative(w, 1u << n);
    update(w, 1, v);
    return v;
}
static int32_t value(ApeDecoder *w, ApeRice *r)
{
    uint32_t pivot = r->sum >> 5;
    if (!pivot) {
        pivot = 1;
    }
    uint32_t cf = cumulative(w, 65536), over;
    if (cf > 65492) {
        over = cf - 65535 + 63;
        update(w, 1, cf);
    } else {
        unsigned sym = 0;
        while (sym < 21 && counts[sym + 1] <= cf) {
            sym++;
        }
        if (sym == 21) {
            w->error = 1;
            return 0;
        }
        over = sym;
        update(w, diffs[sym], counts[sym]);
    }
    if (over == 63) {
        over = bits(w, 16) << 16;
        over |= bits(w, 16);
    }
    uint32_t base;
    if (pivot < 65536) {
        base = cumulative(w, pivot);
        update(w, 1, base);
    } else {
        uint32_t hi = pivot, n = 0;
        while (hi > 65535) {
            hi >>= 1;
            n++;
        }
        hi = cumulative(w, hi + 1);
        update(w, 1, hi);
        uint32_t lo = cumulative(w, 1u << n);
        update(w, 1, lo);
        base = (hi << n) + lo;
    }
    uint32_t x = base + over * pivot;
    uint32_t limit = r->k ? 1u << (r->k + 4) : 0;
    r->sum += ((x + 1) / 2) - ((r->sum + 16) >> 5);
    if (r->sum < limit) {
        r->k--;
    } else if (r->k < 24 && r->sum >= (1u << (r->k + 5))) {
        r->k++;
    }
    return s32(((x >> 1) ^ ((x & 1) - 1)) + 1);
}
static void init_predictor(ApePredictor *p)
{
    static const int32_t init[4] = {360, 317, -109, 98};
    memset(p, 0, sizeof(*p));
    for (int ch = 0; ch < 2; ch++) {
        for (int j = 0; j < 4; j++) {
            p->ca[ch][j] = (uint64_t)(int64_t)init[j];
        }
    }
}
static void advance(ApePredictor *p)
{
    if (++p->pos == HIST) {
        memmove(p->history, p->history + HIST, PSIZE * sizeof(int64_t));
        p->pos = 0;
    }
}
static int32_t predict_stereo(ApePredictor *p, int32_t decoded, int ch, int da, int db, int aa,
                              int ab, int mode)
{
    int64_t *h = p->history + p->pos;
    h[da] = p->last[ch];
    h[aa] = sign64(h[da]);
    h[da - 1] = s32((uint32_t)h[da] - (uint32_t)h[da - 1]);
    h[aa - 1] = sign64(h[da - 1]);
    uint64_t pa = 0, pb = 0;
    for (int i = 0; i < 4; i++) {
        pa += (uint64_t)h[da - i] * p->ca[ch][i];
    }
    h[db] = s32((uint32_t)p->a[ch ^ 1] - (uint32_t)(s32((uint32_t)p->b[ch] * 31) >> 5));
    h[ab] = sign64(h[db]);
    h[db - 1] = s32((uint32_t)h[db] - (uint32_t)h[db - 1]);
    h[ab - 1] = sign64(h[db - 1]);
    p->b[ch] = p->a[ch ^ 1];
    for (int i = 0; i < 5; i++) {
        pb += (uint64_t)h[db - i] * p->cb[ch][i];
    }
    if (!mode) {
        int32_t a = s32((uint32_t)pa), b = s32((uint32_t)pb);
        p->last[ch] =
            s32((uint32_t)decoded + (uint32_t)(s32((uint32_t)a + (uint32_t)(b >> 1)) >> 10));
    } else {
        p->last[ch] = s32((uint32_t)decoded + (uint32_t)(s64(pa + (uint64_t)(s64(pb) >> 1)) >> 10));
    }
    p->a[ch] = s32((uint32_t)p->last[ch] + (uint32_t)(s32((uint32_t)p->a[ch] * 31) >> 5));
    int sign = sign32(decoded);
    for (int i = 0; i < 4; i++) {
        p->ca[ch][i] =
            (uint64_t)(int64_t)s32((uint32_t)p->ca[ch][i] + (uint32_t)(h[aa - i] * sign));
    }
    for (int i = 0; i < 5; i++) {
        p->cb[ch][i] =
            (uint64_t)(int64_t)s32((uint32_t)p->cb[ch][i] + (uint32_t)(h[ab - i] * sign));
    }
    return s32((uint32_t)p->a[ch]);
}
static void predict_mono(ApeDecoder *w, unsigned n)
{
    ApePredictor *p = &w->pred;
    int32_t current = s32((uint32_t)p->last[0]);
    for (unsigned i = 0; i < n; i++) {
        int64_t *h = p->history + p->pos;
        h[50] = current;
        h[49] = s32((uint32_t)h[50] - (uint32_t)h[49]);
        uint64_t a = 0;
        for (int j = 0; j < 4; j++) {
            a += (uint64_t)h[50 - j] * p->ca[0][j];
        }
        int32_t residual = w->pcm[0][i];
        current = s32((uint32_t)residual +
                      (uint32_t)(w->mode ? (s64(a) >> 10) : (s32((uint32_t)a) >> 10)));
        h[18] = sign64(h[50]);
        h[17] = sign64(h[49]);
        int sign = sign32(residual);
        for (int j = 0; j < 4; j++) {
            p->ca[0][j] =
                (uint64_t)(int64_t)s32((uint32_t)p->ca[0][j] + (uint32_t)(h[18 - j] * sign));
        }
        advance(p);
        p->a[0] = s32((uint32_t)current + (uint32_t)(s32((uint32_t)p->a[0] * 31) >> 5));
        w->pcm[0][i] = s32((uint32_t)p->a[0]);
    }
    p->last[0] = current;
}
static void predict_pair(ApeDecoder *w, unsigned n)
{
    ApePredictor *p = &w->pred;
    for (unsigned i = 0; i < n; i++) {
        int32_t a = predict_stereo(p, w->pcm[0][i], 0, 50, 42, 18, 10, w->mode);
        int32_t b = predict_stereo(p, w->pcm[1][i], 1, 34, 26, 14, 5, w->mode);
        w->pcm[0][i] = a;
        w->pcm[1][i] = b;
        advance(p);
    }
}
static void crc_byte(ApeDecoder *w, uint8_t b)
{
    static const uint32_t table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu, 0x76dc4190u, 0x6b6b51f4u,
        0x4db26158u, 0x5005713cu, 0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu,
    };
    uint32_t crc = w->crc ^ b;
    crc = (crc >> 4) ^ table[crc & 15u];
    w->crc = (crc >> 4) ^ table[crc & 15u];
}
bool ape_open(ApeDecoder *w, ApeConfig config, ApeInput input)
{
    memset(w, 0, sizeof(*w));
    if (!input.read || config.version != 3990 || config.compression < 1000 ||
        config.compression > 5000 || config.compression % 1000 ||
        (config.bits != 8 && config.bits != 16 && config.bits != 24) ||
        (config.channels != 1 && config.channels != 2)) {
        return false;
    }
    w->cfg = config;
    w->input = input;
    w->opened = 1;
    w->mode = 0;
    return true;
}
void ape_set_filter_hook(ApeDecoder *w, ApeFilterHook hook)
{
    w->hook = hook;
}

static bool start_frame(ApeDecoder *w, uint32_t offset, uint32_t bytes, uint32_t skip,
                        uint32_t samples)
{
    w->error = 0;
    w->crc_mismatch = 0;
    w->active = 0;
    w->offset = offset;
    w->bytes = bytes;
    w->next = w->cache_pos = w->cache_len = 0;
    w->remaining = samples;
    while (skip--) {
        (void)getbyte(w);
    }
    w->expected = getbe32(w);
    w->flags = 0;
    if (w->expected & 0x80000000u) {
        w->expected &= 0x7fffffffu;
        w->flags = getbe32(w);
    }
    (void)getbyte(w);
    w->buffer = getbyte(w);
    w->low = w->buffer >> 1;
    w->range = 128;
    w->crc = UINT32_MAX;
    w->rice[0] = w->rice[1] = (ApeRice){10, 16384};
    init_predictor(&w->pred);
    ape_filters_init(&w->filters, w->cfg.compression);
    if (!w->error && !w->mode && w->cfg.compression != 1000 && w->hook.start &&
        !w->hook.start(w->hook.context, w->cfg.compression)) {
        w->error = 1;
    }
    if (w->error) {
        return false;
    }
    w->active = 1;
    return true;
}
bool ape_frame(ApeDecoder *w, uint32_t offset, uint32_t bytes, uint32_t skip, uint32_t samples)
{
    if (!w->opened) {
        return false;
    }
    w->error = 0;
    w->active = 0;
    if (!bytes || (bytes & 3) || offset > UINT32_MAX - bytes || skip > 3 || skip >= bytes ||
        !samples || samples > INT_MAX / 8 - 8) {
        w->error = 1;
        return false;
    }
    w->mode = 0;
    if (w->cfg.bits == 24) {
        for (;;) {
            if (!start_frame(w, offset, bytes, skip, samples)) {
                return false;
            }
            const int32_t *left, *right;
            while (ape_decode(w, &left, &right) > 0) {
            }
            if (!w->error) {
                break;
            }
            if (!w->crc_mismatch || w->mode) {
                return false;
            }
            w->mode = 1;
        }
    }
    return start_frame(w, offset, bytes, skip, samples);
}
int ape_decode(ApeDecoder *w, const int32_t **left, const int32_t **right)
{
    if (w->error || !w->opened || !w->active || !left || !right) {
        return -1;
    }
    if (cancelled(w)) {
        return -1;
    }
    if (!w->remaining) {
        return 0;
    }
    unsigned n = w->remaining < APE_CHUNK ? w->remaining : APE_CHUNK;
    int mono = w->cfg.channels == 1 || (w->flags & 4);
    int silence = mono ? !!(w->flags & 3) : (w->flags & 3) == 3;
    if (silence) {
        memset(w->pcm, 0, sizeof(w->pcm));
    } else {
        for (unsigned i = 0; i < n; i++) {
            w->pcm[0][i] = value(w, &w->rice[0]);
            if (!mono) {
                w->pcm[1][i] = value(w, &w->rice[1]);
            }
            if (w->error) {
                return -1;
            }
        }
        for (unsigned ch = 0; ch < (mono ? 1u : 2u); ch++) {
            bool hardware = !w->mode && w->cfg.compression != 1000 && w->hook.apply;
            unsigned chunk = hardware ? 256 : 64;
            for (unsigned i = 0; i < n; i += chunk) {
                unsigned count = n - i < chunk ? n - i : chunk;
                if (cancelled(w)) {
                    return -1;
                }
                if (hardware) {
                    if (!w->hook.apply(w->hook.context, ch, w->pcm[ch] + i, count)) {
                        w->error = 1;
                        return -1;
                    }
                } else {
                    ape_filters_apply(&w->filters, ch, w->pcm[ch] + i, count, w->mode != 0);
                }
                if (cancelled(w)) {
                    return -1;
                }
            }
        }
        if (mono) {
            predict_mono(w, n);
            if (w->cfg.channels == 2) {
                memcpy(w->pcm[1], w->pcm[0], n * sizeof(int32_t));
            }
        } else {
            predict_pair(w, n);
            for (unsigned i = 0; i < n; i++) {
                int32_t a = w->pcm[0][i];
                w->pcm[0][i] = s32((uint32_t)w->pcm[1][i] - (uint32_t)(a / 2));
                w->pcm[1][i] = s32((uint32_t)w->pcm[0][i] + (uint32_t)a);
            }
        }
    }
    for (unsigned i = 0; i < n; i++) {
        for (unsigned ch = 0; ch < w->cfg.channels; ch++) {
            unsigned bits_per_sample = w->cfg.bits;
            uint32_t mask = (1u << bits_per_sample) - 1;
            uint32_t x = (uint32_t)w->pcm[ch][i] & mask;
            w->pcm[ch][i] =
                s32((x ^ (1u << (bits_per_sample - 1))) - (1u << (bits_per_sample - 1)));
            if (bits_per_sample == 8) {
                x += 128;
            }
            for (unsigned j = 0; j < w->cfg.bits / 8; j++) {
                crc_byte(w, (uint8_t)(x >> (8 * j)));
            }
        }
    }
    w->remaining -= n;
    if (!w->remaining && ((~w->crc >> 1) != w->expected)) {
        w->error = 1;
        w->crc_mismatch = 1;
        return -1;
    }
    *left = w->pcm[0];
    *right = w->cfg.channels == 2 ? w->pcm[1] : NULL;
    return (int)n;
}
