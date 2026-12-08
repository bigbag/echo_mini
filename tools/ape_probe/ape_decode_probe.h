#pragma once

#include <stddef.h>
#include <stdint.h>

#include "device/core1_control.h"
#include "device/core1_input.h"
#include "device/core1_stream.h"

#define APE_DECODE_COMMAND 0x41504532u
#define APE_DECODE_MAGIC 0x31444341u
#define APE_DECODE_PATH "/APEDEC1.BIN"
#define APE_DECODE_INPUT (CORE1_SHARED_BASE + 0xA00u)
#define APE_DECODE_MAILBOX (CORE1_SHARED_BASE + 0xB00u)
#define APE_DECODE_REPORT (CORE1_SHARED_BASE + 0xC00u)
#define APE_DECODE_CASES 16u

enum {
    APE_DECODE_PENDING,
    APE_DECODE_RUNNING,
    APE_DECODE_COMPLETE,
    APE_DECODE_ERROR,
    APE_DECODE_CANCELLED,
    APE_DECODE_UNSAFE,
    APE_DECODE_IO_ERROR,
    APE_DECODE_BOOT_ERROR,
    APE_DECODE_TIMEOUT
};

typedef struct {
    uint32_t status, config, rate, samples, hash;
    uint32_t first_us, total_us, cancel_us;
    uint32_t hifi_jobs, interim_polls, mode_mask, backend_result, stop_result;
} ApeDecodeResult;

typedef struct {
    uint32_t magic, version, state, clock_mhz, core1_mhz, count, completed, workspace_bytes;
    ApeDecodeResult cases[APE_DECODE_CASES];
    uint32_t reserved[39];
    uint32_t checksum;
} ApeDecodeReport;

typedef struct {
    uint32_t request, seek_sample, safe;
} ApeDecodeMailbox;

_Static_assert(sizeof(ApeDecodeReport) == 1024, "two persistent result sectors");
_Static_assert(CORE1_STREAM_CONTROL + sizeof(StreamControl) <= APE_DECODE_INPUT,
               "input control must not overlap stream control");
_Static_assert(APE_DECODE_INPUT + sizeof(Core1InputControl) <= APE_DECODE_MAILBOX,
               "input control must not overlap the mailbox");
_Static_assert(APE_DECODE_MAILBOX + sizeof(ApeDecodeMailbox) <= APE_DECODE_REPORT,
               "the mailbox must not overlap the report");
_Static_assert(APE_DECODE_REPORT + sizeof(ApeDecodeReport) <=
                   CORE1_SHARED_BASE + CORE1_SHARED_BYTES,
               "the report must fit in shared SRAM");

void ape_decode_probe_app_start(void);
Core1Result ape_decode_probe_run(const Core1Bus *bus, uint32_t timeout_ms);
Core1Result ape_decode_probe_stop(const Core1Bus *bus);
void ape_decode_probe_continue(void);
void core1_main(void);
