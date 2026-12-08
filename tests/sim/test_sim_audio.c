#include <math.h>

#include "check.h"
#include "sim_audio.c"
#include "sim_storage.h"

static void cue_playback_outputs_only_its_samples(void)
{
    static const struct {
        const char *path;
        const char *source;
    } cases[] = {{"/flac/lpc_16_44k_stereo.flac", ECHO_FIXTURE_DIR "/flac/lpc_16_44k_stereo.flac"},
                 {"/ape/interim_24bit_2ch_noise_2000.ape",
                  ECHO_FIXTURE_DIR "/ape/interim_24bit_2ch_noise_2000.ape"}};
    for (size_t index = 0; index < sizeof cases / sizeof cases[0]; index++) {
        sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
        CHECK(sim_audio_start(true));
        CHECK(hal_audio_play(cases[index].path, 0, 7, ((AudioRange){1, 2})));
        SimDecoder reference = {0};
        CHECK(sim_decoder_open(&reference, cases[index].source));
        CHECK(sim_decoder_seek(&reference, 588));
        float expected[588 * 2];
        CHECK_EQUAL(588u, sim_decoder_read_stereo(&reference, expected, 588));
        audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
        float output[588 * 2];
        fill_audio(NULL, (Uint8 *)output, sizeof output);
        for (int i = 0; i < 588 * 2; i++) {
            CHECK(output[i] == expected[i]);
        }
        sim_decoder_close(&reference);
        sim_audio_stop();
    }
}

static void cue_seek_remains_relative_while_paused(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 4})));
    hal_audio_pause();
    hal_audio_seek(10);
    CHECK_EQUAL(HAL_AUDIO_PAUSED, hal_audio_status().state);
    CHECK_EQUAL(10u, hal_audio_status().position_ms);
    hal_audio_seek(1000);
    CHECK_EQUAL(40u, hal_audio_status().position_ms);
    sim_audio_stop();
}

static void contiguous_ranges_play_without_leaking_or_changing_token_early(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
    float output[1176 * 2];
    fill_audio(NULL, (Uint8 *)output, 587 * 2 * sizeof(float));
    CHECK_EQUAL(7u, hal_audio_status().token);
    fill_audio(NULL, (Uint8 *)(output + 587 * 2), 2 * sizeof(float));
    CHECK_EQUAL(8u, hal_audio_status().token);
    fill_audio(NULL, (Uint8 *)(output + 588 * 2), 588 * 2 * sizeof(float));
    CHECK_EQUAL(8u, hal_audio_status().token);
    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/lpc_16_44k_stereo.flac"));
    CHECK(sim_decoder_seek(&reference, 588));
    float expected[1176 * 2];
    CHECK_EQUAL(1024u, sim_decoder_read_stereo(&reference, expected, 1024));
    CHECK_EQUAL(152u, sim_decoder_read_stereo(&reference, expected + 2048, 152));
    for (int i = 0; i < 1176 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    sim_decoder_close(&reference);
    sim_audio_stop();
}

static void a_late_next_range_resumes_the_retained_decoder(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
    float output[588 * 2];
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    CHECK_EQUAL(HAL_AUDIO_STOPPED, hal_audio_status().state);
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/lpc_16_44k_stereo.flac"));
    CHECK(sim_decoder_seek(&reference, 1176));
    float expected[588 * 2];
    CHECK_EQUAL(588u, sim_decoder_read_stereo(&reference, expected, 588));
    for (int i = 0; i < 588 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    sim_decoder_close(&reference);
    sim_audio_stop();
}

static void replacing_a_queued_range_selects_the_new_file_and_offset(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    CHECK(hal_audio_queue_next("/flac/odd_blocks_16.flac", 9, ((AudioRange){1, 2})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
    float output[588 * 2];
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    CHECK_EQUAL(9u, hal_audio_status().token);
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/odd_blocks_16.flac"));
    CHECK(sim_decoder_seek(&reference, 588));
    float expected[588 * 2];
    CHECK_EQUAL(588u, sim_decoder_read_stereo(&reference, expected, 588));
    for (int i = 0; i < 588 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    sim_decoder_close(&reference);
    sim_audio_stop();
}

static void invalid_ranges_are_refused(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(!hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){2, 1})));
    CHECK(!hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){2, 2})));
    sim_audio_stop();
}

static void resampling_adjacent_ranges_matches_a_single_continuous_stream(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 48000);
    audio.virtual_output = false;
    float output[1280 * 2];
    fill_audio(NULL, (Uint8 *)output, 639 * 2 * sizeof(float));
    CHECK_EQUAL(7u, hal_audio_status().token);
    fill_audio(NULL, (Uint8 *)(output + 639 * 2), 641 * 2 * sizeof(float));
    CHECK_EQUAL(8u, hal_audio_status().token);

    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/lpc_16_44k_stereo.flac"));
    CHECK(sim_decoder_seek(&reference, 588));
    float source[1176 * 2];
    CHECK_EQUAL(1024u, sim_decoder_read_stereo(&reference, source, 1024));
    CHECK_EQUAL(152u, sim_decoder_read_stereo(&reference, source + 2048, 152));
    SDL_AudioStream *stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 48000);
    CHECK(SDL_AudioStreamPut(stream, source, sizeof source) == 0);
    CHECK(SDL_AudioStreamFlush(stream) == 0);
    float expected[1280 * 2];
    CHECK_EQUAL(sizeof expected, (size_t)SDL_AudioStreamGet(stream, expected, sizeof expected));
    for (int i = 0; i < 1280 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    SDL_FreeAudioStream(stream);
    sim_decoder_close(&reference);
    sim_audio_stop();
}

static void paused_seek_recovers_the_audible_range_after_decode_ahead(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 48000);
    audio.virtual_output = false;
    float output[620 * 2];
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    CHECK_EQUAL(7u, hal_audio_status().token);
    hal_audio_pause();
    hal_audio_seek(10);
    CHECK_EQUAL(HAL_AUDIO_PAUSED, hal_audio_status().state);
    CHECK_EQUAL(7u, hal_audio_status().token);
    CHECK_EQUAL(10u, hal_audio_status().position_ms);
    hal_audio_resume();
    fill_audio(NULL, (Uint8 *)output, 200 * 2 * sizeof(float));
    CHECK_EQUAL(8u, hal_audio_status().token);
    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/lpc_16_44k_stereo.flac"));
    CHECK(sim_decoder_seek(&reference, 1029));
    float source[735 * 2];
    CHECK_EQUAL(735u, sim_decoder_read_stereo(&reference, source, 735));
    SDL_AudioStream *stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 48000);
    CHECK(SDL_AudioStreamPut(stream, source, sizeof source) == 0);
    CHECK(SDL_AudioStreamFlush(stream) == 0);
    float expected[200 * 2];
    CHECK_EQUAL(sizeof expected, (size_t)SDL_AudioStreamGet(stream, expected, sizeof expected));
    for (int i = 0; i < 200 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    SDL_FreeAudioStream(stream);
    sim_decoder_close(&reference);
    sim_audio_stop();
}

static void malformed_lookahead_reports_failure_and_allows_recovery(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/invalid.mp3", 8, ((AudioRange){0})));
    CHECK(hal_audio_queue_next(NULL, 0, ((AudioRange){0})));
    sim_audio_tick(20);
    CHECK_EQUAL(HAL_AUDIO_STOPPED, hal_audio_status().state);
    CHECK(!hal_audio_status().failed);
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/invalid.mp3", 8, ((AudioRange){0})));
    CHECK(hal_audio_queue_next("/flac/odd_blocks_16.flac", 9, ((AudioRange){1, 2})));
    sim_audio_tick(14);
    CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
    CHECK_EQUAL(9u, hal_audio_status().token);
    CHECK(!hal_audio_status().failed);
    sim_audio_stop();

    for (int buffered = 0; buffered < 2; buffered++) {
        sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
        CHECK(sim_audio_start(true));
        CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
        CHECK(hal_audio_queue_next("/invalid.mp3", 8, ((AudioRange){0})));
        CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
        CHECK(!hal_audio_status().failed);
        if (buffered) {
            audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
            float output[588 * 2];
            fill_audio(NULL, (Uint8 *)output, sizeof output);
        } else {
            sim_audio_tick(20);
        }
        HalAudioStatus status = hal_audio_status();
        CHECK_EQUAL(HAL_AUDIO_STOPPED, status.state);
        CHECK_EQUAL(7u, status.token);
        CHECK(status.failed);
        CHECK_EQUAL(HAL_AUDIO_CODEC_FLAC, status.format.codec);
        CHECK(hal_audio_queue_next("/flac/odd_blocks_16.flac", 8, ((AudioRange){1, 2})));
        CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
        CHECK_EQUAL(8u, hal_audio_status().token);
        CHECK(!hal_audio_status().failed);
        CHECK(!hal_audio_play("/invalid.mp3", 0, 9, ((AudioRange){0})));
        CHECK(hal_audio_play("/flac/odd_blocks_16.flac", 0, 10, ((AudioRange){1, 2})));
        CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
        CHECK_EQUAL(10u, hal_audio_status().token);
        CHECK(!hal_audio_status().failed);
        sim_audio_stop();
    }
}

static void refusing_a_committed_next_preserves_its_playback(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){2, 3})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 48000);
    audio.virtual_output = false;
    float output[200 * 2];
    for (unsigned frames = 0; frames < 639 && !audio.ahead; frames++) {
        fill_audio(NULL, (Uint8 *)output, 2 * sizeof(float));
    }
    CHECK_EQUAL(7u, hal_audio_status().token);
    CHECK(!hal_audio_queue_next(NULL, 0, ((AudioRange){0})));
    CHECK(!hal_audio_queue_next("/missing.mp3", 9, ((AudioRange){0})));
    fill_audio(NULL, (Uint8 *)output, 200 * 2 * sizeof(float));
    CHECK_EQUAL(8u, hal_audio_status().token);
    CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
    CHECK(!hal_audio_status().failed);
    sim_audio_stop();
}

static void repeating_a_range_reopens_the_same_track(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/lpc_16_44k_stereo.flac", 0, 7, ((AudioRange){1, 2})));
    CHECK(hal_audio_queue_next("/flac/lpc_16_44k_stereo.flac", 8, ((AudioRange){1, 2})));
    sim_audio_tick(14);
    CHECK_EQUAL(HAL_AUDIO_PLAYING, hal_audio_status().state);
    CHECK_EQUAL(8u, hal_audio_status().token);
    CHECK(!hal_audio_status().failed);
    sim_audio_stop();
}

static void the_last_range_stops_at_physical_eof(void)
{
    sim_storage_configure(ECHO_FIXTURE_DIR, ECHO_FIXTURE_DIR);
    CHECK(sim_audio_start(true));
    CHECK(hal_audio_play("/flac/odd_blocks_16.flac", 0, 7, ((AudioRange){4, 0})));
    audio.stream = SDL_NewAudioStream(AUDIO_F32, 2, 44100, AUDIO_F32, 2, 44100);
    float output[650 * 2];
    fill_audio(NULL, (Uint8 *)output, sizeof output);
    SimDecoder reference = {0};
    CHECK(sim_decoder_open(&reference, ECHO_FIXTURE_DIR "/flac/odd_blocks_16.flac"));
    CHECK(sim_decoder_seek(&reference, 2352));
    float expected[649 * 2];
    CHECK_EQUAL(649u, sim_decoder_read_stereo(&reference, expected, 649));
    for (int i = 0; i < 649 * 2; i++) {
        CHECK(fabsf(output[i] - expected[i]) < 0.00001f);
    }
    CHECK(output[1298] == 0.0f && output[1299] == 0.0f);
    CHECK_EQUAL(HAL_AUDIO_STOPPED, hal_audio_status().state);
    CHECK(!hal_audio_status().failed);
    sim_decoder_close(&reference);
    sim_audio_stop();
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(cue_playback_outputs_only_its_samples),
        TEST_CASE(cue_seek_remains_relative_while_paused),
        TEST_CASE(contiguous_ranges_play_without_leaking_or_changing_token_early),
        TEST_CASE(a_late_next_range_resumes_the_retained_decoder),
        TEST_CASE(replacing_a_queued_range_selects_the_new_file_and_offset),
        TEST_CASE(invalid_ranges_are_refused),
        TEST_CASE(resampling_adjacent_ranges_matches_a_single_continuous_stream),
        TEST_CASE(paused_seek_recovers_the_audible_range_after_decode_ahead),
        TEST_CASE(malformed_lookahead_reports_failure_and_allows_recovery),
        TEST_CASE(refusing_a_committed_next_preserves_its_playback),
        TEST_CASE(repeating_a_range_reopens_the_same_track),
        TEST_CASE(the_last_range_stops_at_physical_eof),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
