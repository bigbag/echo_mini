#include "codec/ape_file.h"

#include <time.h>

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    uint32_t size, frame_offset, phase, within_phase, failed_reads;
    unsigned fail_phase, fail_call;
    bool track, cancelled;
} Input;

static size_t read_input(void *context, uint32_t offset, uint8_t *target, size_t count)
{
    Input *input = context;
    assert(!input->cancelled);
    if (input->track) {
        if (offset == input->frame_offset) {
            input->phase++;
            input->within_phase = 0;
        }
        input->within_phase++;
        if (input->phase == input->fail_phase && input->within_phase == input->fail_call) {
            input->failed_reads++;
            input->cancelled = true;
            return 0;
        }
    }
    if (offset >= input->size) {
        return 0;
    }
    if (count > input->size - offset) {
        count = input->size - offset;
    }
    memcpy(target, input->data + offset, count);
    return count;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *source = fopen(argv[1], "rb");
    assert(source && fseek(source, 0, SEEK_END) == 0);
    long length = ftell(source);
    assert(length > 0 && (unsigned long)length <= UINT32_MAX);
    Input input = {.size = (uint32_t)length};
    input.data = malloc(input.size);
    assert(input.data && fseek(source, 0, SEEK_SET) == 0);
    assert(fread(input.data, 1, input.size, source) == input.size);
    fclose(source);
    ApeDecoder decoder;
    ApeInput api = {.read = read_input, .context = &input};
    ApeFile file;
    ApeFrame frame;
    assert(ape_file_open(&file, api, input.size));
    assert(ape_file_frame(&file, 0, &frame));
    input.frame_offset = frame.offset;
    unsigned phases = (unsigned)strtoul(argv[2], NULL, 10);
    assert(phases == 2 || phases == 3);
    for (unsigned phase = 1; phase <= phases; phase++) {
        for (unsigned call = 1; call <= 2; call++) {
            input.phase = input.within_phase = input.failed_reads = 0;
            input.cancelled = false;
            input.fail_phase = phase;
            input.fail_call = call;
            input.track = true;
            assert(ape_open(&decoder, file.config, api));
            int result = -1;
            if (ape_frame(&decoder, frame.offset, frame.bytes, frame.skip, frame.samples)) {
                const int32_t *left, *right;
                while ((result = ape_decode(&decoder, &left, &right)) > 0)
                    ;
            }
            assert(result == -1 && input.failed_reads == 1 && input.phase == phase);
        }
    }
    input.phase = input.within_phase = input.failed_reads = 0;
    input.cancelled = false;
    input.fail_phase = 0;
    assert(ape_open(&decoder, file.config, api));
    clock_t begin = clock();
    assert(ape_frame(&decoder, frame.offset, frame.bytes, frame.skip, frame.samples));
    const int32_t *left, *right;
    int count = ape_decode(&decoder, &left, &right);
    assert(count > 0);
    clock_t first = clock();
    unsigned samples = (unsigned)count;
    while ((count = ape_decode(&decoder, &left, &right)) > 0) {
        samples += (unsigned)count;
    }
    clock_t end = clock();
    assert(count == 0 && samples == frame.samples && input.phase == phases);
    printf("First PCM CPU: %.3f ms; full frame CPU: %.3f ms; samples: %u; passes: %u\n",
           (double)(first - begin) * 1000 / CLOCKS_PER_SEC,
           (double)(end - begin) * 1000 / CLOCKS_PER_SEC, samples, input.phase);
    free(input.data);
    printf("APE cancellation checks passed across %u passes\n", phases);
}
