# Fosi DAP Neo: hardware notes

The Neo is a separate target, not an Echo Mini variant. Limits below apply only to the Neo. Echo Mini facts live in [device specifications](device-specifications.md).

The Neo build is `ECHO_BOARD=neo` (`cmake --preset neo`). The simulator with the Neo screen and wheel is `ECHO_BOARD=neo-sim` (`cmake --preset neo-sim`). These notes describe the implementation and planned measurements. They do not establish hardware validation.

## What the Neo build changes

- Screen: 240 × 320 physical panel, always upright. The HAL logical size is 320 × 240 with default portrait rotation. The panel shows its whole area (no row offset), with the Neo start-up sequence.
- Keys: the wheel is a quadrature encoder on GPIO2.12/2.13, read every 1 ms. OK is GPIO2.14 (low when pressed). The side buttons are vol + (ADC 0–50) and vol − (ADC 80–180). Power is GPIO2.5, as on the Echo Mini.
- In Echo Mini Player screens: turning steps through lists, OK selects, holding OK goes back, and vol ± changes the volume everywhere. On Now Playing the wheel changes the volume.
- Audio: one CS43198 stereo DAC at 0x66 on I2C0, with the Neo power-pin order. MUTE is GPIO2.8 and ENABLE_A is GPIO2.0. Bluetooth routing switches GPIO2.1 and never mutes the DAC. Balance is not applied yet.
- The PCF8563 clock code is off on the Neo. Its I2C pins are the wheel pins on this board.
- Start-up code, fonts, language packs, built-in themes and decoders come from the firmware slot in internal flash, as on the Echo Mini. The Neo internal medium is an MMC device on the same controller (0x60030000) with the same ID-block layout. When the controller does not answer, or slot 1 holds no firmware header, the Neo reads the same offsets from `/.echo/neo_image.bin` on the SD card instead. Each part is checked against the running code either way. Writing internal flash is enabled by `ECHO_NEO_INSTALL`: it defaults off for the Echo Mini Player interface and on for another interface. It is available only while the Neo runs from internal flash, not from the card file.

## Build outputs (`build/neo/`)

| File | Use |
|---|---|
| `DP3_V200.IMG`, `RKNANOFW.IMG` | The firmware image (13 MiB + 4-byte checksum), the same bytes under both names. `ECHO_NEO_IMAGE_NUMBER` changes the number in the first name. |
| `neo_slot.bin` | The first 13 MiB of the image, for writing to a slot over Rockusb |
| `sd-card/.echo/neo_image.bin` | Only needed when internal flash cannot be read: copy to `/.echo/` on the SD card |
| `SHA256SUMS.txt` | Checksums of all of the above |

## Wheel measurements

Open Diagnostics → Key test. The line under the key boxes shows `Wheel` (valid quadrature transitions, clockwise counts up), `skips` (transitions that jumped a state: the 1 ms polling missed one) and `ADC` (the side-button ladder reading). Hold OK to leave.

| Unknown | How |
|---|---|
| Clicks per full turn | Count clicks while turning one full turn |
| Quadrature transitions per click | Turn 10 full turns clockwise, divide `Wheel` by the clicks |
| Clockwise sign | Turn clockwise: `Wheel` counts up |
| Skips at full speed | Spin fast, read `skips` |
| ADC with no button, vol +, vol −, both | Hold each and read `ADC` |
| Full-frame time | Diagnostics → Frame time on, then scroll a long list |
| Battery-backed clock chip | Not known; the Echo Mini PCF8563 pins are the wheel on the Neo |

`WHEEL_STEPS_PER_CLICK` and `WHEEL_CLOCKWISE_SIGN` in `../src/platform/device/logic/include/device/wheel_decoder.h` take the measured values.
