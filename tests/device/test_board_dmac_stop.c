#include <setjmp.h>
#include <stdint.h>

#include "../../src/platform/device/board/registers.h"
#include "check.h"

static uint32_t fake_read(uint32_t address);
static void fake_write(uint32_t address, uint32_t value);
#define register_read fake_read
#define register_write fake_write
#include "../../src/platform/device/board/dmac.c"
#undef register_read
#undef register_write

static jmp_buf failure;
static uint32_t enabled;
static uint32_t cfg;
static uint32_t source;
static uint32_t now;
static int reads_before_stop;
static bool stopping;

static uint32_t fake_read(uint32_t address)
{
    if (address == DMAC_CHANNEL_ENABLE) {
        if (stopping && reads_before_stop > 0 && --reads_before_stop == 0) {
            enabled = 0;
        }
        return enabled;
    }
    if (address == CHANNEL_CFG_LOW) {
        return cfg | CFG_FIFO_EMPTY;
    }
    return address == CHANNEL_SAR ? source : 0;
}

static void fake_write(uint32_t address, uint32_t value)
{
    if (address == DMAC_CHANNEL_ENABLE) {
        if (value & CHANNEL_BIT) {
            enabled = CHANNEL_BIT;
        } else {
            stopping = true;
            if (reads_before_stop == 0) {
                enabled = 0;
            }
        }
    } else if (address == CHANNEL_CFG_LOW) {
        cfg = value;
    } else if (address == CHANNEL_SAR) {
        source = value;
    }
}

uint32_t hal_clock_milliseconds(void)
{
    return now++;
}

_Noreturn void board_fail_stop(void)
{
    longjmp(failure, 1);
}

static void start_dma(int delayed_reads)
{
    enabled = cfg = source = now = 0;
    stopping = false;
    reads_before_stop = delayed_reads;
    DmaItem item = {.source = 0x1234u};
    CHECK(dmac_start_loop(&item));
}

static void immediate_stop_releases_dma(void)
{
    start_dma(0);
    dmac_stop();
    CHECK(!dmac_running());
    CHECK_EQUAL(0u, dmac_source());
}

static void delayed_stop_releases_dma(void)
{
    start_dma(4);
    dmac_stop();
    CHECK(!dmac_running());
    CHECK_EQUAL(0u, dmac_source());
}

static void timeout_does_not_return_or_publish_idle(void)
{
    start_dma(-1);
    if (setjmp(failure) == 0) {
        dmac_stop();
        CHECK(false);
        return;
    }
    CHECK(dmac_running());
    CHECK_EQUAL(0x1234u, dmac_source());
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(immediate_stop_releases_dma),
        TEST_CASE(delayed_stop_releases_dma),
        TEST_CASE(timeout_does_not_return_or_publish_idle),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
