#include "ape_decode_probe.h"

#include <limits.h>
#include <string.h>

#include "codec/ape_file.h"
#include "core/hash.h"
#include "device/ape_accel.h"

#define REG(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define SYSTICK_CURRENT 0xE000E018u
#define TICK_MASK 0xFFFFFFu

typedef struct {
    ApeDecoder decoder;
    ApeFile file;
    Core1InputReader reader;
    ApeAccel accel;
    volatile ApeDecodeResult *result;
} DecodeScratch;

_Static_assert(sizeof(DecodeScratch) <= CORE1_FLAC_SLOTS_START - CORE1_FLAC_BANK_1,
               "APE state must fit in the idle FLAC data bank");

static uint32_t read_reg(void *context, uint32_t address)
{
    (void)context;
    return REG(address);
}

static void write_reg(void *context, uint32_t address, uint32_t value)
{
    (void)context;
    REG(address) = value;
}

static void delay_ms(void *context, uint32_t milliseconds)
{
    (void)context;
    while (milliseconds--) {
        uint32_t start = REG(SYSTICK_CURRENT);
        while (((start - REG(SYSTICK_CURRENT)) & TICK_MASK) < 200000u) {
        }
    }
}

static const Core1Bus BUS = {read_reg, write_reg, delay_ms, NULL, NULL};

static size_t read_input(void *context, uint32_t offset, uint8_t *bytes, size_t length)
{
    DecodeScratch *scratch = context;
    return core1_input_read(&scratch->reader, offset, bytes, length);
}

static bool cancelled(void *context)
{
    DecodeScratch *scratch = context;
    if (scratch->decoder.mode != 0) {
        scratch->result->interim_polls++;
    }
    return core1_input_cancelled(&scratch->reader);
}

static bool start_filter(void *context, uint16_t compression)
{
    (void)compression;
    DecodeScratch *scratch = context;
    ApeAccelResult result = ape_accel_frame(&scratch->accel);
    scratch->result->backend_result = (uint32_t)result;
    return result == APE_ACCEL_OK;
}

static bool apply_filter(void *context, unsigned channel, int32_t *samples, unsigned count)
{
    DecodeScratch *scratch = context;
    ApeAccelResult result =
        ape_accel_apply(&scratch->accel, channel, (uint32_t)(uintptr_t)samples, count);
    scratch->result->backend_result = (uint32_t)result;
    if (result == APE_ACCEL_OK) {
        scratch->result->hifi_jobs++;
    }
    return result == APE_ACCEL_OK;
}

static bool decode_file(DecodeScratch *scratch, uint32_t seek_sample, uint32_t size)
{
    ApeInput input = {read_input, cancelled, scratch};
    ApeFile *file = &scratch->file;
    ApeDecoder *decoder = &scratch->decoder;
    volatile ApeDecodeResult *result = scratch->result;
    decoder->mode = 0;
    if (!ape_file_open(file, input, size) || file->samples > UINT32_MAX ||
        seek_sample >= file->samples || !ape_open(decoder, file->config, input)) {
        return false;
    }
    result->config = file->config.compression | ((uint32_t)file->config.bits << 16) |
                     ((uint32_t)file->config.channels << 24);
    result->rate = file->rate;
    result->hash = HASH_START;
    if (file->config.compression != 1000) {
        ApeAccelResult opened = ape_accel_open(&scratch->accel, &BUS, file->config.compression);
        result->backend_result = (uint32_t)opened;
        if (opened != APE_ACCEL_OK) {
            return false;
        }
    }
    ape_set_filter_hook(decoder, (ApeFilterHook){start_filter, apply_filter, scratch});
    for (uint32_t index = seek_sample / file->blocks; index < file->frames; index++) {
        ApeFrame frame;
        if (!ape_file_frame(file, index, &frame) ||
            !ape_frame(decoder, frame.offset, frame.bytes, frame.skip, frame.samples)) {
            return false;
        }
        result->mode_mask |= decoder->mode != 0 ? 2u : 1u;
        uint32_t position = index * file->blocks;
        for (;;) {
            const int32_t *planes[2];
            int count = ape_decode(decoder, &planes[0], &planes[1]);
            if (count < 0 || cancelled(scratch)) {
                return false;
            }
            if (!count) {
                break;
            }
            uint32_t samples = (uint32_t)count;
            uint32_t skip = seek_sample > position ? seek_sample - position : 0;
            if (skip > samples) {
                skip = samples;
            }
            uint32_t hash = result->hash;
            for (uint32_t i = skip; i < samples; i++) {
                for (unsigned channel = 0; channel < file->config.channels; channel++) {
                    uint32_t word = (uint32_t)planes[channel][i] << (32u - file->config.bits);
                    hash = hash_update(hash, &word, sizeof word);
                }
            }
            result->hash = hash;
            result->samples += samples - skip;
            position += samples;
        }
    }
    return true;
}

void core1_main(void)
{
    if (REG(CORE1_SHARED_COMMAND) != APE_DECODE_COMMAND) {
        ape_decode_probe_continue();
        return;
    }
    REG(0xE000E014u) = TICK_MASK;
    REG(SYSTICK_CURRENT) = 0;
    REG(0xE000E010u) = 5;
    DecodeScratch *scratch = (DecodeScratch *)(uintptr_t)CORE1_FLAC_BANK_1;
    Core1InputControl *input = (Core1InputControl *)(uintptr_t)APE_DECODE_INPUT;
    ApeDecodeMailbox *mailbox = (ApeDecodeMailbox *)(uintptr_t)APE_DECODE_MAILBOX;
    volatile ApeDecodeReport *report = (volatile ApeDecodeReport *)(uintptr_t)APE_DECODE_REPORT;
    memset(scratch, 0, sizeof *scratch);
    report->workspace_bytes = sizeof scratch->decoder;
    __atomic_store_n(&mailbox->safe, 1, __ATOMIC_RELEASE);
    REG(CORE1_SHARED_READY) = CORE1_READY_MAGIC;
    __asm__ volatile("dsb" ::: "memory");
    REG(CORE1_MAILBOX_B2A_COMMAND) = CORE1_READY_COMMAND;
    REG(CORE1_MAILBOX_B2A_DATA) = 0;
    uint32_t previous = 0;
    for (;;) {
        uint32_t request = __atomic_load_n(&mailbox->request, __ATOMIC_ACQUIRE);
        if (request == previous || request == 0 || request > APE_DECODE_CASES) {
            continue;
        }
        previous = request;
        __atomic_store_n(&mailbox->safe, 0, __ATOMIC_RELEASE);
        scratch->result = &report->cases[request - 1u];
        scratch->result->status = APE_DECODE_RUNNING;
        core1_input_reader_init(&scratch->reader, input,
                                (const uint8_t *)(uintptr_t)CORE1_STREAM_RING,
                                CORE1_STREAM_RING_BYTES, NULL, NULL);
        bool ok = decode_file(scratch, mailbox->seek_sample,
                              __atomic_load_n(&input->size, __ATOMIC_ACQUIRE));
        ApeAccelResult stopped = ape_accel_close(&scratch->accel);
        scratch->result->stop_result = (uint32_t)stopped;
        uint32_t status = ok ? APE_DECODE_COMPLETE : APE_DECODE_ERROR;
        if (!ok && core1_input_cancelled(&scratch->reader)) {
            status = APE_DECODE_CANCELLED;
        }
        if (stopped != APE_ACCEL_OK) {
            __atomic_store_n(&scratch->result->status, APE_DECODE_UNSAFE, __ATOMIC_RELEASE);
            for (;;) {
                __asm__ volatile("wfi");
            }
        }
        __atomic_store_n(&mailbox->safe, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&scratch->result->status, status, __ATOMIC_RELEASE);
    }
}
