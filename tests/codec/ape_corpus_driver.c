#include "codec/ape_file.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

struct Input {
    FILE *file;
    uint32_t size;
    uint32_t fragment;
    uint64_t fail_after;
    uint64_t bytes;
    uint64_t calls;
    size_t largest_request;
};

static size_t read_input(void *context, uint32_t offset, uint8_t *data, size_t length)
{
    struct Input *input = context;
    input->calls++;
    if (length > input->largest_request) {
        input->largest_request = length;
    }
    if (offset > input->size || input->bytes >= input->fail_after) {
        return 0;
    }
    if (length > input->size - offset) {
        length = input->size - offset;
    }
    if (length > input->fragment) {
        length = input->fragment;
    }
    if (length > input->fail_after - input->bytes) {
        length = (size_t)(input->fail_after - input->bytes);
    }
    if (fseek(input->file, (long)offset, SEEK_SET) != 0) {
        return 0;
    }
    size_t got = fread(data, 1, length, input->file);
    input->bytes += got;
    return got;
}

static bool number(const char *text, uint64_t *value, char **end)
{
    if (*text < '0' || *text > '9') {
        return false;
    }
    errno = 0;
    *value = strtoull(text, end, 10);
    return errno == 0;
}

static bool write_pcm(FILE *out, const int32_t *left, const int32_t *right, uint32_t start,
                      uint32_t count, ApeConfig config)
{
    uint8_t bytes[APE_CHUNK * 2 * 4];
    size_t used = 0;
    for (uint32_t sample = start; sample < start + count; sample++) {
        for (uint32_t channel = 0; channel < config.channels; channel++) {
            int32_t raw = channel == 0 ? left[sample] : right[sample];
            uint32_t normalized = (uint32_t)raw << (32 - config.bits);
            for (unsigned byte = 0; byte < 4; byte++) {
                bytes[used++] = (uint8_t)(normalized >> (byte * 8));
            }
        }
    }
    return fwrite(bytes, 1, used, out) == used;
}

static bool decode_range(ApeDecoder *decoder, ApeFile *file, FILE *output, uint64_t start,
                         uint64_t count, uint64_t *written)
{
    if (start > file->samples) {
        return false;
    }
    if (count > file->samples - start) {
        count = file->samples - start;
    }
    if (count == 0) {
        return true;
    }
    uint64_t end = start + count;
    uint32_t index = (uint32_t)(start / file->blocks);
    for (; index < file->frames; index++) {
        ApeFrame frame;
        if (!ape_file_frame(file, index, &frame) ||
            !ape_frame(decoder, frame.offset, frame.bytes, frame.skip, frame.samples)) {
            return false;
        }
        uint64_t frame_start = (uint64_t)index * file->blocks;
        uint32_t decoded = 0;
        const int32_t *left;
        const int32_t *right;
        int got;
        while ((got = ape_decode(decoder, &left, &right)) > 0) {
            if ((uint32_t)got > APE_CHUNK || (uint32_t)got > frame.samples - decoded) {
                return false;
            }
            uint64_t begin = frame_start + decoded;
            uint64_t stop = begin + (uint32_t)got;
            uint64_t first = begin > start ? begin : start;
            uint64_t last = stop < end ? stop : end;
            if (first < last) {
                uint32_t skip = (uint32_t)(first - begin);
                uint32_t take = (uint32_t)(last - first);
                if (!write_pcm(output, left, right, skip, take, file->config)) {
                    return false;
                }
                *written += take;
            }
            decoded += (uint32_t)got;
        }
        if (got < 0 || decoded != frame.samples) {
            return false;
        }
        if (frame_start + frame.samples >= end) {
            return true;
        }
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 7) {
        fprintf(stderr,
                "usage: %s INPUT.ape OUTPUT.s32le [starts] [count] [fragment] [fail_after]\n",
                argv[0]);
        return 2;
    }
    uint64_t starts[64] = {0};
    size_t start_count = 1;
    uint64_t count = UINT64_MAX;
    uint64_t fragment = UINT32_MAX;
    uint64_t fail_after = UINT64_MAX;
    char *end;
    if (argc > 3) {
        const char *position = argv[3];
        start_count = 0;
        for (;;) {
            if (start_count == 64 || !number(position, &starts[start_count++], &end)) {
                return 2;
            }
            if (*end == '\0') {
                break;
            }
            if (*end != ',') {
                return 2;
            }
            position = end + 1;
        }
    }
    if ((argc > 4 && (!number(argv[4], &count, &end) || *end != '\0')) ||
        (argc > 5 && (!number(argv[5], &fragment, &end) || *end != '\0' || fragment == 0 ||
                      fragment > UINT32_MAX)) ||
        (argc > 6 && (!number(argv[6], &fail_after, &end) || *end != '\0'))) {
        return 2;
    }
    FILE *input = fopen(argv[1], "rb");
    if (input == NULL || fseek(input, 0, SEEK_END) != 0) {
        if (input != NULL) {
            fclose(input);
        }
        return 2;
    }
    long size = ftell(input);
    if (size < 0 || (uint64_t)size > UINT32_MAX) {
        fclose(input);
        return 2;
    }
    struct Input source = {.file = input,
                           .size = (uint32_t)size,
                           .fragment = (uint32_t)fragment,
                           .fail_after = UINT64_MAX};
    ApeFile file;
    ApeDecoder decoder;
    ApeInput input_api = {.read = read_input, .context = &source};
    if (!ape_file_open(&file, input_api, source.size) ||
        !ape_open(&decoder, file.config, input_api)) {
        fprintf(stderr, "invalid or unsupported APE header\n");
        fclose(input);
        return 1;
    }
    FILE *output = fopen(argv[2], "wb");
    if (output == NULL) {
        fclose(input);
        return 2;
    }
    source.bytes = 0;
    source.calls = 0;
    source.largest_request = 0;
    source.fail_after = fail_after;
    uint64_t written = 0;
    clock_t begin = clock();
    bool ok = true;
    for (size_t index = 0; index < start_count && ok; index++) {
        ok = decode_range(&decoder, &file, output, starts[index], count, &written);
    }
    double seconds = (double)(clock() - begin) / CLOCKS_PER_SEC;
    if (fclose(output) != 0) {
        ok = false;
    }
    fclose(input);
    fprintf(stderr,
            "{\"ok\":%s,\"samples\":%" PRIu64 ",\"workspace\":%" PRIu32 ",\"input_cache\":%" PRIu32
            ",\"read_bytes\":%" PRIu64 ",\"read_calls\":%" PRIu64
            ",\"max_request\":%zu,\"host_cpu_seconds\":%.6f}\n",
            ok ? "true" : "false", written, (uint32_t)sizeof(decoder),
            (uint32_t)sizeof(decoder.cache), source.bytes, source.calls, source.largest_request,
            seconds);
    return ok ? 0 : 1;
}
