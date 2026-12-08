#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "device/core1_input.h"

typedef struct {
    Core1InputControl control;
    Core1InputWriter writer;
    Core1InputReader reader;
    uint8_t window[4];
    unsigned calls;
    unsigned fail_on_call;
    unsigned waits;
    bool fail;
    bool cancel;
    bool replace_during_read;
    uint32_t last_offset;
    uint32_t last_length;
} Fixture;

static bool source_read(void *context, uint32_t offset, void *buffer, uint32_t length)
{
    Fixture *f = context;
    f->calls++;
    f->last_offset = offset;
    f->last_length = length;
    if (f->fail || (f->fail_on_call && f->calls == f->fail_on_call)) {
        return false;
    }
    if (f->replace_during_read) {
        f->replace_during_read = false;
        f->control.request_generation = f->reader.generation;
        f->control.request_offset = 10;
        f->control.request_sequence++;
    }
    for (uint32_t i = 0; i < length; i++) {
        ((uint8_t *)buffer)[i] = (uint8_t)(offset + i);
    }
    return true;
}

static void wait_for_writer(void *context)
{
    Fixture *f = context;
    assert(++f->waits < 100);
    if (f->cancel) {
        core1_input_writer_close(&f->writer);
    } else {
        core1_input_writer_service(&f->writer, 2);
    }
}

static void setup(Fixture *f, uint32_t size)
{
    memset(f, 0, sizeof *f);
    core1_input_writer_init(&f->writer, &f->control, f->window, sizeof f->window, NULL, NULL);
    core1_input_writer_open(&f->writer, (FlacInput){source_read, f, size});
    core1_input_reader_init(&f->reader, &f->control, f->window, sizeof f->window, wait_for_writer,
                            f);
}

static void read_windows(void)
{
    Fixture f;
    uint8_t out[16];
    setup(&f, 11);
    assert(core1_input_read(&f.reader, 2, out, 8) == 8);
    assert(memcmp(out, "\2\3\4\5\6\7\10\11", 8) == 0);
    assert(core1_input_read(&f.reader, 1, out, 5) == 5);
    assert(memcmp(out, "\1\2\3\4\5", 5) == 0);
    assert(core1_input_read(&f.reader, 9, out, sizeof out) == 2);
    assert(out[0] == 9 && out[1] == 10);
    assert(core1_input_read(&f.reader, 11, out, 1) == 0);
    assert(!core1_input_cancelled(&f.reader));
}

static void bounds_and_budget(void)
{
    Fixture f;
    uint8_t out[8];
    setup(&f, UINT32_MAX);
    assert(core1_input_read(&f.reader, UINT32_MAX - 2, out, sizeof out) == 2);
    assert(out[0] == 0xfd && out[1] == 0xfe);
    assert(f.last_offset == UINT32_MAX - 2 && f.last_length == 2);
    assert(core1_input_read(&f.reader, UINT32_MAX, out, 1) == 0);
    setup(&f, 16);
    f.control.request_generation = f.reader.generation;
    f.control.request_offset = 3;
    f.control.request_sequence = 1;
    core1_input_writer_service(&f.writer, 0);
    assert(f.calls == 0);
    core1_input_writer_service(&f.writer, 1);
    assert(f.calls == 1 && f.last_offset == 3 && f.last_length == 1);
    core1_input_writer_service(&f.writer, 2);
    assert(f.calls == 2 && f.last_offset == 4 && f.last_length == 2);
}

static void cancellation_and_error(void)
{
    Fixture f;
    uint8_t out[8];
    setup(&f, 10);
    f.cancel = true;
    assert(core1_input_read(&f.reader, 0, out, 3) == 0);
    assert(core1_input_cancelled(&f.reader));
    setup(&f, 10);
    f.fail = true;
    assert(core1_input_read(&f.reader, 0, out, 3) == 0);
    assert(f.calls == 1);
    assert(core1_input_read(&f.reader, 0, out, 3) == 0);
    setup(&f, 10);
    memset(out, 0xa5, sizeof out);
    f.fail_on_call = 2;
    assert(core1_input_read(&f.reader, 0, out, 4) == 2);
    assert(out[0] == 0 && out[1] == 1 && out[2] == 0xa5);
}

static void generations_and_replacement(void)
{
    Fixture f;
    uint8_t out[8];
    setup(&f, 20);
    uint32_t old = f.reader.generation;
    core1_input_writer_close(&f.writer);
    core1_input_writer_open(&f.writer, (FlacInput){source_read, &f, 20});
    f.control.request_generation = old;
    f.control.request_offset = 4;
    f.control.request_sequence = 1;
    core1_input_writer_service(&f.writer, 4);
    assert(f.calls == 0);
    assert(core1_input_read(&f.reader, 0, out, 1) == 0);
    core1_input_reader_init(&f.reader, &f.control, f.window, sizeof f.window, wait_for_writer, &f);
    assert(core1_input_read(&f.reader, 0, out, 1) == 1 && out[0] == 0);

    assert(core1_input_read(&f.reader, 10, out, 4) == 4);
    assert(memcmp(out, "\12\13\14\15", 4) == 0);
    assert(core1_input_read(&f.reader, 0, out, 4) == 4);
    assert(memcmp(out, "\0\1\2\3", 4) == 0);
}
static void request_during_prefetch(void)
{
    Fixture f;
    uint8_t out[4];
    setup(&f, 20);
    assert(core1_input_read(&f.reader, 0, out, 1) == 1);
    f.replace_during_read = true;
    core1_input_writer_service(&f.writer, 1);
    assert(f.control.acknowledgement != f.control.request_sequence);
    core1_input_writer_service(&f.writer, 4);
    assert(f.control.acknowledgement == f.control.request_sequence);
    assert(memcmp(f.window, "\12\13\14\15", 4) == 0);
}

int main(void)
{
    read_windows();
    bounds_and_budget();
    cancellation_and_error();
    generations_and_replacement();
    request_during_prefetch();
    return 0;
}
