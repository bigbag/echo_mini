#include "device/core1_ape.h"

static void start_ape(void *context, FlacInput input, FlacInfo info, uint32_t first_sample,
                      const bool *starved)
{
    (void)info;
    (void)starved;
    Core1Ape *ape = context;
    Core1InputReader *reader = ape->reader;
    core1_input_reader_init(reader, reader->control, reader->window, reader->capacity, reader->wait,
                            reader->wait_context);
    ApeInput source = {core1_input_read, core1_input_cancelled, reader};
    ape->active = false;
    ape->failed = !ape_file_open(&ape->file, source, input.size) ||
                  ape->file.samples > UINT32_MAX ||
                  !ape_open(ape->decoder, ape->file.config, source);
    if (ape->failed) {
        return;
    }
    ape_set_filter_hook(ape->decoder, ape->filter);
    ape->first_sample = first_sample;
    ape->frame_index =
        first_sample < ape->file.samples ? first_sample / ape->file.blocks : ape->file.frames;
}

static Core1DecodeResult decode_ape(void *context, Core1Block *block)
{
    Core1Ape *ape = context;
    if (ape->failed) {
        return CORE1_FAILED;
    }
    for (;;) {
        if (!ape->active) {
            if (ape->frame_index >= ape->file.frames) {
                return CORE1_FINISHED;
            }
            ApeFrame frame;
            if (!ape_file_frame(&ape->file, ape->frame_index, &frame) ||
                !ape_frame(ape->decoder, frame.offset, frame.bytes, frame.skip, frame.samples)) {
                ape->failed = true;
                return CORE1_FAILED;
            }
            ape->position = ape->frame_index * ape->file.blocks;
            ape->active = true;
        }
        const int32_t *left;
        const int32_t *right;
        int count = ape_decode(ape->decoder, &left, &right);
        if (count < 0) {
            ape->failed = true;
            return CORE1_FAILED;
        }
        if (count == 0) {
            ape->frame_index++;
            ape->active = false;
            continue;
        }
        uint32_t samples = (uint32_t)count;
        uint32_t skip = ape->first_sample > ape->position ? ape->first_sample - ape->position : 0;
        skip = skip < samples ? skip : samples;
        uint32_t first = ape->position + skip;
        ape->position += samples;
        if (skip == samples) {
            continue;
        }
        *block = (Core1Block){.channels = {left + skip, right != NULL ? right + skip : NULL},
                              .first_sample = first,
                              .samples = samples - skip};
        return CORE1_DECODED;
    }
}

Core1Decoder core1_ape_decoder(Core1Ape *ape, ApeDecoder *decoder, Core1InputReader *reader,
                               ApeFilterHook filter)
{
    *ape = (Core1Ape){.decoder = decoder, .reader = reader, .filter = filter};
    return (Core1Decoder){.start = start_ape, .decode = decode_ape, .context = ape};
}
