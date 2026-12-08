#include "device/ape_accel.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define DMA 0x01070000u
#define CHEN (DMA + 0x3A0u)

enum {
    NORMAL,
    RX_ONLY,
    ERROR,
    STUCK,
    RESET_RECOVERS
};
typedef struct {
    uint32_t address[64], value[64], channels, raw, mode, polls, writes, count;
    bool started, gated;
} Model;

static uint32_t *reg(Model *m, uint32_t address)
{
    for (unsigned i = 0; i < m->count; i++) {
        if (m->address[i] == address) {
            return &m->value[i];
        }
    }
    assert(m->count < 64);
    m->address[m->count] = address;
    return &m->value[m->count++];
}

static uint32_t read_reg(void *context, uint32_t address)
{
    Model *m = context;
    if (address == CHEN) {
        return m->channels;
    }
    if (address == DMA + 0x2E0u) {
        return m->started && m->mode == ERROR ? 2 : 0;
    }
    if (address == DMA + 0x2C0u) {
        if (m->started) {
            m->polls++;
            m->raw = 1;
            if (m->mode == NORMAL && m->polls >= 5) {
                m->raw = 3;
                m->channels = 0;
                m->started = false;
            }
        }
        return m->raw;
    }
    return *reg(m, address);
}

static void write_reg(void *context, uint32_t address, uint32_t value)
{
    Model *m = context;
    m->writes++;
    *reg(m, address) = value;
    if (address == CHEN) {
        if (value == 0x300) {
            if (!m->started || (m->mode != STUCK && m->mode != RESET_RECOVERS)) {
                m->channels = 0;
            }
        } else {
            m->channels |= value & 3;
            if (m->channels == 3) {
                m->started = true;
            }
        }
    }
    if (address == DMA + 0x338u) {
        m->raw &= ~value;
    }
    if (address == 0x401800CCu && value == 0x00800080u && m->mode != STUCK) {
        m->channels = 0;
        m->started = false;
    }
    if ((address == 0x4018008Cu && value == 0x02000200u) ||
        (address == 0x40180090u && value == 0x08000800u)) {
        assert(m->channels == 0);
        m->gated = true;
    }
}

static void delay(void *context, uint32_t ms)
{
    (void)context;
    assert(ms == 1);
}

static void transfer(unsigned mode, ApeAccelResult expected)
{
    Model model = {.mode = mode};
    Core1Bus bus = {read_reg, write_reg, delay, NULL, &model};
    ApeAccel accel = {0};
    assert(ape_accel_open(&accel, &bus, 5000) == APE_ACCEL_OK);
    assert(ape_accel_frame(&accel) == APE_ACCEL_OK);
    assert(ape_accel_apply(&accel, 1, 0x01030000u, 256) == expected);
    if (mode == NORMAL) {
        assert(model.polls == 5);
        assert(ape_accel_frame(&accel) == APE_ACCEL_OK);
        assert(ape_accel_close(&accel) == APE_ACCEL_OK);
    }
    if (mode == STUCK) {
        assert(accel.powered && !accel.frame_ready && !model.gated);
        assert(ape_accel_apply(&accel, 0, 0x01030000u, 1) == APE_ACCEL_INVALID);
        model.channels = 0;
        assert(ape_accel_frame(&accel) == APE_ACCEL_INVALID);
        assert(ape_accel_close(&accel) == APE_ACCEL_UNSAFE);
        assert(ape_accel_open(&accel, &bus, 5000) == APE_ACCEL_INVALID);
    } else {
        assert(!accel.powered && model.gated && model.channels == 0);
    }
}

int main(void)
{
    transfer(NORMAL, APE_ACCEL_OK);
    transfer(RX_ONLY, APE_ACCEL_TIMEOUT);
    transfer(ERROR, APE_ACCEL_DMA_ERROR);
    transfer(STUCK, APE_ACCEL_UNSAFE);
    transfer(RESET_RECOVERS, APE_ACCEL_TIMEOUT);
    Model model = {0};
    Core1Bus bus = {read_reg, write_reg, delay, NULL, &model};
    ApeAccel accel = {0};
    const uint16_t invalid[] = {0, 1000, 1999, 2001, 6000};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        assert(ape_accel_open(&accel, &bus, invalid[i]) == APE_ACCEL_INVALID);
    }
    assert(model.writes == 0);
    const uint16_t levels[] = {2000, 3000, 4000, 5000, 2000};
    for (unsigned i = 0; i < sizeof levels / sizeof *levels; i++) {
        assert(ape_accel_open(&accel, &bus, levels[i]) == APE_ACCEL_OK);
        assert(ape_accel_apply(&accel, 0, 0x01030000u, 1) == APE_ACCEL_INVALID);
        assert(ape_accel_frame(&accel) == APE_ACCEL_OK);
        unsigned before = model.writes;
        assert(ape_accel_apply(&accel, 2, 0x01030000u, 1) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0x01030000u, 0) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0x01030000u, 257) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0x01030001u, 1) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0x01020000u, 1) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0x01060000u, 1) == APE_ACCEL_INVALID);
        assert(ape_accel_apply(&accel, 0, 0xFFFFFFFCu, 1) == APE_ACCEL_INVALID);
        assert(model.writes == before);
        assert(ape_accel_close(&accel) == APE_ACCEL_OK);
    }
    puts("APE DMA checks passed: delayed TX, timeout, bus error, reset recovery, unsafe stop, "
         "bounds, reconfiguration");
}
