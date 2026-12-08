#include "library/cue_reader.h"

#include <limits.h>
#include <string.h>

static const uint16_t CP1252[32] = {0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                    0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd,
                                    0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                    0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178};

static bool byte_at(CueReader *r, uint32_t at, uint8_t *out)
{
    if (at >= r->size) {
        return false;
    }
    if (at < r->chunk_start || at - r->chunk_start >= r->chunk_length) {
        uint32_t n = r->size - at < CUE_CHUNK ? r->size - at : CUE_CHUNK;
        if (!r->source.read(r->source.context, at, r->chunk, n)) {
            r->failed = true;
            return false;
        }
        r->chunk_start = at;
        r->chunk_length = n;
    }
    *out = r->chunk[at - r->chunk_start];
    return true;
}

static unsigned utf8_length(uint8_t c)
{
    if (c < 0x80) {
        return 1;
    }
    if (c >= 0xc2 && c <= 0xdf) {
        return 2;
    }
    if (c >= 0xe0 && c <= 0xef) {
        return 3;
    }
    if (c >= 0xf0 && c <= 0xf4) {
        return 4;
    }
    return 0;
}

CueResult cue_reader_open(CueReader *r, ByteSource source, uint32_t size)
{
    *r = (CueReader){.source = source, .size = size};
    bool utf8 = true;
    unsigned remaining = 0;
    uint8_t lead = 0;
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < size; i++) {
        uint8_t b;
        if (!byte_at(r, i, &b)) {
            return CUE_IO_ERROR;
        }
        hash = (hash ^ b) * 16777619u;
        if (remaining) {
            bool valid = b >= 0x80 && b <= 0xbf;
            if (remaining == utf8_length(lead) - 1) {
                if (lead == 0xe0 && b < 0xa0) {
                    valid = false;
                }
                if (lead == 0xed && b >= 0xa0) {
                    valid = false;
                }
                if (lead == 0xf0 && b < 0x90) {
                    valid = false;
                }
                if (lead == 0xf4 && b >= 0x90) {
                    valid = false;
                }
            }
            if (!valid) {
                utf8 = false;
            }
            remaining--;
        } else {
            unsigned n = utf8_length(b);
            if (!n) {
                utf8 = false;
            } else {
                lead = b;
                remaining = n - 1;
            }
        }
    }
    if (remaining) {
        utf8 = false;
    }
    r->checksum = hash;
    uint8_t a = 0, b = 0, c = 0;
    byte_at(r, 0, &a);
    byte_at(r, 1, &b);
    byte_at(r, 2, &c);
    if (a == 0xff && b == 0xfe) {
        r->encoding = 2;
        r->offset = 2;
    } else if (a == 0xfe && b == 0xff) {
        r->encoding = 3;
        r->offset = 2;
    } else if (utf8) {
        r->encoding = 0;
        if (a == 0xef && b == 0xbb && c == 0xbf) {
            r->offset = 3;
        }
    } else {
        r->encoding = 1;
    }
    return r->failed ? CUE_IO_ERROR : CUE_TRACK;
}

static bool codepoint(CueReader *r, uint32_t *cp)
{
    uint8_t a, b;
    if (!byte_at(r, r->offset++, &a)) {
        return false;
    }
    if (r->encoding == 1) {
        *cp = a >= 0x80 && a < 0xa0 ? CP1252[a - 0x80] : a;
        return true;
    }
    if (r->encoding >= 2) {
        if (!byte_at(r, r->offset++, &b)) {
            return false;
        }
        uint32_t value = r->encoding == 2 ? a | (uint32_t)b << 8 : (uint32_t)a << 8 | b;
        if (value >= 0xd800 && value <= 0xdbff) {
            uint8_t x, y;
            if (!byte_at(r, r->offset++, &x) || !byte_at(r, r->offset++, &y)) {
                return false;
            }
            uint32_t low = r->encoding == 2 ? x | (uint32_t)y << 8 : (uint32_t)x << 8 | y;
            if (low < 0xdc00 || low > 0xdfff) {
                return false;
            }
            value = 0x10000 + ((value - 0xd800) << 10) + low - 0xdc00;
        } else if (value >= 0xdc00 && value <= 0xdfff) {
            return false;
        }
        *cp = value;
        return true;
    }
    unsigned n = utf8_length(a);
    if (!n) {
        return false;
    }
    uint32_t value = n == 1 ? a : a & (0x7fu >> n);
    while (--n) {
        if (!byte_at(r, r->offset++, &b)) {
            return false;
        }
        value = value << 6 | (b & 0x3f);
    }
    *cp = value;
    return true;
}

static int line(CueReader *r)
{
    if (r->offset >= r->size) {
        return 0;
    }
    uint32_t n = 0;
    while (r->offset < r->size) {
        uint32_t cp;
        if (!codepoint(r, &cp)) {
            return -1;
        }
        if (cp == '\n' || cp == '\r') {
            break;
        }
        unsigned bytes = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (n + bytes >= CUE_LINE || cp == 0) {
            return -1;
        }
        if (bytes == 1) {
            r->line[n++] = (char)cp;
        } else {
            static const uint8_t prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
            r->line[n++] = (char)(prefix[bytes] | (cp >> (6 * (bytes - 1))));
            for (unsigned i = bytes - 1; i > 0; i--) {
                r->line[n++] = (char)(0x80 | ((cp >> (6 * (i - 1))) & 63));
            }
        }
    }
    r->line[n] = 0;
    return 1;
}

static bool equal(const char *a, const char *b)
{
    while (*a && *b) {
        char c = *a++;
        if (c >= 'a' && c <= 'z') {
            c -= 'a' - 'A';
        }
        if (c != *b++) {
            return false;
        }
    }
    return *a == 0 && *b == 0;
}

static char *space(char *s)
{
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    return s;
}

static char *word(char **input)
{
    char *s = space(*input), *end = s;
    while (*end && *end != ' ' && *end != '\t') {
        end++;
    }
    if (*end) {
        *end++ = 0;
    }
    *input = end;
    return s;
}

static bool value(char *out, char *s)
{
    s = space(s);
    size_t n = 0;
    while (s[n]) {
        n++;
    }
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
        n--;
    }
    if (n && s[0] == '"') {
        if (n < 2 || s[n - 1] != '"') {
            return false;
        }
        s++;
        n -= 2;
    }
    if (n >= CUE_TEXT) {
        return false;
    }
    memcpy(out, s, n);
    out[n] = 0;
    return true;
}

static bool number(char **s, uint32_t *out)
{
    uint32_t n = 0;
    unsigned digits = 0;
    while (**s >= '0' && **s <= '9') {
        unsigned d = (unsigned)(*(*s)++ - '0');
        if (n > (UINT32_MAX - d) / 10) {
            return false;
        }
        n = n * 10 + d;
        digits++;
    }
    *out = n;
    return digits != 0;
}

static bool timestamp(char *s, uint32_t *frame)
{
    uint32_t m, sec, f;
    if (!number(&s, &m) || *s++ != ':') {
        return false;
    }
    char *seconds = s;
    if (!number(&s, &sec) || s - seconds != 2 || *s++ != ':') {
        return false;
    }
    char *frames = s;
    if (!number(&s, &f) || s - frames != 2 || *space(s) || sec >= 60 || f >= 75) {
        return false;
    }
    uint64_t total = ((uint64_t)m * 60 + sec) * 75 + f;
    if (total > UINT32_MAX) {
        return false;
    }
    *frame = (uint32_t)total;
    return true;
}

static CueResult raw_track(CueReader *r, CueTrack *out)
{
    while (r->offset < r->size) {
        uint32_t start = r->offset;
        if (line(r) < 0) {
            return r->failed ? CUE_IO_ERROR : CUE_INVALID;
        }
        char *rest = r->line, *cmd = word(&rest);
        if (!*cmd) {
            continue;
        }
        if ((equal(cmd, "FILE") || equal(cmd, "TRACK")) && r->active) {
            if (!r->indexed || (r->index00 && r->index00_frame > r->current.start)) {
                return CUE_INVALID;
            }
            *out = r->current;
            r->active = false;
            r->offset = start;
            return CUE_TRACK;
        }
        if (equal(cmd, "FILE")) {
            if (r->file_serial && !r->file_has_track) {
                return CUE_INVALID;
            }
            rest = space(rest);
            char *name = rest;
            if (*rest == '"') {
                name = ++rest;
                while (*rest && *rest != '"') {
                    rest++;
                }
                if (!*rest) {
                    return CUE_INVALID;
                }
                *rest++ = 0;
            } else {
                name = word(&rest);
            }
            char *type = word(&rest);
            size_t length = 0;
            while (name[length]) {
                length++;
            }
            if (!length || length >= CUE_TEXT || *space(rest) ||
                (!equal(type, "WAVE") && !equal(type, "MP3") && !equal(type, "AIFF"))) {
                return CUE_INVALID;
            }
            memcpy(r->file, name, length + 1);
            r->file_serial++;
            r->file_has_track = false;
        } else if (equal(cmd, "TRACK")) {
            char *n = word(&rest), *type = word(&rest), *p = n;
            uint32_t track;
            if (!r->file_serial || !number(&p, &track) || *p || track < 1 || track > 99 ||
                track <= r->previous_number || !equal(type, "AUDIO") || *space(rest)) {
                return CUE_INVALID;
            }
            r->current = (CueTrack){.number = (uint8_t)track, .file_serial = r->file_serial};
            memcpy(r->current.file, r->file, CUE_TEXT);
            memcpy(r->current.album, r->album, CUE_TEXT);
            memcpy(r->current.album_performer, r->performer, CUE_TEXT);
            memcpy(r->current.performer, r->performer, CUE_TEXT);
            memcpy(r->current.genre, r->genre, CUE_TEXT);
            memcpy(r->current.date, r->date, CUE_TEXT);
            memcpy(r->current.disc, r->disc, CUE_TEXT);
            r->previous_number = (uint8_t)track;
            r->active = true;
            r->indexed = false;
            r->index00 = false;
            r->file_has_track = true;
        } else if (equal(cmd, "INDEX")) {
            char *idx = word(&rest);
            uint32_t f;
            if (!r->active || !timestamp(space(rest), &f)) {
                return CUE_INVALID;
            }
            if (equal(idx, "01")) {
                if (r->indexed) {
                    return CUE_INVALID;
                }
                r->indexed = true;
                r->current.start = f;
            } else if (equal(idx, "00")) {
                if (r->index00) {
                    return CUE_INVALID;
                }
                r->index00 = true;
                r->index00_frame = f;
            } else {
                return CUE_INVALID;
            }
        } else if (equal(cmd, "TITLE")) {
            if (!value(r->active ? r->current.title : r->album, rest)) {
                return CUE_INVALID;
            }
        } else if (equal(cmd, "PERFORMER")) {
            if (!value(r->active ? r->current.performer : r->performer, rest)) {
                return CUE_INVALID;
            }
        } else if (equal(cmd, "REM")) {
            char *key = word(&rest), *target = NULL;
            if (equal(key, "GENRE")) {
                target = r->active ? r->current.genre : r->genre;
            } else if (equal(key, "DATE")) {
                target = r->active ? r->current.date : r->date;
            } else if (equal(key, "DISCNUMBER")) {
                target = r->active ? r->current.disc : r->disc;
            }
            if (target && !value(target, rest)) {
                return CUE_INVALID;
            }
        }
    }
    if (r->active) {
        if (!r->indexed || (r->index00 && r->index00_frame > r->current.start)) {
            return CUE_INVALID;
        }
        *out = r->current;
        r->active = false;
        return CUE_TRACK;
    }
    if (!r->previous_number || !r->file_has_track) {
        return CUE_INVALID;
    }
    return CUE_END;
}

CueResult cue_reader_next(CueReader *r, CueTrack *track)
{
    if (r->ended) {
        return CUE_END;
    }
    if (!r->have_pending) {
        CueResult result = raw_track(r, &r->pending);
        if (result != CUE_TRACK) {
            return result;
        }
        r->have_pending = true;
    }
    CueResult result = raw_track(r, &r->current);
    if (result != CUE_TRACK && result != CUE_END) {
        return result;
    }
    *track = r->pending;
    if (result == CUE_END) {
        r->have_pending = false;
        r->ended = true;
    } else {
        if (r->current.file_serial == track->file_serial) {
            if (r->current.start <= track->start ||
                (r->index00 && r->index00_frame < track->start)) {
                return CUE_INVALID;
            }
            track->end = r->current.start;
        }
        r->pending = r->current;
    }
    return CUE_TRACK;
}
