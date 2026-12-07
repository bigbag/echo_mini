#include <setjmp.h>
#include <stdint.h>

#include "../../platform/device/board/registers.h"
#include "check.h"

static uint32_t fake_read(uint32_t address);
static void fake_write(uint32_t address, uint32_t value);
#define register_read fake_read
#define register_write fake_write
#include "../../platform/device/board/core1.c"
#undef register_read
#undef register_write

#define TEST_PMU_POWER 0x5002000Cu
#define TEST_PMU_STATUS 0x50020010u

static jmp_buf failure;
static uint32_t power;
static uint32_t now;
static bool stuck;

static uint32_t fake_read(uint32_t address)
{
    if (address == TEST_PMU_POWER) {
        return power;
    }
    if (address == TEST_PMU_STATUS) {
        return stuck ? power ^ 2u : power;
    }
    return 0;
}

static void fake_write(uint32_t address, uint32_t value)
{
    if (address == TEST_PMU_POWER) {
        power = value;
    }
}

void board_delay_ms(uint32_t milliseconds)
{
    now += milliseconds;
}

uint32_t hal_clock_milliseconds(void)
{
    return now++;
}

void board_start_record_step(HalStartStep step)
{
    (void)step;
}

void board_start_record_step_done(void)
{
}

_Noreturn void board_fail_stop(void)
{
    longjmp(failure, 1);
}

static void successful_stop_publishes_idle(void)
{
    power = now = 0;
    stuck = false;
    streaming = true;
    board_core1_stop();
    CHECK(!board_core1_streaming());
    CHECK_EQUAL(2u, power & 2u);
}

static void failed_stop_does_not_return_or_publish_idle(void)
{
    power = now = 0;
    stuck = true;
    streaming = true;
    if (setjmp(failure) == 0) {
        board_core1_stop();
        CHECK(false);
        return;
    }
    CHECK(board_core1_streaming());
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(successful_stop_publishes_idle),
        TEST_CASE(failed_stop_does_not_return_or_publish_idle),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
