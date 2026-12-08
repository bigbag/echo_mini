#include <assert.h>
#include <setjmp.h>

#include "../../tools/ape_probe/ape_decode_host.c"

static jmp_buf fail_stop;
static uint32_t command, safe, power_status;
static unsigned runs, stops, shared_reads;

static uint32_t read_register(void *context, uint32_t address)
{
    (void)context;
    if (address == 0x50020010u) {
        return power_status;
    }
    shared_reads++;
    if (address == CORE1_SHARED_COMMAND) {
        return command;
    }
    assert(address == APE_DECODE_MAILBOX + offsetof(ApeDecodeMailbox, safe));
    return safe;
}

static void write_register(void *context, uint32_t address, uint32_t value)
{
    (void)context;
    assert(address == CORE1_SHARED_COMMAND);
    command = value;
}

Core1Result core1_run(const Core1Bus *bus, uint32_t timeout_ms)
{
    (void)bus;
    assert(timeout_ms == 10);
    runs++;
    return CORE1_OK;
}

Core1Result core1_stop(const Core1Bus *bus)
{
    (void)bus;
    stops++;
    return CORE1_OK;
}

_Noreturn void board_fail_stop(void)
{
    longjmp(fail_stop, 1);
}

int main(void)
{
    Core1Bus bus = {read_register, write_register, NULL, NULL, NULL};
    command = CORE1_COMMAND_STREAM;
    assert(ape_decode_probe_run(&bus, 10) == CORE1_OK);
    assert(command == CORE1_COMMAND_STREAM && runs == 1);
    active = true;
    command = CORE1_COMMAND_ACCEL;
    assert(ape_decode_probe_run(&bus, 10) == CORE1_OK);
    assert(command == CORE1_COMMAND_ACCEL && runs == 2);
    assert(ape_decode_probe_stop(&bus) == CORE1_OK && stops == 1);
    command = CORE1_COMMAND_STREAM;
    assert(ape_decode_probe_run(&bus, 10) == CORE1_OK);
    assert(command == APE_DECODE_COMMAND && runs == 3);
    if (setjmp(fail_stop) == 0) {
        (void)ape_decode_probe_stop(&bus);
        assert(!"unsafe memory was released");
    }
    assert(stops == 1);
    safe = 1;
    assert(ape_decode_probe_stop(&bus) == CORE1_OK && stops == 2);
    safe = 0;
    power_status = 2;
    unsigned before = shared_reads;
    assert(ape_decode_probe_stop(&bus) == CORE1_OK && stops == 3);
    assert(shared_reads == before);
    active = false;
    power_status = 0;
    assert(ape_decode_probe_stop(&bus) == CORE1_OK && stops == 4);
    return 0;
}
