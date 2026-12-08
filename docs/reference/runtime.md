# Runtime reference

Low-level device contracts. Architecture states the rules. This file states the numbers.

## Stop rules

`dmac_stop` waits with timeout for the channel disable bit to clear. A channel that stays enabled calls `board_fail_stop`: disable interrupts and wait for watchdog reset. No audio or USB cleanup runs. `core1_stop` returns a result instead: true confirms the stop, and board callers fail-stop on false. Callers must not reuse shared memory before a confirmed stop or reset.

Changing the audio clock needs the source closed and transfer stopped first, so core 1 is never cut off mid-stream.

## Image layout

Outer header: magic `0x76543210`, fw size `0x44C000`, build tag, fw1 end, firmware version, empty part chain, trailer CRC. `tools/make_image.py` packs `build/<preset>/platform/device/echo_device.elf` into `build/<preset>/HIFIEC90.IMG`.

| Region | Address or offset | Content |
|---|---|---|
| Code window | `0x2666C` bytes max | Core 0 code |
| `.bss` end | below `0x0304C000` | Zero-init data |
| Code + `.data` + `.bss` | at most 437600 bytes | Boot ROM load limit |
| Row-0 end | `0x030771D4` | Code stays below |
| `.data` | 8 bytes | Entry vector only |
| High RAM | `0x0307A000`, `0x11A00` bytes | Scratch, overlays, glyph cache |
| Faces `.np_faces` | `0x0308BA00`–`0x0308EFFF`, `ENPF` | Now Playing faces entry |
| Language RAM | `0x0308F000`, 8 KB | English pack |
| Resident `.resident` | `0x03099800`, 22 KB, `ERES` | Read-only tables, image offset `0x238200` |
| Rescan overlay | linked `0x0307A000`, `EOVL`, image `0x200000` | Indexer entry table |
| USB overlay | linked `0x0307A000`, `EUSB`, image `0x43C000`, 64 KB max | Storage, DAC, updater, scrobbler |
| Glyph faces | image `0x30000`–`0x200000` etc, table `0x2C0000`, `EGPT` | Largest first, sector aligned |
| Core 1 programs | separate `EC1M` images (MP3, FLAC, AAC, Opus, Vorbis) | Placed by `tools/make_image.py` at fixed offsets, not linked into core 0 |

## Core 1

Code at core 1 address 0, own startup and linker script. Core 1 RAM is `0x01000000`–`0x0105FFFF` (384 KB) and doubles as rescan scratch while playback is stopped. FLAC layout: code, `.bss`, stack below `0x01010000` (stack top `0x01010000`); bank 0 fills code RAM to the shared block; bank 1 from `0x01021000`; two output slots at `0x01031000`, 3840 samples per channel; input ring above. Stack top is per-program `core1_stack_top`. Vorbis is the one decoder with a heap, from fixed arenas.

Equalizer share at `CORE1_SHARED_EQUALIZER`: version, enable, curve. Core 1 designs per stream rate on version change.

## Audio and DMA

DMA channel 5 runs the music ring. Each frame is two 32-bit words; each word holds one 24-bit sample left-justified (`sample << 8`). USB DAC keeps the ring near 20 ms (`stream_drift`: more than 4 ms off, drop or repeat one frame in eight). DAC full-speed packet max is 294 bytes. RX FIFO 0x120 words, TX FIFO 0 0x20 words.

USB IDs: mass storage `1209:0001`, DAC `1209:0002`. DAC is USB Audio Class 1.0, full speed, 44.1 and 48 kHz, 16-bit and 24-bit stereo, adaptive with no feedback endpoint. 88.2 and 96 kHz are out: their max packet passes the FIFO limit.

Source pick reads the first 12 bytes, not the name: `fLaC`, `MAC ` to APE, `qoaf`, `RIFF`+`WAVE`, ID3/MPEG frame to MP3, `ftyp` to MP4. An ID3v2 tag before `fLaC` is skipped by offset.

## Power and clocks

Clocks: 24, 96, 200 MHz, stock PLL order, 200 ms lock wait, stay at 24 MHz without lock. Battery gauge: 11-point stock curve, 3450 mV = 0 %, 4200 mV = 100 %. Jack: GPIO0.13 high = 3.5 mm, GPIO2.8 low = 4.4 mm, 7 matching 10 ms readings to change. Power cut drives Bluetooth pins and GPIO2.6 low. On USB power, shutdown enters charge mode instead.

Stall watch: main loop beats each pass, SysTick checks every 5 ms, 10 s silence trips once. It saves PC, LR, fault registers, stack words, uptime, last risky step, and battery into `.noinit` RAM, then draws STALL text. A power loss wipes the record, so that case reads Cold start.
