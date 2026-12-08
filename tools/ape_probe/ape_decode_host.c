#include "ape_decode_probe.h"

#include <string.h>

#include "app/app.h"
#include "board.h"
#include "core/hash.h"
#include "hal/clock.h"
#include "hal/storage.h"
#include "hal/system.h"

#define PROBE_CODE __attribute__((section(".resident.ape_probe"), noinline))
#define REG(address) (*(volatile uint32_t *)(uintptr_t)(address))

typedef struct {
    uint8_t fixture, cancel;
    uint16_t seek;
} ProbeCase;

static const ProbeCase CASES[APE_DECODE_CASES] = {
    {0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0},    {4, 0, 0},    {5, 0, 0},
    {6, 0, 0}, {7, 0, 0}, {8, 0, 0}, {4, 0, 1537}, {7, 0, 1537}, {8, 0, 33001},
    {9, 0, 0}, {8, 1, 0}, {7, 2, 0}, {1, 0, 0}};

static bool active, started;

Core1Result ape_decode_probe_run(const Core1Bus *bus, uint32_t timeout_ms)
{
    if (active && bus->read(bus->context, CORE1_SHARED_COMMAND) == CORE1_COMMAND_STREAM) {
        bus->write(bus->context, CORE1_SHARED_COMMAND, APE_DECODE_COMMAND);
    }
    return core1_run(bus, timeout_ms);
}

Core1Result ape_decode_probe_stop(const Core1Bus *bus)
{
    if (active && !(bus->read(bus->context, 0x50020010u) & 2u) &&
        bus->read(bus->context, CORE1_SHARED_COMMAND) == APE_DECODE_COMMAND &&
        bus->read(bus->context, APE_DECODE_MAILBOX + offsetof(ApeDecodeMailbox, safe)) != 1) {
        board_fail_stop();
    }
    return core1_stop(bus);
}

static PROBE_CODE bool save_report(ApeDecodeReport *report)
{
    report->checksum = hash_update(HASH_START, report, offsetof(ApeDecodeReport, checksum));
    return hal_file_write_at(APE_DECODE_PATH, 0, report, sizeof *report);
}

static bool read_file(void *context, uint32_t offset, void *bytes, uint32_t length)
{
    return hal_file_read(*(HalFile *)context, offset, bytes, length);
}

static PROBE_CODE void copy_result(ApeDecodeResult *target, unsigned index)
{
    const volatile uint32_t *source =
        (const volatile uint32_t *)(uintptr_t)(APE_DECODE_REPORT +
                                               offsetof(ApeDecodeReport, cases) +
                                               index * sizeof *target);
    for (unsigned i = 0; i < sizeof *target / sizeof(uint32_t); i++) {
        uint32_t word = source[i];
        memcpy((uint8_t *)target + i * sizeof word, &word, sizeof word);
    }
}

static PROBE_CODE void run_case(Core1InputWriter *writer, ApeDecodeResult *result, unsigned index)
{
    ProbeCase test = CASES[index];
    char path[] = "/APEBENCH/T00.APE";
    path[11] = (char)('0' + test.fixture / 10);
    path[12] = (char)('0' + test.fixture % 10);
    HalFile file;
    if (!hal_file_open(&file, path)) {
        result->status = APE_DECODE_IO_ERROR;
        return;
    }
    core1_input_writer_open(writer, (FlacInput){read_file, &file, file.size});
    ApeDecodeMailbox *mailbox = (ApeDecodeMailbox *)(uintptr_t)APE_DECODE_MAILBOX;
    volatile ApeDecodeResult *shared =
        &((volatile ApeDecodeReport *)(uintptr_t)APE_DECODE_REPORT)->cases[index];
    mailbox->seek_sample = test.seek;
    uint32_t start = hal_clock_microseconds();
    uint32_t first = 0, cancelled_at = 0;
    bool have_first = false, cancelled = false, timed_out = false;
    __atomic_store_n(&mailbox->request, index + 1u, __ATOMIC_RELEASE);
    for (;;) {
        hal_system_keep_alive();
        uint32_t now = hal_clock_microseconds();
        uint32_t status = __atomic_load_n(&shared->status, __ATOMIC_ACQUIRE);
        if (!have_first && shared->samples) {
            first = now - start;
            have_first = true;
        }
        if (status == APE_DECODE_UNSAFE) {
            board_fail_stop();
        }
        if (status >= APE_DECODE_COMPLETE) {
            break;
        }
        bool trigger = (test.cancel == 1 && shared->hifi_jobs) ||
                       (test.cancel == 2 && shared->interim_polls >= 4);
        if (!cancelled && (trigger || now - start >= 15000000u)) {
            timed_out = !trigger;
            cancelled = true;
            cancelled_at = now;
            core1_input_writer_close(writer);
        }
        if (cancelled && now - cancelled_at >= 2000000u) {
            board_fail_stop();
        }
        if (!cancelled) {
            core1_input_writer_service(writer, 8192);
        }
    }
    uint32_t end = hal_clock_microseconds();
    if (__atomic_load_n(&mailbox->safe, __ATOMIC_ACQUIRE) != 1) {
        board_fail_stop();
    }
    copy_result(result, index);
    result->first_us = first;
    result->total_us = end - start;
    result->cancel_us = cancelled ? end - cancelled_at : 0;
    if (timed_out) {
        result->status = APE_DECODE_TIMEOUT;
    }
    core1_input_writer_close(writer);
    hal_file_close(&file);
}

static PROBE_CODE void run_once(void)
{
    if (hal_file_reserve(APE_DECODE_PATH, sizeof(ApeDecodeReport)) != HAL_RESERVE_CREATED) {
        return;
    }
    ApeDecodeReport report = {.magic = APE_DECODE_MAGIC,
                              .version = 1,
                              .state = APE_DECODE_RUNNING,
                              .count = APE_DECODE_CASES};
    if (!save_report(&report)) {
        return;
    }
    uint32_t previous_clock = hal_system_clock_mhz();
    if (!hal_system_set_clock_mhz(200)) {
        report.state = APE_DECODE_BOOT_ERROR;
        (void)save_report(&report);
        return;
    }
    report.clock_mhz = hal_system_clock_mhz();
    report.core1_mhz = report.clock_mhz;
    active = true;
    if (board_core1_start_stream(CORE1_PROGRAM_FLAC, 192000)) {
        Core1InputWriter writer;
        core1_input_writer_init(&writer, (Core1InputControl *)(uintptr_t)APE_DECODE_INPUT,
                                (uint8_t *)(uintptr_t)CORE1_STREAM_RING, CORE1_STREAM_RING_BYTES,
                                NULL, NULL);
        report.workspace_bytes =
            REG(APE_DECODE_REPORT + offsetof(ApeDecodeReport, workspace_bytes));
        for (unsigned i = 0; i < APE_DECODE_CASES; i++) {
            run_case(&writer, &report.cases[i], i);
            report.completed = i + 1;
            if (!save_report(&report)) {
                break;
            }
        }
        report.state =
            report.completed == APE_DECODE_CASES ? APE_DECODE_COMPLETE : APE_DECODE_IO_ERROR;
        board_core1_stop();
    } else {
        report.state = APE_DECODE_BOOT_ERROR;
    }
    active = false;
    (void)save_report(&report);
    (void)hal_system_set_clock_mhz(previous_clock);
}

void ape_decode_probe_app_start(void)
{
    if (!started) {
        started = true;
        if (board_resident_load()) {
            run_once();
        }
    }
    app_start();
}
