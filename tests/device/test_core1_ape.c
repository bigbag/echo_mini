#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "codec/ape_file.h"
#include "core/hash.h"
#include "device/core1_ape.h"

static StreamControl control;
static Core1InputControl input_control;
static int32_t pcm[STREAM_SAMPLE_WORDS];
static uint8_t window[16384];
static ApeDecoder decoder;
static Core1Ape ape;
static Core1InputReader reader;
static Core1Source source;
static Core1Stream stream;
static AudioSource audio;
static uint8_t *file_bytes;
static uint32_t file_size;
static bool file_open;
static bool corrupt_crc;
static bool backend_live;
static bool backend_safe;
static unsigned waits;
static unsigned cancel_wait;

static bool read_file(void *context, uint32_t offset, void *out, uint32_t length)
{
    (void)context;
    if (!file_open || offset > file_size || length > file_size - offset) {
        return false;
    }
    memcpy(out, file_bytes + offset, length);
    return true;
}

static size_t read_bytes(void *context, uint32_t offset, uint8_t *out, size_t length)
{
    return length <= UINT32_MAX && read_file(context, offset, out, (uint32_t)length) ? length : 0;
}

static bool open_file(void *context, const char *name, FlacInput *input)
{
    (void)context;
    char path[512];
    snprintf(path, sizeof path, "%s/ape/%s.ape", ECHO_FIXTURE_DIR, name);
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    free(file_bytes);
    file_bytes = size > 0 ? malloc((size_t)size) : NULL;
    bool ok = file_bytes != NULL && fread(file_bytes, 1, (size_t)size, file) == (size_t)size;
    fclose(file);
    file_size = ok ? (uint32_t)size : 0;
    file_open = ok;
    if (ok && corrupt_crc) {
        ApeFile parsed;
        ok = ape_file_open(&parsed, (ApeInput){read_bytes, NULL, NULL}, file_size);
        if (ok) {
            file_bytes[parsed.audio_start] ^= 1;
        }
    }
    *input = (FlacInput){read_file, NULL, file_size};
    return ok;
}

static void close_file(void *context)
{
    (void)context;
    CHECK(!backend_live);
    CHECK_EQUAL(control.stop_request, control.stop_ack);
    file_open = false;
}

static bool stop_backend(void *context)
{
    (void)context;
    if (backend_safe) {
        backend_live = false;
    }
    return backend_safe;
}

static void quiesce(void)
{
    control.stop_request++;
    for (unsigned attempt = 0; attempt < 4 && control.stop_ack != control.stop_request; attempt++) {
        core1_stream_step(&stream);
    }
    CHECK_EQUAL(control.stop_request, control.stop_ack);
}

static void fill_input(void *context)
{
    (void)context;
    if (++waits > 4096) {
        input_control.error = 1;
        return;
    }
    if (waits == cancel_wait) {
        core1_input_writer_close(&source.read_at);
        control.generation = 0;
        control.stop_request++;
        return;
    }
    core1_source_fill(&source);
}

static void setup(void)
{
    memset(&control, 0, sizeof control);
    memset(&input_control, 0, sizeof input_control);
    backend_live = false;
    backend_safe = true;
    corrupt_crc = false;
    waits = cancel_wait = 0;
    StreamRegion region = {&control, pcm, window, sizeof window};
    core1_source_init(&source, region, (FlacFileOpener){open_file, close_file, NULL}, NULL, 4096);
    core1_source_set_read_at(&source, &input_control, quiesce);
    core1_input_reader_init(&reader, &input_control, window, sizeof window, fill_input, NULL);
    Core1Decoder implementation = core1_ape_decoder(&ape, &decoder, &reader, (ApeFilterHook){0});
    implementation.stop = stop_backend;
    core1_stream_init(&stream, region, (Core1Decoder){0});
    core1_stream_set_decoder(&stream, STREAM_CODEC_APE, implementation);
    audio = core1_source_ape_interface(&source);
}

static AudioFrameResult next(AudioFrame *frame)
{
    for (unsigned attempt = 0; attempt < 1000; attempt++) {
        AudioFrameResult result = audio.next(audio.context, frame);
        if (result != AUDIO_FRAME_WAIT) {
            return result;
        }
        core1_stream_step(&stream);
    }
    return AUDIO_FRAME_WAIT;
}

static void play(const char *name, uint32_t start_ms, uint32_t count, uint32_t expected_hash)
{
    AudioTrackInfo info;
    CHECK(audio.open(audio.context, name, start_ms, &info));
    CHECK_EQUAL(AUDIO_CODEC_APE, info.codec);
    uint32_t first = start_ms * info.stream.sample_rate / 1000;
    uint32_t produced = 0;
    uint32_t hash = HASH_START;
    AudioFrame frame;
    AudioFrameResult result;
    while ((result = next(&frame)) == AUDIO_FRAME_READY) {
        CHECK_EQUAL(first + produced, frame.first_sample);
        CHECK_EQUAL(info.stream.bits_per_sample, frame.bits);
        for (uint32_t index = 0; index < frame.samples; index++) {
            const int32_t *planes[] = {frame.left, frame.right};
            for (unsigned channel = 0; channel < info.stream.channels; channel++) {
                uint32_t word = (uint32_t)planes[channel][index] << (32u - frame.bits);
                hash = hash_update(hash, &word, sizeof word);
            }
        }
        produced += frame.samples;
        audio.release(audio.context);
    }
    CHECK_EQUAL(AUDIO_FRAME_END, result);
    CHECK_EQUAL(count, produced);
    CHECK_EQUAL(expected_hash, hash);
    audio.close(audio.context);
    CHECK(!file_open);
}

static void plays_pcm_and_exact_seek_suffixes(void)
{
    setup();
    play("matrix_16bit_2ch_2000", 0, 4096, 1652235178u);
    play("matrix_16bit_2ch_2000", 20, 3214, 1095439904u);
    play("matrix_24bit_2ch_2000", 0, 4096, 4250407939u);
    play("matrix_24bit_2ch_2000", 20, 3214, 1063928014u);
    play("matrix_8bit_1ch_2000", 0, 4096, 208471430u);
    play("interim_24bit_2ch_noise_2000", 20, 7310, 388856404u);
}

static void crosses_input_windows_and_frame_boundaries(void)
{
    setup();
    play("large_packet", 0, 40000, 3350383066u);
    play("large_packet", 700, 9130, 3711452549u);
    play("frame_boundary", 1600, 3440, 681067925u);
    play("interim_boundary_24bit_2ch", 0, 74000, 1964912210u);
    play("interim_boundary_24bit_2ch", 1600, 3440, 540363346u);
}

static void rejects_crc_before_publishing_pcm(void)
{
    setup();
    corrupt_crc = true;
    AudioTrackInfo info;
    CHECK(audio.open(audio.context, "matrix_24bit_2ch_2000", 0, &info));
    AudioFrame frame;
    CHECK_EQUAL(AUDIO_FRAME_ERROR, next(&frame));
    audio.close(audio.context);
}

static void closes_before_start_and_reopens_with_stale_slots(void)
{
    setup();
    AudioTrackInfo info;
    CHECK(audio.open(audio.context, "matrix_24bit_2ch_2000", 0, &info));
    audio.close(audio.context);
    CHECK(!file_open);
    CHECK(audio.open(audio.context, "matrix_24bit_2ch_2000", 0, &info));
    AudioFrame frame;
    CHECK_EQUAL(AUDIO_FRAME_READY, next(&frame));
    backend_live = true;
    audio.close(audio.context);
    CHECK(!backend_live);
    play("matrix_8bit_1ch_2000", 20, 3214, 1804346195u);
}

static void cancellation_during_refill_does_not_publish_pcm(void)
{
    setup();
    AudioTrackInfo info;
    CHECK(audio.open(audio.context, "matrix_24bit_2ch_2000", 0, &info));
    cancel_wait = 2;
    for (unsigned attempt = 0; attempt < 8 && control.stop_ack == 0; attempt++) {
        core1_stream_step(&stream);
    }
    CHECK_EQUAL(1u, control.stop_ack);
    CHECK_EQUAL(STREAM_SLOT_EMPTY, control.slots[0].state);
    CHECK_EQUAL(STREAM_SLOT_EMPTY, control.slots[1].state);
    audio.close(audio.context);
    play("matrix_16bit_2ch_2000", 0, 4096, 1652235178u);
}

static void unsafe_close_never_acknowledges_memory_reuse(void)
{
    setup();
    stream.decoder = (Core1Decoder){.stop = stop_backend};
    backend_live = true;
    backend_safe = false;
    control.stop_request = 1;
    core1_stream_step(&stream);
    CHECK_EQUAL(0u, control.stop_ack);
    CHECK(backend_live);
    backend_safe = true;
    core1_stream_step(&stream);
    CHECK_EQUAL(0u, control.stop_ack);
    CHECK(backend_live);
    backend_live = false;
}

int main(void)
{
    const TestCase cases[] = {
        TEST_CASE(plays_pcm_and_exact_seek_suffixes),
        TEST_CASE(crosses_input_windows_and_frame_boundaries),
        TEST_CASE(rejects_crc_before_publishing_pcm),
        TEST_CASE(closes_before_start_and_reopens_with_stale_slots),
        TEST_CASE(cancellation_during_refill_does_not_publish_pcm),
        TEST_CASE(unsafe_close_never_acknowledges_memory_reuse),
    };
    int result = test_run_all(cases, TEST_CASE_COUNT(cases));
    free(file_bytes);
    return result;
}
