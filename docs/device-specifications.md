# Echo Mini hardware

A short map of the hardware EchoPod drives. Code lives in `../src/platform/device`. Most of this was first worked out by the [ReChord](https://github.com/brnomt/ReChord) project and then checked on a player.

## Chip and memory

- Rockchip RKnano with two Cortex-M3 cores. Core 0 runs the application. Core 1 loads a decoder image on demand: MP3, FLAC, AAC, Opus, or Vorbis. The FLAC image also handles ALAC, QOA, and APE.
- Core 0 data RAM: `0x03004000`–`0x0304C000`. Code runs from `0x03050000` (about 157 KB).
- High RAM: `0x0307A000`–`0x0309EFFF` (148 KB). The rescan code, the USB session and the update code load here when they run.
- Core 1 RAM: `0x01000000`–`0x0105FFFF` (384 KB). It also serves as rescan scratch memory while playback stops.
- The boot ROM starts the cores at 24 MHz. EchoPod switches the PLL to 96 or 200 MHz.

## Display and keys

- 320 × 170 RGB565 panel with its own image memory, so there is no framebuffer. Two panel variants exist, each with its own init sequence.
- Backlight runs from a 10 kHz PWM on GPIO2.4.
- Play/pause, menu, back and the volume rocker sit on a resistor ladder read through the ADC. Power is a separate input.

## Storage

- 8 GB eMMC on the DW-MMC controller. Layout from the start: ID block, firmware slot 1, firmware slot 2, SAVE block, then the FAT32 user volume that appears as "ECHO MINI" over USB. EchoPod never writes the ID block, the SAVE block, or the gap between them. The ID block gives the size of the firmware area, and each slot is half of it: a 68 MiB area and 34 MiB slots on the unit tested. A report of `E6/30` means some 8 GB players give 60 MiB, so a slot there is smaller than the stock 32 MiB image.
- Each firmware slot holds the first 5 MiB of a firmware image. On the unit tested, slot 1 is at rockusb sector 0 and slot 2 at rockusb sector 69632. Check yours before a direct write (see [flashing](flashing.md)).
- MicroSD slot on the same kind of controller, with card detect. EchoPod reads and writes FAT16, FAT32 and exFAT.

## Audio

- Cirrus Logic CS43131 DAC, set up over I2C0, fed by I2S1 through DMA from a ring in data RAM.
- 3.5 mm and 4.4 mm outputs. GPIO0.13 high means a 3.5 mm plug. GPIO2.8 low means a 4.4 mm plug.
- An LPC accelerator next to core 1 speeds up FLAC decoding.

## Clock

- Some units carry a PCF8563 or compatible clock chip. EchoPod drives it on I2C1 at `0x40050000`: SDA on GPIO2.12, SCL on GPIO2.13, group C, 100 kHz. Driver: `../src/platform/device/board/rtc.c`.
- Registers use the PCF8563 map. Second register `0x02` bit 7 (VL) means the chip lost power since it was last set, so the time is not trustworthy. The chip keeps local civil time, not UTC.
- EchoPod reads the chip at start, every 10 minutes and after each USB session. It writes the chip when echo-sync leaves a clock record on the card or when the time is set in Settings → Date & time.
- To confirm on a player: Diagnostics → Clock shows a date and time. The seconds advance between reads. The time keeps running across a power-off on battery. "No reply" means nothing acknowledged the I2C address on those pins.

## USB

- DesignWare USB 2.0 OTG controller, high speed. EchoPod presents both drives as a mass-storage device. In USB DAC mode it presents a full-speed USB Audio Class 1.0 sound card with a HID consumer-control interface for the media keys. The core FIFO RAM is small: at reset, RX 147 words and TX FIFO 0 128 words.
- With the buttons held at power-up, the boot ROM maskrom mode appears as `2207:262d` (see [recovery](recovery.md)).

## Bluetooth and battery

- **Bluetooth:** external module with its own stack. Powered from GPIO2.7. Driven over UART1 at 115,200 baud with short ASCII commands. GPIO2.0 high mutes the wired output. The jack-detect logic ignores the jack pins while audio routes to Bluetooth.
- **Battery:** read through the ADC. On battery power, EchoPod switches off below 3450 mV after about 2 s, as the stock firmware does; at start it already refuses to boot on battery power below 3400 mV. The updater refuses to install on a low or unknown charge (see [flashing](flashing.md)).

## Firmware image

- `HIFIEC90.IMG` is a 5 MiB `RKnanoFW` container plus a 4-byte CRC-32 trailer. It holds an outer header, load rows, code and data, and a copy of the first 512 bytes at `0x44C000`. The trailer starts at `0x500000`. [make_image.py](../tools/make_image.py) builds it. [Runtime](reference/runtime.md#image-layout) describes the layout.
- The stock firmware installs the highest-numbered `HIFIECnn.IMG` at the top level of internal storage. Stock images are 32 MiB.
