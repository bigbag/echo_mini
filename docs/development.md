# Development

Run commands from the repository root.
Use the CMake presets through the Makefile.
Do not change compiler flags to hide a warning or memory overflow.

## Requirements

| Build | Requirements |
| --- | --- |
| Host | CMake 3.25 or later, a C11 compiler, a C++20 compiler, and SDL2 development files. |
| Source checks | Python 3.11 or later and the pinned tools in `tools/requirements-dev.txt`. CI uses Python 3.12. |
| Firmware | `arm-none-eabi-gcc`, `arm-none-eabi-g++`, and newlib headers. CI uses xPack 15.2.1-1.1. |
| Web preview | Clang, Clang++, LLD, and LLVM tools with WebAssembly support. |

The `make` commands require GNU Make.

Create the local environment:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r tools/requirements-dev.txt
mkdir -p tmp
```

The Makefile puts `.venv/bin` first on `PATH`.
The formatter is clang-format 21.1.8.
For another environment, configure CMake with `-DECHO_TOOLS_PYTHON=/path/to/python`.

Use the Python version in `.python-version` to generate the case-fold tables.
Python's Unicode database affects the table bytes.
A different version can fail `sort_fold_up_to_date`.

### Linux

Install the C and C++ compilers, CMake, and SDL2 development package with your package manager.
Put the ARM toolchain's `bin` directory on `PATH` before a firmware build.

### macOS

```sh
brew install cmake sdl2
brew install --cask gcc-arm-embedded
```

Use an ARM toolchain that includes newlib.
The Homebrew `arm-none-eabi-gcc` formula does not include those headers.
Do not put two ARM toolchains on `PATH`.

### Windows

Use the MSYS2 CLANG64 shell.
Install `mingw-w64-clang-x86_64-{clang,compiler-rt,cmake,ninja,SDL2}` and
`mingw-w64-clang-x86_64-arm-none-eabi-{gcc,binutils,newlib}`.
Use Python with `tools/requirements-dev.txt`.

```sh
CMAKE_GENERATOR=Ninja CC=clang CXX=clang++ cmake --preset dev
cmake --build --preset dev
```

Keep `C:\msys64\clang64\bin` before `C:\msys64\usr\bin` on `PATH`.
If the virtual environment uses `Scripts/python.exe`, set both
`ECHO_TOOLS_PYTHON` and `Python3_EXECUTABLE` to that executable when you configure CMake.

## Commands

| Command | Result |
| --- | --- |
| `make help` | Show commands and prerequisites. |
| `make build` | Build the simulator and host test executables. |
| `make test` | Build and run the CTest `fast` group. This does not check the firmware. |
| `make check` | Check formatting, source rules, section rules, image-tool tests, and the English text pack. |
| `make release` | Build firmware with basic Diagnostics. |
| `make gh-release VERSION=X.Y.Z` | Tag the current commit and push the tag. GitHub builds and publishes both Echo Mini images. |
| `make device` | Build firmware with developer Diagnostics. |
| `make size` | Report device memory regions and their limits. |
| `make web` | Build the WebAssembly theme preview. |

Release output: `build/release/HIFIEC90.IMG` for 8 GB and `build/release/MINIV898.IMG` for 512 MB.
Developer output uses the same names under `build/device/`.
Both builds enforce image and memory limits and reject an outdated English text pack.
Use the release image for normal device use.
Follow [Flashing](flashing.md) to install it.

The `neo` and `neo-sim` presets are separate targets.
Read [Neo hardware notes](neo-hardware.md) before you use them.

## Publish a release

Commit all intended changes first. The release command rejects a working tree with pending changes.
Run `make gh-release VERSION=X.Y.Z` with the new version, without a `v` prefix.
Version parts must fit 255, 255, and 65535.
The command creates an annotated tag and pushes it to `origin`.
It does not build locally.

GitHub runs the host and device checks, then builds the release images with the tag version.
It checks both images through the updater and publishes `HIFIEC90.IMG`, `MINIV898.IMG`, and `SHA256SUMS.txt` under the tag.
The existing echo-sync workflow adds its tools to the same release.
Check the firmware workflow result before you distribute the images.
If tag push fails, correct the connection or access, then retry with `git push --no-follow-tags origin refs/tags/vX.Y.Z`.

## Simulator

```sh
mkdir -p tmp/simulator
./build/dev/platform/sim/echo_sim \
  --card /path/to/music --system-dir tmp/simulator
```

The simulator reads the music folder without writing to it.
It writes its library, settings, and saved state to `--system-dir`.
Without that option, settings do not persist.

| Device input | Keyboard |
| --- | --- |
| Previous list item | Up arrow |
| Next list item | Down arrow |
| Play | Return or Space |
| Menu | M or Tab |
| Back | Backspace or Escape |
| Power | P |

For a repeatable screen capture:

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
  ./build/dev/platform/sim/echo_sim --headless --frames 400 \
  --keys up,play --screenshot tmp/settings.bmp
```

Headless mode uses a virtual clock.
Use `--scale N` for window size and `--frames N` to stop after a set number of frames.

## Check a change

- Run `make check` after source or build-rule changes.
- Build the affected target after moving a file or changing an include path.
- Run the tests for changed behavior and its callers.
- Check firmware memory limits after changes to device code or data.
- Test hardware changes on the device. A host test does not prove device behavior.

Example for a player change:

```sh
cmake --preset dev
cmake --build --preset dev --target test_player test_file_manager test_playback_session
ctest --test-dir build/dev --output-on-failure \
  -R '^(test_player|test_file_manager|test_playback_session)$'
```

`ctest --preset dev` runs the full configured suite.
It can build device images and run storage checks.
It requires more tools than `make test`.
For a separate device-check build, configure `dev` with
`-DECHO_DEVICE_CHECK_BUILD_DIR=/absolute/path`.

### Change UI text

After you change `src/core/include/core/strings_*.def`, rebuild the English text pack:

```sh
.venv/bin/python tools/lang_pack.py \
  --catalogue src/core/include/core --output src/lang/packs
```

Commit `src/lang/packs/en.bin` with the catalogue change.
Run `make check` and rebuild the firmware image.
The simulator has built-in English as a fallback; the device does not.
A readable simulator screen does not prove that the text pack is current.

## File placement

- Put application and platform code in `src/`.
- Keep public headers in each module's `include/<module>/` directory.
- Keep private headers beside their implementation.
- Put external code in `lib/`. Preserve its license and source revision.
- Put permanent tests in `tests/` or `tools/tests/`.
- Put build output in `build/`.
- Put temporary scripts, downloads, logs, and experiments in `tmp/`.
- Do not add a tracked placeholder under `tmp/`.
- Do not store development plans or session logs in `docs/`.

See [Architecture](architecture.md) for dependency and ownership rules.
