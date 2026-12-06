# ECHO MINI stabilization branch

Based on upstream EchoPod `88f9055210a6a342f86ca4ca8aaffb6ce9093ca8`, reviewed on 2026-12-05. This branch prepares the 8 GB and 512 MB variants for a simpler player interface. The new File manager, Recent screen and replacement home menu are not implemented in this change.

## Changes

- Linux builds with C11 and the existing `-Werror` checks. POSIX storage declarations are enabled only for the simulator storage target. Linux links libm explicitly. Integer promotions and test buffer bounds are made explicit without weakening warnings.
- Size optimization is applied to graphics, shared core helpers, filesystem/control code and library scanning. Audio decoding and DSP processing retain their existing optimization settings. Linker regions and image layout limits are unchanged.
- Resume and audiobook bookmark writes remain pending after failure. Background retry is limited to once per second, including while paused and across the millisecond counter wrapping. An explicit resume save can retry immediately. Persistent storage failure can still prevent saving; this is not a transactional redesign of existing state files.
- Firmware installation checks battery voltage after validating the image and before the first flash write. A known 3800–4400 mV reading no older than 2000 ms is required, even on USB power. Unknown, stale, low or implausibly high readings postpone installation. Disconnect/reconnect USB after charging to retry. The message is currently English. No cutoff is introduced in the middle of a flash operation.
- USB connection transitions have host tests. A charger does not export storage or start USB audio. Detection remains active for a late host. With the default connection prompt enabled, Storage/DAC requires an explicit choice; Back selects Charge only. Unplugging takes precedence over a simultaneous choice. Explicit Charge only remains selected until unplugging. Disabling the prompt in settings still intentionally uses the configured mode.
- While the prompt is open, the player continues track handover, bookmark/history tracking, resume saving and power/display policy. Storage and DAC retain their exclusive sessions and release local audio before loading the USB overlay.
- The image checker validates the same image against both the 8 GB and 512 MB model settings. This does not simulate their physical storage controllers or prove installation on either device.

## Reproducible Linux build

Validated tool versions:

| Tool | Version |
|---|---|
| Python | 3.14.10, Unicode 16.0.0 |
| Host GCC | 14.2.0 |
| ARM GCC | xPack 15.2.1-1.1, compiler 15.2.1 |
| CMake | 4.5.1 |
| Ninja | 1.13.0 |
| clang-format | 21.1.8 |
| SDL2 headers/runtime | 2.32.4 |

The Python packages are pinned in `tools/requirements-dev.txt`. Python 3.12 produces a different Unicode case-fold table; do not regenerate the checked-in table merely to make an older interpreter pass.

The Linux x86-64 ARM archive is `xpack-arm-none-eabi-gcc-15.2.1-1.1-linux-x64.tar.gz` from the [xPack release](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/tag/v15.2.1-1.1). SHA-256:

```text
da6a49ad4003944b823c6c93702a8787c922ab34bd7e918ec0eaf6933a9b1ff6
```

Install the SDL2 development package through the host package manager, unpack the ARM toolchain, and add its `bin` directory to PATH. Then:

```sh
python3.14 -m venv .venv
. .venv/bin/activate
pip install -r tools/requirements-dev.txt
cmake --preset dev -G Ninja
cmake --build --preset dev --parallel
ctest --preset dev --parallel 4
cmake --preset release -G Ninja
cmake --build --preset release --parallel
build/dev/tests/check_device_image build/release/HIFIEC90.IMG
python tools/size_report.py --build build/release --summary
```

`HIFIEC90.IMG` and `MINIV898.IMG` are produced in `build/release`. They contain the same custom image with the filenames expected by the two stock updaters. They are experimental artifacts, not an upstream release. Do not substitute one model's **stock FiiO recovery image** for the other's.

The cloud workspace lacks the SDL2 development package; it uses matching SDL2 2.32.4 source headers and a local CMake imported target for the installed runtime. Its Python 3.14 environment is `.venv314`; configure `ECHO_TOOLS_PYTHON` and `Python3_EXECUTABLE` to that environment when reproducing checks in this workspace.

## Validation and remaining limits

The host suite covers simulated filesystems, updater failures, audio engine behavior, device protocol logic, application screens, generated assets and the headless simulator. New regression cases cover failed writes while paused, bounded retries, timestamp rollover, battery admission limits, a late USB host, cancellation, unplugging, continued track handover and screen/power controls during the prompt. Successful host tests are not hardware measurements.

Code and RAM remain close to their limits. Consult the size report produced with each image. The next interface change must recover space from the existing interface or deliberately redesign code placement before adding features. The existing resident tables and face scene window are particularly tight. Changing a linker limit is not a valid way to create more memory.

Still requiring work or physical validation:

- Gapless FLAC with the screen off: upstream #157 is not claimed fixed.
- Bluetooth silence/routing and track-change clicks: upstream #127/#71 are not claimed fixed.
- Stock firmware rollback on the unusual slot layouts from #1/#113, including FiiO 5.0.0, and real 512 MB storage/update behavior.
- Power interruption during filesystem metadata writes and firmware installation. The new charge check reduces one risk; it does not make single-slot rollback power-fail safe.
- External fsck of FAT/exFAT fixtures: the required utilities are not installed in the cloud workspace.
- USB enumeration on Windows/Linux/macOS, phone power limits, and actual charger current. Keeping detection active for a late host can change idle power use; measure it on hardware. Charging itself is still controlled by the existing hardware, not by a software charging-disable feature.
- Performance after the size-optimization changes, particularly library scanning, display refresh and storage throughput. Codec/DSP source settings were not changed, but timing still needs physical testing.
- USB DAC remains UAC1 at 44.1/48 kHz, 16/24 bit, without EQ. APE/WMA/DSD, arbitrary filesystem editing, and a new Recent implementation are outside this change.

No physical device was connected, flashed, recovered or measured during this work.
