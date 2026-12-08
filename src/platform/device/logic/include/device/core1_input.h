#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "codec/flac.h"

typedef struct Core1InputControl {
    uint32_t generation;
    uint32_t size;
    uint32_t request_generation;
    uint32_t request_sequence;
    uint32_t request_offset;
    uint32_t acknowledgement;
    uint32_t available;
    uint32_t error;
} Core1InputControl;

typedef struct Core1InputWriter {
    Core1InputControl *control;
    uint8_t *window;
    uint32_t capacity;
    FlacInput input;
    uint32_t generation;
    uint32_t sequence;
    uint32_t offset;
    uint32_t available;
    bool requested;
    void (*wake)(void *);
    void *wake_context;
} Core1InputWriter;

typedef struct Core1InputReader {
    Core1InputControl *control;
    const uint8_t *window;
    uint32_t capacity;
    uint32_t generation;
    uint32_t sequence;
    uint32_t offset;
    bool requested;
    void (*wait)(void *);
    void *wait_context;
} Core1InputReader;

void core1_input_writer_init(Core1InputWriter *writer, Core1InputControl *control, uint8_t *window,
                             uint32_t capacity, void (*wake)(void *), void *wake_context);
void core1_input_writer_open(Core1InputWriter *writer, FlacInput input);
void core1_input_writer_close(Core1InputWriter *writer);
void core1_input_writer_service(Core1InputWriter *writer, uint32_t budget);
void core1_input_reader_init(Core1InputReader *reader, Core1InputControl *control,
                             const uint8_t *window, uint32_t capacity, void (*wait)(void *),
                             void *wait_context);
size_t core1_input_read(void *context, uint32_t offset, uint8_t *destination, size_t length);
bool core1_input_cancelled(void *context);
