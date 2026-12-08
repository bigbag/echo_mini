#include "sim_audio.h"

#include <SDL.h>
#include <math.h>

#include "hal/audio.h"
#include "sim_decoder.h"
#include "sim_storage.h"

enum {
    DEVICE_RATE = 48000,
    STEREO = 2,
    DEVICE_BUFFER_FRAMES = 1024,
    CHUNK_FRAMES = 1024,
    BYTES_PER_FRAME = STEREO * (int)sizeof(float),
    SLOT_COUNT = 2,
    HOST_PATH_CAPACITY = 1024,
    MILLISECONDS_PER_SECOND = 1000
};

static const float DECIBELS_PER_FACTOR_OF_TEN = 20.0f;
static const float SAMPLE_SCALE = 8388607.0f;

typedef struct SimTrack {
    SimDecoder decoder;
    uint32_t token;
    bool open;
    bool queued;
    bool flushed;
    AudioRange range;
    uint64_t start;
    uint64_t end;
    uint64_t played;
    uint64_t fraction;
    char path[HOST_PATH_CAPACITY];
} SimTrack;

typedef struct SimAudio {
    bool virtual_output;
    SDL_AudioDeviceID device;
    SDL_AudioStream *stream;
    uint32_t stream_rate;
    SimTrack slots[SLOT_COUNT];
    int current;
    HalAudioState state;
    bool failed;
    bool ahead;
    uint32_t visible_token;
    AudioRange visible_range;
    uint64_t visible_start;
    uint64_t visible_end;
    uint64_t visible_played;
    uint64_t visible_fraction;
    float gain;
    HalAudioGain analog_gain;
    HalAudioOutput output;
    Equalizer equalizer;
} SimAudio;

static SimAudio audio;
static float chunk[CHUNK_FRAMES * STEREO];
static int32_t fixed_chunk[CHUNK_FRAMES * STEREO];

static void lock(void)
{
    if (audio.device != 0) {
        SDL_LockAudioDevice(audio.device);
    }
}

static void unlock(void)
{
    if (audio.device != 0) {
        SDL_UnlockAudioDevice(audio.device);
    }
}

static SimTrack *current_track(void)
{
    return &audio.slots[audio.current];
}

static SimTrack *next_track(void)
{
    return &audio.slots[1 - audio.current];
}

static void close_track(SimTrack *track)
{
    if (track->open) {
        sim_decoder_close(&track->decoder);
        track->open = false;
    }
}

static bool open_track(SimTrack *track, const char *path, uint32_t token, AudioRange range)
{
    char host_path[HOST_PATH_CAPACITY];
    close_track(track);
    track->token = token;
    track->range = range;
    SDL_strlcpy(track->path, path, sizeof track->path);
    track->open = sim_storage_host_path(path, host_path, sizeof host_path) &&
                  sim_decoder_open(&track->decoder, host_path);
    if (track->open) {
        uint32_t rate = track->decoder.sample_rate;
        track->start = (uint64_t)range.start_cd_frame * rate / 75;
        track->end = range.end_cd_frame == 0 ? track->decoder.total_frames
                                             : (uint64_t)range.end_cd_frame * rate / 75;
        if (track->end > track->decoder.total_frames) {
            track->end = track->decoder.total_frames;
        }
        if (track->start > track->end) {
            track->start = track->end;
        }
        track->played = track->start;
        track->fraction = 0;
        track->flushed = false;
    }
    return track->open;
}

static void use_stream_rate(uint32_t rate)
{
    if (audio.virtual_output || (audio.stream != NULL && audio.stream_rate == rate)) {
        return;
    }
    if (audio.stream != NULL) {
        SDL_FreeAudioStream(audio.stream);
    }
    audio.stream = SDL_NewAudioStream(AUDIO_F32, STEREO, (int)rate, AUDIO_F32, STEREO, DEVICE_RATE);
    audio.stream_rate = rate;
}

static void clear_stream(void)
{
    if (audio.stream != NULL) {
        SDL_AudioStreamClear(audio.stream);
    }
}

static bool switch_to_next(void)
{
    SimTrack *current = current_track();
    SimTrack *next = next_track();
    if (!next->queued) {
        audio.state = HAL_AUDIO_STOPPED;
        return false;
    }
    audio.failed = false;
    if (current->range.end_cd_frame != 0 &&
        current->range.end_cd_frame == next->range.start_cd_frame &&
        SDL_strcmp(current->path, next->path) == 0) {
        current->token = next->token;
        current->range = next->range;
        current->start =
            (uint64_t)current->range.start_cd_frame * current->decoder.sample_rate / 75;
        current->end = current->range.end_cd_frame == 0 ? current->decoder.total_frames
                                                        : (uint64_t)current->range.end_cd_frame *
                                                              current->decoder.sample_rate / 75;
        if (current->end > current->decoder.total_frames) {
            current->end = current->decoder.total_frames;
        }
        if (current->start > current->end) {
            current->start = current->end;
        }
        current->played = current->start;
        current->fraction = 0;
        current->flushed = false;
        next->queued = false;
        return true;
    }
    next->queued = false;
    if (!next->open || !sim_decoder_seek(&next->decoder, next->start)) {
        audio.state = HAL_AUDIO_STOPPED;
        audio.failed = true;
        return false;
    }
    close_track(current);
    audio.current = 1 - audio.current;
    use_stream_rate(current_track()->decoder.sample_rate);
    return true;
}

static bool finish_buffered_track(void)
{
    SimTrack *track = current_track();
    if (track->decoder.frame < track->end || SDL_AudioStreamAvailable(audio.stream) > 0) {
        return true;
    }
    SimTrack *next = next_track();
    if (!audio.ahead && next->queued && track->range.end_cd_frame != 0 &&
        track->range.end_cd_frame == next->range.start_cd_frame &&
        SDL_strcmp(track->path, next->path) == 0) {
        if (track->played < track->end) {
            audio.ahead = true;
            audio.visible_token = track->token;
            audio.visible_range = track->range;
            audio.visible_start = track->start;
            audio.visible_end = track->end;
            audio.visible_played = track->played;
            audio.visible_fraction = track->fraction;
        }
        uint64_t fraction = track->fraction;
        bool switched = switch_to_next();
        if (switched && !audio.ahead) {
            current_track()->fraction = fraction;
        }
        return switched;
    }
    if (!track->flushed) {
        SDL_AudioStreamFlush(audio.stream);
        track->flushed = true;
        if (SDL_AudioStreamAvailable(audio.stream) > 0) {
            return true;
        }
    }
    return switch_to_next();
}

static int32_t to_fixed(float sample)
{
    float scaled = sample * SAMPLE_SCALE;
    return scaled >= SAMPLE_SCALE    ? (int32_t)SAMPLE_SCALE
           : scaled <= -SAMPLE_SCALE ? -(int32_t)SAMPLE_SCALE
                                     : (int32_t)scaled;
}

static void equalize_chunk(uint64_t frames, uint32_t rate)
{
    equalizer_set_rate(&audio.equalizer, rate);
    if (!equalizer_active(&audio.equalizer)) {
        return;
    }
    for (uint64_t sample = 0; sample < frames * STEREO; sample++) {
        fixed_chunk[sample] = to_fixed(chunk[sample]);
    }
    equalizer_process(&audio.equalizer, fixed_chunk, (uint32_t)frames);
    for (uint64_t sample = 0; sample < frames * STEREO; sample++) {
        chunk[sample] = (float)fixed_chunk[sample] / SAMPLE_SCALE;
    }
}

static bool decode_chunk(void)
{
    SimTrack *track = current_track();
    if (!track->open) {
        return false;
    }
    uint64_t wanted = track->end - track->decoder.frame;
    if (wanted == 0) {
        return finish_buffered_track();
    }
    uint64_t frames = sim_decoder_read_stereo(&track->decoder, chunk,
                                              wanted < CHUNK_FRAMES ? wanted : CHUNK_FRAMES);
    if (frames == 0) {
        track->end = track->decoder.frame;
        return finish_buffered_track();
    }
    equalize_chunk(frames, track->decoder.sample_rate);
    for (uint64_t sample = 0; sample < frames * STEREO; sample++) {
        chunk[sample] *= audio.gain;
    }
    SDL_AudioStreamPut(audio.stream, chunk, (int)(frames * BYTES_PER_FRAME));
    return true;
}

static void fill_audio(void *userdata, Uint8 *output, int length)
{
    (void)userdata;
    int filled = 0;
    while (audio.state == HAL_AUDIO_PLAYING && filled < length) {
        int available = SDL_AudioStreamAvailable(audio.stream);
        if (available <= 0) {
            if (!decode_chunk()) {
                break;
            }
            continue;
        }
        int wanted = SDL_min(available, length - filled);
        int got = SDL_AudioStreamGet(audio.stream, output + filled, wanted);
        if (got <= 0) {
            break;
        }
        filled += got;
        SimTrack *track = current_track();
        uint64_t rate = audio.virtual_output ? track->decoder.sample_rate : DEVICE_RATE;
        uint64_t frames = (uint64_t)(got / BYTES_PER_FRAME);
        if (audio.ahead) {
            uint64_t remaining =
                (audio.visible_end - audio.visible_played) * rate - audio.visible_fraction;
            uint64_t needed =
                (remaining + track->decoder.sample_rate - 1) / track->decoder.sample_rate;
            uint64_t taken = frames < needed ? frames : needed;
            audio.visible_fraction += taken * track->decoder.sample_rate;
            audio.visible_played += audio.visible_fraction / rate;
            audio.visible_fraction %= rate;
            frames -= taken;
            if (audio.visible_played >= audio.visible_end) {
                track->played += audio.visible_played - audio.visible_end;
                track->fraction = audio.visible_fraction;
                audio.ahead = false;
            }
        }
        track->fraction += frames * track->decoder.sample_rate;
        track->played += track->fraction / rate;
        track->fraction %= rate;
        if (track->played > track->end) {
            track->played = track->end;
        }
        if (track->decoder.frame >= track->end && SDL_AudioStreamAvailable(audio.stream) == 0) {
            finish_buffered_track();
        }
    }
    SDL_memset(output + filled, 0, (size_t)(length - filled));
}

static uint64_t frames_for(uint32_t milliseconds, uint32_t rate)
{
    return (uint64_t)milliseconds * rate / MILLISECONDS_PER_SECOND;
}

static bool open_device(void)
{
    SDL_AudioSpec desired;
    SDL_AudioSpec obtained;
    SDL_zero(desired);
    desired.freq = DEVICE_RATE;
    desired.format = AUDIO_F32;
    desired.channels = STEREO;
    desired.samples = DEVICE_BUFFER_FRAMES;
    desired.callback = fill_audio;
    audio.device = SDL_OpenAudioDevice(NULL, 0, &desired, &obtained, 0);
    if (audio.device == 0) {
        return false;
    }
    use_stream_rate(DEVICE_RATE);
    SDL_PauseAudioDevice(audio.device, 0);
    return true;
}

bool sim_audio_start(bool virtual_output)
{
    SDL_memset(&audio, 0, sizeof audio);
    audio.virtual_output = virtual_output;
    audio.gain = 1.0f;
    audio.state = HAL_AUDIO_STOPPED;
    if (virtual_output) {
        return true;
    }
    if (open_device()) {
        return true;
    }
    SDL_Log("no audio device (%s): playback runs silently", SDL_GetError());
    audio.virtual_output = true;
    return false;
}

void sim_audio_tick(uint32_t elapsed_ms)
{
    SimTrack *track = current_track();
    if (!audio.virtual_output || audio.state != HAL_AUDIO_PLAYING || !track->open) {
        return;
    }
    uint64_t frames = frames_for(elapsed_ms, track->decoder.sample_rate);
    while (frames > 0 && audio.state == HAL_AUDIO_PLAYING) {
        track = current_track();
        uint64_t available = track->end > track->played ? track->end - track->played : 0;
        uint64_t take = frames < available ? frames : available;
        track->played += take;
        track->decoder.frame = track->played;
        frames -= take;
        if (track->played == track->end && !switch_to_next()) {
            break;
        }
    }
}

void sim_audio_stop(void)
{
    if (audio.device != 0) {
        SDL_CloseAudioDevice(audio.device);
        audio.device = 0;
    }
    if (audio.stream != NULL) {
        SDL_FreeAudioStream(audio.stream);
        audio.stream = NULL;
    }
    close_track(&audio.slots[0]);
    close_track(&audio.slots[1]);
    audio.state = HAL_AUDIO_STOPPED;
    audio.ahead = false;
    audio.failed = false;
    audio.slots[0].token = 0;
    audio.slots[1].token = 0;
}

void hal_audio_shutdown(void)
{
    sim_audio_stop();
}

bool hal_audio_play(const char *path, uint32_t start_ms, uint32_t token, AudioRange range)
{
    if (range.end_cd_frame != 0 && range.end_cd_frame <= range.start_cd_frame) {
        return false;
    }
    if (!audio.virtual_output && audio.device == 0 && !open_device()) {
        audio.failed = true;
        return false;
    }
    lock();
    audio.ahead = false;
    close_track(next_track());
    next_track()->queued = false;
    bool opened = open_track(current_track(), path, token, range);
    if (opened) {
        SimTrack *track = current_track();
        SimDecoder *decoder = &track->decoder;
        uint64_t target = track->start + frames_for(start_ms, decoder->sample_rate);
        if (target > track->end) {
            target = track->end;
        }
        opened = sim_decoder_seek(decoder, target);
        track->played = target;
        use_stream_rate(decoder->sample_rate);
        clear_stream();
    }
    audio.state = opened ? HAL_AUDIO_PLAYING : HAL_AUDIO_STOPPED;
    audio.failed = !opened;
    unlock();
    return opened;
}

bool hal_audio_queue_next(const char *path, uint32_t token, AudioRange range)
{
    if (path != NULL && range.end_cd_frame != 0 && range.end_cd_frame <= range.start_cd_frame) {
        return false;
    }
    lock();
    if (audio.ahead) {
        unlock();
        return false;
    }
    SimTrack *next = next_track();
    SimTrack *current = current_track();
    close_track(next);
    next->queued = false;
    if (path != NULL) {
        bool contiguous = current->open && current->range.end_cd_frame != 0 &&
                          current->range.end_cd_frame == range.start_cd_frame &&
                          SDL_strcmp(current->path, path) == 0;
        if (contiguous) {
            SDL_strlcpy(next->path, path, sizeof next->path);
            next->range = range;
            next->token = token;
            next->queued = true;
        } else {
            (void)open_track(next, path, token, range);
            next->queued = true;
        }
        if (next->queued && audio.state == HAL_AUDIO_STOPPED && current->open &&
            current->played >= current->end && switch_to_next()) {
            audio.state = HAL_AUDIO_PLAYING;
        }
    }
    unlock();
    return true;
}

void hal_audio_pause(void)
{
    lock();
    if (audio.state == HAL_AUDIO_PLAYING) {
        audio.state = HAL_AUDIO_PAUSED;
    }
    unlock();
}

void hal_audio_resume(void)
{
    lock();
    if (audio.state == HAL_AUDIO_PAUSED) {
        audio.state = HAL_AUDIO_PLAYING;
    }
    unlock();
}

void hal_audio_seek(uint32_t position_ms)
{
    lock();
    SimTrack *track = current_track();
    if (audio.ahead) {
        SimTrack *next = next_track();
        SDL_strlcpy(next->path, track->path, sizeof next->path);
        next->range = track->range;
        next->token = track->token;
        next->queued = true;
        track->token = audio.visible_token;
        track->range = audio.visible_range;
        track->start = audio.visible_start;
        track->end = audio.visible_end;
        audio.ahead = false;
    }
    if (track->open) {
        uint64_t target = track->start + frames_for(position_ms, track->decoder.sample_rate);
        if (target > track->end) {
            target = track->end;
        }
        if (sim_decoder_seek(&track->decoder, target)) {
            track->played = target;
            track->fraction = 0;
            track->flushed = false;
        }
        clear_stream();
    }
    unlock();
}

void hal_audio_set_volume(uint8_t level)
{
    float decibels = (float)level - (float)HAL_AUDIO_VOLUME_MAX;
    lock();
    audio.gain = level == 0 ? 0.0f : powf(10.0f, decibels / DECIBELS_PER_FACTOR_OF_TEN);
    unlock();
}

void hal_audio_set_gain(HalAudioGain gain)
{
    lock();
    audio.analog_gain = gain;
    unlock();
}

void hal_audio_set_filter(uint8_t filter)
{
    (void)filter;
}

void hal_audio_set_balance(uint8_t balance)
{
    (void)balance;
}

void hal_audio_set_equalizer(const EqualizerCurve *curve)
{
    lock();
    equalizer_set_curve(&audio.equalizer, curve);
    unlock();
}

void hal_audio_set_output(HalAudioOutput output)
{
    lock();
    audio.output = output;
    unlock();
}

void hal_audio_set_bluetooth_level(HalAudioBluetoothLevel level)
{
    (void)level;
}

void hal_audio_set_replay_gain_mode(HalReplayGain mode)
{
    (void)mode;
}

void hal_audio_set_replay_gain(int8_t track_half_db, int8_t album_half_db, bool album_known)
{
    (void)track_half_db;
    (void)album_half_db;
    (void)album_known;
}

void hal_audio_allow_slow_clock(bool allowed)
{
    (void)allowed;
}

static bool dma_tone_running;

void hal_audio_service(void)
{
}

HalAudioStats hal_audio_stats(void)
{
    return (HalAudioStats){0};
}

HalToneDetail hal_audio_tone_detail(void)
{
    return (HalToneDetail){.stage = 0, .pending = 0};
}

HalToneResult hal_audio_dma_tone_start(uint32_t sample_rate)
{
    (void)sample_rate;
    dma_tone_running = true;
    return HAL_TONE_PLAYED;
}

void hal_audio_dma_tone_stop(void)
{
    dma_tone_running = false;
}

HalDmaToneStatus hal_audio_dma_tone_status(void)
{
    return (HalDmaToneStatus){.running = dma_tone_running, .position = 0};
}

HalAudioRefusal hal_audio_refusal(void)
{
    return (HalAudioRefusal){.problem = HAL_AUDIO_PROBLEM_UNREADABLE, .sample_rate = 0};
}

HalAudioJack hal_audio_jack(void)
{
    return HAL_AUDIO_JACK_SINGLE_ENDED;
}

HalJackPins hal_audio_jack_pins(void)
{
    return (HalJackPins){.single_ended = {.high = false}, .balanced = {.high = true}};
}

HalToneResult hal_audio_test_tone(void)
{
    return HAL_TONE_PLAYED;
}

HalAudioStatus hal_audio_status(void)
{
    lock();
    SimTrack *track = current_track();
    uint32_t rate = track->decoder.sample_rate;
    uint64_t played = audio.ahead ? audio.visible_played : track->played;
    uint64_t start = audio.ahead ? audio.visible_start : track->start;
    uint64_t position = track->open && rate > 0 && played >= start
                            ? (played - start) * MILLISECONDS_PER_SECOND / rate
                            : 0;
    HalAudioStatus status = {
        .state = audio.state,
        .token = audio.ahead ? audio.visible_token : track->token,
        .position_ms = (uint32_t)position,
        .failed = audio.failed,
        .idle = audio.state == HAL_AUDIO_STOPPED,
        .format = track->open ? sim_decoder_format(&track->decoder)
                              : (HalAudioFormat){.codec = HAL_AUDIO_CODEC_UNKNOWN},
    };
    unlock();
    return status;
}
