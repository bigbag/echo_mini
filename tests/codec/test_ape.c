#include "codec/ape_file.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned char *data;
    size_t size;
    unsigned reads, cancel_after;
    unsigned polls, cancel_poll;
    bool fail_read;
} Source;

static size_t read_at(void *context, uint32_t offset, uint8_t *out, size_t size)
{
    Source *source = context;
    source->reads++;
    if (source->fail_read || offset >= source->size) {
        return 0;
    }
    if (size > source->size - offset) {
        size = source->size - offset;
    }
    if (size > 31) {
        size = 31;
    }
    memcpy(out, source->data + offset, size);
    return size;
}

static bool cancelled(void *context)
{
    Source *source = context;
    source->polls++;
    if (source->cancel_poll && source->polls >= source->cancel_poll) {
        return true;
    }
    return source->cancel_after && source->reads >= source->cancel_after;
}

typedef struct {
    ApeFilters filters;
    unsigned starts, calls;
    bool fail, fail_apply;
} Hook;
static bool start(void *context, uint16_t compression)
{
    Hook *hook = context;
    hook->starts++;
    ape_filters_init(&hook->filters, compression);
    return !hook->fail;
}
static bool apply(void *context, unsigned channel, int32_t *samples, unsigned count)
{
    Hook *hook = context;
    assert(count <= 256);
    hook->calls++;
    if (hook->fail_apply) {
        return false;
    }
    ape_filters_apply(&hook->filters, channel, samples, count, false);
    return true;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *f = fopen(argv[1], "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    long length = ftell(f);
    assert(length > 0 && !fseek(f, 0, SEEK_SET));
    Source source = {.size = (size_t)length};
    source.data = malloc(source.size);
    assert(source.data && fread(source.data, 1, source.size, f) == source.size);
    fclose(f);
    ApeInput input = {read_at, cancelled, &source};
    ApeFile file;
    ApeFrame frame;
    assert(ape_file_open(&file, input, (uint32_t)source.size));
    assert(ape_file_frame(&file, 0, &frame));
    ApeDecoder a, b;
    assert(ape_open(&a, file.config, input) && ape_open(&b, file.config, input));
    Hook hook = {0};
    ape_set_filter_hook(&a, (ApeFilterHook){start, apply, &hook});
    assert(ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(ape_frame(&b, frame.offset, frame.bytes, frame.skip, frame.samples));
    const int32_t *al, *ar, *bl, *br;
    int n, m;
    do {
        n = ape_decode(&a, &al, &ar);
        m = ape_decode(&b, &bl, &br);
        assert(n == m && n >= 0);
        if (n) {
            assert(!memcmp(al, bl, (size_t)n * sizeof(*al)));
            if (ar) {
                assert(br && !memcmp(ar, br, (size_t)n * sizeof(*ar)));
            }
        }
    } while (n);
    assert(hook.starts && hook.calls);
    hook.fail = true;
    unsigned starts = hook.starts;
    assert(!ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(hook.starts == starts + 1);
    hook.fail = false;
    hook.fail_apply = true;
    starts = hook.starts;
    assert(!ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(hook.starts == starts + 1);
    hook.fail_apply = false;
    source.fail_read = true;
    starts = hook.starts;
    assert(!ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(hook.starts == starts);
    source.fail_read = false;
    source.cancel_after = source.reads + 1;
    starts = hook.starts;
    assert(!ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(hook.starts == starts);
    free(source.data);
    f = fopen(argv[2], "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    length = ftell(f);
    assert(length > 0 && !fseek(f, 0, SEEK_SET));
    source = (Source){.size = (size_t)length};
    source.data = malloc(source.size);
    assert(source.data && fread(source.data, 1, source.size, f) == source.size);
    fclose(f);
    assert(ape_file_open(&file, input, (uint32_t)source.size));
    assert(file.frames >= 2);
    assert(ape_open(&a, file.config, input));
    hook = (Hook){0};
    ape_set_filter_hook(&a, (ApeFilterHook){start, apply, &hook});
    assert(ape_file_frame(&file, 0, &frame));
    assert(ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    while ((n = ape_decode(&a, &al, &ar)) > 0) {
    }
    assert(n == 0 && hook.starts == 2);
    assert(ape_file_frame(&file, 1, &frame));
    assert(ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    while ((n = ape_decode(&a, &al, &ar)) > 0) {
    }
    assert(n == 0 && hook.starts == 3);
    assert(ape_frame(&a, frame.offset, frame.bytes, frame.skip, frame.samples));
    assert(a.mode == 1);
    unsigned reads = source.reads;
    source.cancel_poll = source.polls + 3;
    assert(ape_decode(&a, &al, &ar) == -1);
    assert(source.reads == reads && a.mode == 1);
    free(source.data);
    return 0;
}
