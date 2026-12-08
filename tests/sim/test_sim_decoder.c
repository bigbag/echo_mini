#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdlib.h>
#include <unistd.h>

#include "check.h"
#include "sim_decoder.h"

static const char HI_RES_PATH[] = ECHO_FIXTURE_DIR "/flac/lpc_24_96k_stereo.flac";
static const char MONO_PATH[] = ECHO_FIXTURE_DIR "/flac/fixed_16_mono.flac";

static void a_flac_reports_its_stream_and_average_bitrate(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, HI_RES_PATH));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_FLAC, format.codec);
    CHECK_EQUAL(96000, format.sample_rate);
    CHECK_EQUAL(24, format.bits_per_sample);
    CHECK_EQUAL(2, format.channels);
    CHECK_EQUAL(3917, format.bitrate_kbps);
    sim_decoder_close(&decoder);
}

static void a_mono_flac_reports_one_channel(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, MONO_PATH));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(44100, format.sample_rate);
    CHECK_EQUAL(16, format.bits_per_sample);
    CHECK_EQUAL(1, format.channels);
    sim_decoder_close(&decoder);
}

static void a_qoa_track_plays_and_seeks_like_the_reference_decoder(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/qoa/stereo_44k.qoa"));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_QOA, format.codec);
    CHECK_EQUAL(44100, format.sample_rate);
    CHECK_EQUAL(16, format.bits_per_sample);
    CHECK_EQUAL(2, format.channels);
    CHECK_EQUAL(12000, decoder.total_frames);
    CHECK_EQUAL(286, format.bitrate_kbps);
    FILE *file = fopen(ECHO_FIXTURE_DIR "/qoa/stereo_44k.pcm", "rb");
    static int16_t expected[12000][2];
    CHECK(file != NULL && fread(expected, sizeof expected, 1, file) == 1);
    if (file != NULL) {
        fclose(file);
    }
    static float frames[1000 * 2];
    uint64_t total = 0;
    bool same = true;
    uint64_t read = 0;
    while ((read = sim_decoder_read_stereo(&decoder, frames, 1000)) > 0) {
        for (uint64_t index = 0; index < read; index++) {
            same = same && frames[2 * index] * 32768.0f == (float)expected[total + index][0] &&
                   frames[2 * index + 1] * 32768.0f == (float)expected[total + index][1];
        }
        total += read;
    }
    CHECK(same);
    CHECK_EQUAL(12000, total);
    CHECK(sim_decoder_seek(&decoder, 7000));
    CHECK_EQUAL(1000, sim_decoder_read_stereo(&decoder, frames, 1000));
    CHECK(frames[0] * 32768.0f == (float)expected[7000][0]);
    CHECK(frames[1999] * 32768.0f == (float)expected[7999][1]);
    sim_decoder_close(&decoder);
}

static void a_mono_qoa_plays_on_both_sides(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/qoa/mono_22k.qoa"));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_QOA, format.codec);
    CHECK_EQUAL(22050, format.sample_rate);
    CHECK_EQUAL(1, format.channels);
    CHECK_EQUAL(777, decoder.total_frames);
    static float frames[1000 * 2];
    CHECK_EQUAL(777, sim_decoder_read_stereo(&decoder, frames, 1000));
    CHECK(frames[0] == frames[1]);
    sim_decoder_close(&decoder);
}

static void a_closed_decoder_has_no_format(void)
{
    SimDecoder decoder;
    CHECK(!sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/flac/missing.flac"));
    CHECK_EQUAL(HAL_AUDIO_CODEC_UNKNOWN, sim_decoder_format(&decoder).codec);
}

static void an_alac_track_plays_and_seeks_exactly(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/alac/stereo_16_44k.m4a"));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_ALAC, format.codec);
    CHECK_EQUAL(44100, format.sample_rate);
    CHECK_EQUAL(16, format.bits_per_sample);
    CHECK_EQUAL(2, format.channels);
    CHECK_EQUAL(10000, decoder.total_frames);
    FILE *file = fopen(ECHO_FIXTURE_DIR "/alac/stereo_16_44k.pcm", "rb");
    static int32_t expected[10000][2];
    CHECK(file != NULL && fread(expected, sizeof expected, 1, file) == 1);
    if (file != NULL) {
        fclose(file);
    }
    static float frames[1000 * 2];
    uint64_t total = 0;
    bool same = true;
    uint64_t read = 0;
    while ((read = sim_decoder_read_stereo(&decoder, frames, 1000)) > 0) {
        for (uint64_t index = 0; index < read; index++) {
            same = same && frames[2 * index] * 32768.0f == (float)expected[total + index][0] &&
                   frames[2 * index + 1] * 32768.0f == (float)expected[total + index][1];
        }
        total += read;
    }
    CHECK(same);
    CHECK_EQUAL(10000, total);
    CHECK(sim_decoder_seek(&decoder, 6000));
    CHECK_EQUAL(1000, sim_decoder_read_stereo(&decoder, frames, 1000));
    CHECK(frames[0] * 32768.0f == (float)expected[6000][0]);
    CHECK(frames[1999] * 32768.0f == (float)expected[6999][1]);
    sim_decoder_close(&decoder);
}

static void an_aac_track_plays_and_seeks_like_ffmpeg_decodes_it(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/aac/stereo_44k.m4a"));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_AAC, format.codec);
    CHECK_EQUAL(44100, format.sample_rate);
    CHECK_EQUAL(0, format.bits_per_sample);
    CHECK_EQUAL(12000, decoder.total_frames);
    CHECK(format.bitrate_kbps > 60 && format.bitrate_kbps < 200);
    FILE *file = fopen(ECHO_FIXTURE_DIR "/aac/stereo_44k.pcm", "rb");
    static int16_t expected[12288][2];
    CHECK(file != NULL && fread(expected, sizeof expected, 1, file) == 1);
    if (file != NULL) {
        fclose(file);
    }
    static float frames[1000 * 2];
    uint64_t total = 0;
    bool close = true;
    uint64_t read = 0;
    while ((read = sim_decoder_read_stereo(&decoder, frames, 1000)) > 0) {
        for (uint64_t index = 0; index < 2 * read; index++) {
            float want = (float)expected[total + index / 2][index % 2];
            close = close && fabsf(frames[index] * 32768.0f - want) <= 2.0f;
        }
        total += read;
    }
    CHECK(close);
    CHECK_EQUAL(12000, total);
    CHECK(sim_decoder_seek(&decoder, 7000));
    CHECK_EQUAL(1000, sim_decoder_read_stereo(&decoder, frames, 1000));
    CHECK(fabsf(frames[0] * 32768.0f - (float)expected[7000][0]) <= 2.0f);
    CHECK(fabsf(frames[1999] * 32768.0f - (float)expected[7999][1]) <= 2.0f);
    sim_decoder_close(&decoder);
}

static void aac_frames_with_a_different_channel_count_are_refused(void)
{
    SimMp4 decoder;
    CHECK(sim_mp4_open(&decoder, ECHO_FIXTURE_DIR "/aac/mono_48k.m4a"));
    decoder.track.channels = 2;
    float frames[2048 * 2];
    CHECK_EQUAL(0, sim_mp4_read(&decoder, frames, 2048, 2));
    sim_mp4_close(&decoder);
}

static void an_opus_track_plays_and_seeks_like_libopus_decodes_it(void)
{
    SimDecoder decoder;
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/opus/stereo_small_pages.opus"));
    HalAudioFormat format = sim_decoder_format(&decoder);
    CHECK_EQUAL(HAL_AUDIO_CODEC_OPUS, format.codec);
    CHECK_EQUAL(48000, format.sample_rate);
    CHECK_EQUAL(0, format.bits_per_sample);
    CHECK_EQUAL(19200, decoder.total_frames);
    FILE *file = fopen(ECHO_FIXTURE_DIR "/opus/stereo_small_pages.pcm", "rb");
    static int16_t expected[19200][2];
    CHECK(file != NULL && fread(expected, sizeof expected, 1, file) == 1);
    if (file != NULL) {
        fclose(file);
    }
    static float frames[1000 * 2];
    uint64_t total = 0;
    bool close = true;
    uint64_t read = 0;
    while ((read = sim_decoder_read_stereo(&decoder, frames, 1000)) > 0) {
        for (uint64_t index = 0; index < 2 * read; index++) {
            float want = (float)expected[total + index / 2][index % 2];
            close = close && fabsf(frames[index] * 32768.0f - want) <= 16.0f;
        }
        total += read;
    }
    CHECK(close);
    CHECK_EQUAL(19200, total);
    CHECK(sim_decoder_seek(&decoder, 15000));
    CHECK_EQUAL(1000, sim_decoder_read_stereo(&decoder, frames, 1000));
    CHECK(fabsf(frames[0] * 32768.0f - (float)expected[15000][0]) <= 96.0f);
    CHECK(fabsf(frames[1999] * 32768.0f - (float)expected[15999][1]) <= 96.0f);
    sim_decoder_close(&decoder);
}

static void an_ape_track_outputs_interim_pcm_and_seeks(void)
{
    static const int32_t expected[] = {586897,   -4680317, -6064083, 5909674,
                                       -2761909, -3738103, -3452199, -8036339};
    SimDecoder decoder;
    float frames[16];
    for (unsigned pass = 0; pass < 2; pass++) {
        CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/ape/interim_24bit_2ch_noise_2000.ape"));
        HalAudioFormat format = sim_decoder_format(&decoder);
        CHECK_EQUAL(HAL_AUDIO_CODEC_APE, format.codec);
        CHECK_EQUAL(24, format.bits_per_sample);
        CHECK_EQUAL(2, format.channels);
        CHECK_EQUAL(8, sim_decoder_read_stereo(&decoder, frames, 8));
        for (unsigned i = 0; i < 8; i++) {
            CHECK(frames[i] * 8388608.0f == (float)expected[i]);
        }
        CHECK(sim_decoder_seek(&decoder, 2));
        CHECK_EQUAL(2, sim_decoder_read_stereo(&decoder, frames, 2));
        CHECK(frames[0] * 8388608.0f == (float)expected[4]);
        CHECK(frames[3] * 8388608.0f == (float)expected[7]);
        CHECK(sim_decoder_seek(&decoder, 8191));
        CHECK_EQUAL(1, sim_decoder_read_stereo(&decoder, frames, 8));
        CHECK_EQUAL(0, sim_decoder_read_stereo(&decoder, frames, 8));
        sim_decoder_close(&decoder);
    }
}

static void a_mono_ape_outputs_on_both_channels(void)
{
    static const int32_t expected[] = {2845338, -6700733, -6871310, -7828588};
    SimDecoder decoder;
    float frames[8];
    CHECK(sim_decoder_open(&decoder, ECHO_FIXTURE_DIR "/ape/interim_24bit_1ch_noise_2000.ape"));
    CHECK_EQUAL(1, sim_decoder_format(&decoder).channels);
    CHECK_EQUAL(4, sim_decoder_read_stereo(&decoder, frames, 4));
    for (unsigned i = 0; i < 4; i++) {
        CHECK(frames[i * 2] * 8388608.0f == (float)expected[i]);
        CHECK(frames[i * 2] == frames[i * 2 + 1]);
    }
    sim_decoder_close(&decoder);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) {
        p[i] = (uint8_t)(value >> (8 * i));
    }
}

static void an_ape_crc_failure_does_not_skip_to_the_next_frame(void)
{
    enum {
        HEADER = 124,
        AUDIO = 50436,
        SAMPLES = 8192,
        TAIL = 7
    };
    static uint8_t source[HEADER + AUDIO];
    static const int32_t suffix[] = {-4146693, -7521837, -1051376, 3843070,  -4315749,
                                     -3053713, -1093559, -900808,  -6152930, 2980508,
                                     2765888,  -1007975, -7024485, -8348683};
    FILE *input = fopen(ECHO_FIXTURE_DIR "/ape/interim_24bit_2ch_noise_2000.ape", "rb");
    CHECK(input != NULL);
    if (input == NULL) {
        return;
    }
    size_t got = fread(source, 1, sizeof source, input);
    fclose(input);
    CHECK_EQUAL(sizeof source, got);
    if (got != sizeof source) {
        return;
    }

    char temporary[] = ECHO_TEST_OUTPUT_DIR "/echo-ape-XXXXXX";
    int fd = mkstemp(temporary);
    CHECK(fd >= 0);
    if (fd < 0) {
        return;
    }
    char path[sizeof temporary + 4];
    snprintf(path, sizeof path, "%s.ape", temporary);
    FILE *out = fdopen(fd, "wb");
    if (out == NULL) {
        close(fd);
        remove(temporary);
        CHECK(out != NULL);
        return;
    }
    put_u32(source + 16, 12);
    put_u32(source + 24, 3 * AUDIO);
    put_u32(source + 56, SAMPLES);
    put_u32(source + 64, 3);
    uint8_t entries[12];
    for (unsigned i = 0; i < 3; i++) {
        put_u32(entries + i * 4, HEADER + 8 + i * AUDIO);
    }
    bool written = fwrite(source, 1, 76, out) == 76 &&
                   fwrite(entries, 1, sizeof entries, out) == sizeof entries &&
                   fwrite(source + 80, 1, HEADER - 80, out) == HEADER - 80 &&
                   fwrite(source + HEADER, 1, AUDIO, out) == AUDIO;
    source[HEADER] ^= 1;
    written = written && fwrite(source + HEADER, 1, AUDIO, out) == AUDIO;
    source[HEADER] ^= 1;
    written = written && fwrite(source + HEADER, 1, AUDIO, out) == AUDIO;
    written = fclose(out) == 0 && written;
    CHECK(written);
    if (!written || rename(temporary, path) != 0) {
        CHECK(written && false);
        remove(temporary);
        return;
    }

    SimDecoder decoder;
    float frames[32];
    bool opened = sim_decoder_open(&decoder, path);
    CHECK(opened);
    if (opened) {
        CHECK(sim_decoder_seek(&decoder, SAMPLES - TAIL));
        CHECK_EQUAL(TAIL, sim_decoder_read_stereo(&decoder, frames, 16));
        for (unsigned i = 0; i < TAIL * 2; i++) {
            CHECK(frames[i] * 8388608.0f == (float)suffix[i]);
        }
        CHECK_EQUAL(0, sim_decoder_read_stereo(&decoder, frames, 16));
        CHECK_EQUAL(0, sim_decoder_read_stereo(&decoder, frames, 16));
        CHECK(sim_decoder_seek(&decoder, 2 * SAMPLES));
        CHECK_EQUAL(1, sim_decoder_read_stereo(&decoder, frames, 1));
        CHECK(frames[0] * 8388608.0f == 586897.0f);
        CHECK(frames[1] * 8388608.0f == -4680317.0f);
        sim_decoder_close(&decoder);
        opened = sim_decoder_open(&decoder, path);
        CHECK(opened);
        if (opened) {
            CHECK_EQUAL(1, sim_decoder_read_stereo(&decoder, frames, 1));
            CHECK(frames[0] * 8388608.0f == 586897.0f);
            sim_decoder_close(&decoder);
        }
    }
    CHECK(remove(path) == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(an_ape_crc_failure_does_not_skip_to_the_next_frame),
        TEST_CASE(an_ape_track_outputs_interim_pcm_and_seeks),
        TEST_CASE(a_mono_ape_outputs_on_both_channels),
        TEST_CASE(an_alac_track_plays_and_seeks_exactly),
        TEST_CASE(an_aac_track_plays_and_seeks_like_ffmpeg_decodes_it),
        TEST_CASE(aac_frames_with_a_different_channel_count_are_refused),
        TEST_CASE(an_opus_track_plays_and_seeks_like_libopus_decodes_it),
        TEST_CASE(a_qoa_track_plays_and_seeks_like_the_reference_decoder),
        TEST_CASE(a_mono_qoa_plays_on_both_sides),
        TEST_CASE(a_flac_reports_its_stream_and_average_bitrate),
        TEST_CASE(a_mono_flac_reports_one_channel),
        TEST_CASE(a_closed_decoder_has_no_format),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
