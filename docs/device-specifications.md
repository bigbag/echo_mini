# Echo Mini hardware

A short map of the Echo Mini hardware used by Echo Mini Player. Code lives in `../src/platform/device`. Much of this work comes from the [ReChord](https://github.com/brnomt/ReChord) project. Source code describes firmware behavior; it does not by itself prove the behavior on every player.

## Chip and memory

- Rockchip RKnano with two Cortex-M3 cores. Core 0 runs the application. Core 1 loads a decoder image on demand: MP3, FLAC, AAC, Opus, or Vorbis. The FLAC image also handles ALAC, QOA, and APE.
- Core 0 data RAM: `0x03004000`–`0x0304C000`. Code runs from `0x03050000` (about 157 KB).
- High RAM: `0x0307A000`–`0x0309EFFF` (148 KB). USB sessions and update code borrow this memory after audio stops.
- Core 1 RAM: `0x01000000`–`0x0105FFFF` (384 KB). Audio decoders use it.
- The boot ROM starts the cores at 24 MHz. Echo Mini Player switches the PLL to 96 or 200 MHz.

## Display and keys

- 320 × 170 RGB565 panel with its own image memory, so there is no framebuffer. Two panel variants exist, each with its own init sequence.
- Backlight runs from a 10 kHz PWM on GPIO2.4.
- Play/pause, menu, back and the volume rocker sit on a resistor ladder read through the ADC. Power is a separate input.

## Storage

- The 8 GB model has eMMC on the DW-MMC controller. Its layout starts with the ID block, firmware slot 1, firmware slot 2, and SAVE block, followed by the FAT32 user volume. The updater does not write the ID block, SAVE block, or the gap between them. The ID block gives the firmware-area size. The layout reader initially places slot 2 halfway through that area and can find a different slot 2 position from existing headers. One measured unit had a 68 MiB area and 34 MiB slots. A report of `E6/30` indicates a 60 MiB area on some 8 GB players, so a slot there is smaller than the stock 32 MiB image.
- Each slot holds the first 5 MiB of an Echo Mini Player firmware image. On the measured unit, slot 1 is at rockusb sector 0 and slot 2 at rockusb sector 69632. Check the layout on your player before a direct write (see [flashing](flashing.md)).
- The microSD slot uses the same kind of controller, with card detect. Echo Mini Player reads and writes FAT16, FAT32 and exFAT.

## Audio

- Cirrus Logic CS43131 DAC, set up over I2C0, fed by I2S1 through DMA from a ring in data RAM.
- 3.5 mm and 4.4 mm outputs. GPIO0.13 high means a 3.5 mm plug. GPIO2.8 low means a 4.4 mm plug.
- An LPC accelerator next to core 1 speeds up FLAC decoding.

## Clock

- Some units carry a PCF8563 or compatible clock chip. Echo Mini Player drives it on I2C1 at `0x40050000`: SDA on GPIO2.12, SCL on GPIO2.13, group C, 100 kHz. Driver: `../src/platform/device/board/rtc.c`.
- Registers use the PCF8563 map. Second register `0x02` bit 7 (VL) means the chip lost power since it was last set, so the time is not trustworthy. The chip keeps local civil time, not UTC.
- The player reads the chip at start, every 10 minutes, and after USB. Settings → Date & time sets it. A valid `/.echo/clock.bin` record can set it after USB.
- To confirm on a player: Diagnostics → Clock shows a date and time. The seconds advance between reads. The time keeps running across a power-off on battery. "No reply" means nothing acknowledged the I2C address on those pins.

## USB

- DesignWare USB 2.0 OTG controller, high speed. Echo Mini Player presents internal storage and a detected SD card as mass-storage drives. In USB DAC mode it presents a full-speed USB Audio Class 1.0 sound card with a HID consumer-control interface for the media keys. The core FIFO RAM is small: at reset, RX 147 words and TX FIFO 0 128 words.
- With the buttons held at power-up, the boot ROM maskrom mode appears as `2207:262d` (see [recovery](recovery.md)).

## Bluetooth and battery

- **Bluetooth:** external module with its own stack. Powered from GPIO2.7. Driven over UART1 at 115,200 baud with short ASCII commands. GPIO2.0 high mutes the wired output. The jack-detect logic ignores the jack pins while audio routes to Bluetooth.
- **Battery:** read through the ADC. On battery power, Echo Mini Player switches off below 3450 mV after about 2 s; at start it refuses to boot on battery power below 3400 mV. The updater refuses to install on a low or unknown charge (see [flashing](flashing.md)).

## Firmware image

- `HIFIEC90.IMG` is a 5 MiB `RKnanoFW` container plus a 4-byte CRC-32 trailer. It holds an outer header, load rows, code and data, and a copy of the first 512 bytes at `0x44C000`. The trailer starts at `0x500000`. [make_image.py](../tools/make_image.py) builds it. [Runtime](reference/runtime.md#image-layout) describes the layout.
- The stock firmware installs the highest-numbered `HIFIECnn.IMG` at the top level of internal storage. The updater accepts stock images of 32 MiB plus a 4-byte trailer.
