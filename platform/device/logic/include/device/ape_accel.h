#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "device/core1_control.h"

enum {
    APE_ACCEL_CHUNK = 256,
    APE_ACCEL_POLL_LIMIT = 400000
};

typedef enum {
    APE_ACCEL_OK,
    APE_ACCEL_TIMEOUT,
    APE_ACCEL_UNSAFE,
    APE_ACCEL_INVALID,
    APE_ACCEL_DMA_ERROR
} ApeAccelResult;

typedef struct {
    const Core1Bus *bus;
    uint32_t config;
    bool powered, frame_ready, unsafe;
} ApeAccel;

ApeAccelResult ape_accel_open(ApeAccel *accel, const Core1Bus *bus, uint16_t compression);
ApeAccelResult ape_accel_frame(ApeAccel *accel);
ApeAccelResult ape_accel_apply(ApeAccel *accel, unsigned channel, uint32_t address, unsigned count);
ApeAccelResult ape_accel_close(ApeAccel *accel);
