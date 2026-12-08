#include "device/core1_input.h"

#include <string.h>

static uint32_t load(const uint32_t *value)
{
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static void store(uint32_t *destination, uint32_t value)
{
    __atomic_store_n(destination, value, __ATOMIC_RELEASE);
}

static void wake(Core1InputWriter *writer)
{
    if (writer->wake) {
        writer->wake(writer->wake_context);
    }
}

void core1_input_writer_init(Core1InputWriter *writer, Core1InputControl *control, uint8_t *window,
                             uint32_t capacity, void (*notify)(void *), void *wake_context)
{
    *writer = (Core1InputWriter){.control = control,
                                 .window = window,
                                 .capacity = capacity,
                                 .wake = notify,
                                 .wake_context = wake_context};
}

void core1_input_writer_open(Core1InputWriter *writer, FlacInput input)
{
    Core1InputControl *control = writer->control;
    store(&control->generation, 0);
    writer->input = input;
    writer->sequence = load(&control->request_sequence);
    writer->requested = false;
    writer->available = 0;
    if (++writer->generation == 0) {
        ++writer->generation;
    }
    store(&control->size, input.size);
    store(&control->available, 0);
    store(&control->error, !input.read || !writer->window || !writer->capacity);
    store(&control->generation, writer->generation);
    wake(writer);
}

void core1_input_writer_close(Core1InputWriter *writer)
{
    store(&writer->control->generation, 0);
    writer->requested = false;
    wake(writer);
}

void core1_input_writer_service(Core1InputWriter *writer, uint32_t budget)
{
    Core1InputControl *control = writer->control;
    if (load(&control->generation) != writer->generation || !writer->generation ||
        load(&control->error)) {
        return;
    }
    uint32_t sequence = load(&control->request_sequence);
    if (sequence != writer->sequence && load(&control->request_generation) == writer->generation) {
        writer->sequence = sequence;
        writer->offset = load(&control->request_offset);
        writer->available = 0;
        writer->requested = true;
        store(&control->available, 0);
        store(&control->acknowledgement, sequence);
        wake(writer);
    }
    if (!writer->requested || !budget || writer->offset >= writer->input.size ||
        writer->available >= writer->capacity) {
        return;
    }
    uint32_t remaining = writer->input.size - writer->offset;
    if (remaining > writer->capacity) {
        remaining = writer->capacity;
    }
    if (writer->available >= remaining) {
        return;
    }
    uint32_t count = remaining - writer->available;
    if (count > budget) {
        count = budget;
    }
    if (!writer->input.read(writer->input.context, writer->offset + writer->available,
                            writer->window + writer->available, count)) {
        store(&control->error, 1);
        wake(writer);
        return;
    }
    writer->available += count;
    store(&control->available, writer->available);
    wake(writer);
}

void core1_input_reader_init(Core1InputReader *reader, Core1InputControl *control,
                             const uint8_t *window, uint32_t capacity, void (*wait)(void *),
                             void *wait_context)
{
    *reader = (Core1InputReader){.control = control,
                                 .window = window,
                                 .capacity = capacity,
                                 .generation = load(&control->generation),
                                 .sequence = load(&control->request_sequence),
                                 .wait = wait,
                                 .wait_context = wait_context};
}

bool core1_input_cancelled(void *context)
{
    Core1InputReader *reader = context;
    return !reader->generation || load(&reader->control->generation) != reader->generation;
}

size_t core1_input_read(void *context, uint32_t offset, uint8_t *destination, size_t length)
{
    Core1InputReader *reader = context;
    Core1InputControl *control = reader->control;
    size_t copied = 0;
    if (!reader->window || !reader->capacity || core1_input_cancelled(reader)) {
        return 0;
    }
    uint32_t size = load(&control->size);
    if (offset >= size) {
        return 0;
    }
    if (length > size - offset) {
        length = size - offset;
    }
    while (copied < length) {
        if (core1_input_cancelled(reader) || load(&control->error)) {
            break;
        }
        uint32_t position = offset + (uint32_t)copied;
        if (!reader->requested || position < reader->offset ||
            position - reader->offset >= reader->capacity) {
            reader->offset = position;
            reader->requested = true;
            reader->sequence++;
            store(&control->request_generation, reader->generation);
            store(&control->request_offset, position);
            store(&control->request_sequence, reader->sequence);
        }
        uint32_t available = 0;
        if (load(&control->acknowledgement) == reader->sequence) {
            available = load(&control->available);
        }
        uint32_t index = position - reader->offset;
        if (available > index) {
            size_t count = available - index;
            if (count > length - copied) {
                count = length - copied;
            }
            if (core1_input_cancelled(reader)) {
                break;
            }
            memcpy(destination + copied, reader->window + index, count);
            copied += count;
        } else if (reader->wait) {
            reader->wait(reader->wait_context);
        }
    }
    return copied;
}
