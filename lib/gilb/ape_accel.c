/* Register sequence: GILB 2af2ecd84ed3a8aab8cac5dd0cede3684cb5189b,
 * firmware/coreb/b_hifi_ape.c and b_hifi.c (GPL-3.0). */
#include "device/ape_accel.h"

#define HIFI 0x01060000u
#define DMA 0x01070000u
#define CHEN (DMA + 0x3A0u)
#define RAW_TFR (DMA + 0x2C0u)
#define RAW_ERR (DMA + 0x2E0u)
#define GATE_HIFI 0x4018008Cu
#define GATE_DMA 0x40180090u
#define RESET_HIFI 0x401800C8u
#define RESET_DMA 0x401800CCu

static uint32_t read_reg(const ApeAccel *a, uint32_t reg)
{
    return a->bus->read(a->bus->context, reg);
}

static void write_reg(const ApeAccel *a, uint32_t reg, uint32_t value)
{
    a->bus->write(a->bus->context, reg, value);
}

static void barrier(void)
{
#ifdef __arm__
    __asm__ volatile("dsb" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
}

static void reset(const ApeAccel *a)
{
    write_reg(a, RESET_DMA, 0x00800080u);
    write_reg(a, RESET_HIFI, 0x00080008u);
    a->bus->delay_ms(a->bus->context, 1);
}

ApeAccelResult ape_accel_close(ApeAccel *a)
{
    a->frame_ready = false;
    if (a->unsafe) {
        return APE_ACCEL_UNSAFE;
    }
    if (!a->powered) {
        return APE_ACCEL_OK;
    }
    write_reg(a, CHEN, 0x300u);
    unsigned left = APE_ACCEL_POLL_LIMIT;
    while ((read_reg(a, CHEN) & 3u) && --left)
        ;
    reset(a);
    barrier();
    if (read_reg(a, CHEN) & 3u) {
        a->unsafe = true;
        return APE_ACCEL_UNSAFE;
    }
    write_reg(a, GATE_HIFI, 0x02000200u);
    write_reg(a, GATE_DMA, 0x08000800u);
    a->powered = false;
    return APE_ACCEL_OK;
}

ApeAccelResult ape_accel_open(ApeAccel *a, const Core1Bus *bus, uint16_t compression)
{
    static const uint32_t configs[] = {0x840B0000u, 0x900B0000u, 0xA80AD000u, 0xC40BDF00u};
    if (a->powered || a->unsafe || compression < 2000 || compression > 5000 || compression % 1000) {
        return APE_ACCEL_INVALID;
    }
    a->bus = bus;
    a->config = configs[compression / 1000 - 2];
    a->powered = true;
    a->frame_ready = false;
    write_reg(a, GATE_HIFI, 0x02000000u);
    write_reg(a, GATE_DMA, 0x08000000u);
    reset(a);
    if (read_reg(a, CHEN) & 3u) {
        a->unsafe = true;
        return APE_ACCEL_UNSAFE;
    }
    write_reg(a, RESET_DMA, 0x00800000u);
    write_reg(a, RESET_HIFI, 0x00080000u);
    return APE_ACCEL_OK;
}

static void set_config(const ApeAccel *a)
{
    write_reg(a, HIFI + 0x20u, 0x80000000u);
    uint32_t value = a->config;
    if (value != 0x840B0000u) {
        value = read_reg(a, HIFI + 0x20u) | (value & 0x7FFFFFFFu);
    }
    write_reg(a, HIFI + 0x20u, value);
}

ApeAccelResult ape_accel_frame(ApeAccel *a)
{
    if (!a->powered || a->unsafe || (read_reg(a, CHEN) & 3u)) {
        return APE_ACCEL_INVALID;
    }
    write_reg(a, HIFI + 0x0Cu, 4096u << 15);
    set_config(a);
    write_reg(a, HIFI + 0x20u, read_reg(a, HIFI + 0x20u) | 0x00200000u);
    write_reg(a, HIFI + 0x10u, 3u);
    write_reg(a, HIFI, 0x01080108u);
    write_reg(a, HIFI + 4u, 0x00830083u);
    write_reg(a, HIFI + 0x0Cu, (4096u << 15) | 3u);
    a->frame_ready = true;
    return APE_ACCEL_OK;
}

static void dma_start(const ApeAccel *a, unsigned ch, uint32_t address, unsigned count)
{
    uint32_t base = DMA + ch * 0x58u;
    write_reg(a, DMA + 0x338u, 1u << ch);
    write_reg(a, DMA + 0x358u, 1u << ch);
    write_reg(a, DMA + 0x310u, 0x100u << ch);
    write_reg(a, DMA + 0x330u, 0x100u << ch);
    write_reg(a, base, ch ? address : HIFI + 0xA0u);
    write_reg(a, base + 8u, ch ? HIFI + 0x40u : address);
    write_reg(a, base + 0x40u, ch ? 0x800u : 0x400u);
    write_reg(a, base + 0x44u, ch ? 0x807u : 7u);
    write_reg(a, base + 0x18u, ch ? 0x02109125u : 0x00A09425u);
    write_reg(a, base + 0x1Cu, count);
    write_reg(a, base + 0x10u, 0);
    write_reg(a, DMA + 0x398u, 1);
    barrier();
    write_reg(a, CHEN, 0x101u << ch);
}

ApeAccelResult ape_accel_apply(ApeAccel *a, unsigned channel, uint32_t address, unsigned count)
{
    if (!a->frame_ready || channel > 1 || count == 0 || count > APE_ACCEL_CHUNK || (address & 3u) ||
        address < CORE1_SHARED_BASE + CORE1_SHARED_BYTES || address > HIFI - count * 4u) {
        return APE_ACCEL_INVALID;
    }
    uint32_t fun = (uint32_t)channel << 29 | count << 15;
    write_reg(a, HIFI + 0x0Cu, fun);
    set_config(a);
    write_reg(a, HIFI + 0x0Cu, fun | 3u);
    dma_start(a, 1, address, count);
    dma_start(a, 0, address, count);
    ApeAccelResult result = APE_ACCEL_TIMEOUT;
    for (unsigned left = APE_ACCEL_POLL_LIMIT; left; left--) {
        if (read_reg(a, RAW_ERR) & 3u) {
            result = APE_ACCEL_DMA_ERROR;
            break;
        }
        if ((read_reg(a, RAW_TFR) & 3u) == 3u && !(read_reg(a, CHEN) & 3u)) {
            barrier();
            write_reg(a, DMA + 0x338u, 3u);
            return APE_ACCEL_OK;
        }
    }
    return ape_accel_close(a) == APE_ACCEL_OK ? result : APE_ACCEL_UNSAFE;
}
