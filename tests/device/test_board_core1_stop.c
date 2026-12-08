#include <setjmp.h>
#include <stdint.h>

#include "../../src/platform/device/board/registers.h"
#include "check.h"

static uint32_t fake_read(uint32_t address);
static void fake_write(uint32_t address, uint32_t value);
#define register_read fake_read
#define register_write fake_write
#include "../../src/platform/device/board/core1.c"
#undef register_read
#undef register_write

#define TEST_PMU_POWER 0x5002000Cu
#define TEST_PMU_STATUS 0x50020010u

static jmp_buf failure;
static uint32_t power;
static uint32_t now;
static bool stuck;
static uint32_t stop_request;
static uint32_t stop_ack;
static bool ack_stop;
static bool input_cancelled;

static uint32_t fake_read(uint32_t address)
{
    if (address == TEST_PMU_POWER) {
        return power;
    }
    if (address == TEST_PMU_STATUS) {
        return stuck ? power ^ 2u : power;
    }
    if (address == CORE1_STREAM_CONTROL + offsetof(StreamControl, stop_request)) {
        return stop_request;
    }
    if (address == CORE1_STREAM_CONTROL + offsetof(StreamControl, stop_ack)) {
        if (ack_stop) {
            stop_ack = stop_request;
        }
        return stop_ack;
    }
    return 0;
}

static void fake_write(uint32_t address, uint32_t value)
{
    if (address == TEST_PMU_POWER) {
        if (streaming_program == CORE1_PROGRAM_APE) {
            CHECK_EQUAL(stop_request, stop_ack);
        }
        power = value;
    }
    if (address == CORE1_STREAM_CONTROL + offsetof(StreamControl, stop_request)) {
        stop_request = value;
    }
    if (address == CORE1_INPUT_CONTROL + offsetof(Core1InputControl, generation) && value == 0) {
        input_cancelled = true;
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

void hal_system_keep_alive(void)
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

static void ape_stop_waits_for_the_filter_before_power_down(void)
{
    power = now = stop_request = stop_ack = 0;
    stuck = input_cancelled = false;
    streaming = ack_stop = true;
    streaming_program = CORE1_PROGRAM_APE;
    board_core1_stop();
    CHECK(input_cancelled);
    CHECK_EQUAL(1u, stop_ack);
    CHECK(!board_core1_streaming());
    CHECK_EQUAL(2u, power & 2u);
}

static void an_unconfirmed_filter_stop_does_not_power_down_or_publish_idle(void)
{
    power = now = stop_request = stop_ack = 0;
    stuck = ack_stop = input_cancelled = false;
    streaming = true;
    streaming_program = CORE1_PROGRAM_APE;
    if (setjmp(failure) == 0) {
        board_core1_stop();
        CHECK(false);
        return;
    }
    CHECK(input_cancelled);
    CHECK(board_core1_streaming());
    CHECK_EQUAL(0u, power);
    CHECK_EQUAL(0u, stop_ack);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(successful_stop_publishes_idle),
        TEST_CASE(failed_stop_does_not_return_or_publish_idle),
        TEST_CASE(ape_stop_waits_for_the_filter_before_power_down),
        TEST_CASE(an_unconfirmed_filter_stop_does_not_power_down_or_publish_idle),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
