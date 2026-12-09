# Echo Mini Player

Replacement firmware for the Snowsky (FiiO) Echo Mini 8 GB and 512 MB.
Based on [EchoPod by BasilSkyWalk](https://github.com/BasilSkyWalk/echopod), with an English icon interface, file browsing, Recent, and CUE playback.
This project is not made or supported by FiiO.

## Main views

| Home | Now Playing |
| --- | --- |
| ![Home screen](docs/images/home.png) | ![Now Playing](docs/images/now-playing.png) |
| **File manager** | **Settings** |
| ![File manager](docs/images/file-manager.png) | ![Settings](docs/images/settings.png) |

Actual player UI, rendered by the simulator with sample files. See the [user guide](docs/user-guide.md) for controls.

## What it does

- Plays MP3, FLAC, APE (format 3990), ALAC, AAC-LC, Opus, Ogg Vorbis, QOA, and WAV.
- Reads external CUE sheets for single-file and multi-file albums. Supports M3U playlists.
- Browses folders on microSD and internal storage. Plays files directly, without a library or scan.
- Lists folders first and sorts file names naturally (`2` before `10`). Folder playback supports File names, Disc / Track, Title, and Newest first. See [folder order](docs/user-guide.md#playback).
- Provides Played, Recent, File manager, and Settings on an English icon Home screen.
- By default, opens the last track paused at its saved position. Keeps five Recent folders and separate audiobook and podcast bookmarks.
- Provides EQ presets, custom EQ, ReplayGain, shuffle, repeat, and a sleep timer.
- Shows cover art and LRC lyrics. Supports themes, accent colors, and landscape or portrait layouts.
- Offers USB Storage, USB DAC (44.1/48 kHz, 16/24-bit), Charge only, and Bluetooth headphone playback.
- Offers an optional [screen-off button lock](docs/user-guide.md#usb-and-power). Only Power remains active on the player.

A microSD card stores settings and saved positions.
See [Firmware](docs/firmware.md) and [Known issues](docs/known-issues.md) for format and device limits.

## Start here

| Task | Guide |
| --- | --- |
| Check features and limits | [Firmware](docs/firmware.md) |
| Use the player | [User guide](docs/user-guide.md) |
| Install or update firmware | [Flashing](docs/flashing.md) |
| Recover a player | [Recovery](docs/recovery.md) |
| Check hardware | [Device specifications](docs/device-specifications.md) |
| Build and check changes | [Development](docs/development.md) |
| Understand the code | [Architecture](docs/architecture.md) |
| Diagnose a known problem | [Known issues](docs/known-issues.md) |

Read the flashing guide before you copy an image to a device.
Image names and recovery steps depend on the device model and installed firmware.

## Repository layout

| Path | Contents |
| --- | --- |
| `src/` | Project modules and their public headers. |
| `src/platform/` | Device, simulator, and WebAssembly implementations. |
| `lib/` | External libraries and codec compatibility headers. See [library sources](lib/README.md). |
| `assets/` | Source fonts and built-in themes. |
| `themes/` | Shared theme examples. |
| `tools/` | Image packaging, source checks, generators, and computer utilities. |
| `web/` | Theme editor and gallery service. |
| `tests/` | Host tests, fixtures, and device checks. |
| `cmake/` | Toolchains and common build options. |
| `docs/` | User, device, and development documentation. |
| `build/` | Generated build files. Ignored by Git. |
| `tmp/` | Local experiments, logs, downloads, and temporary files. Ignored by Git. |

## Build

Set up the tools in the [development guide](docs/development.md), then run:

```sh
make build
make check
make release
```

Release images: `build/release/HIFIEC90.IMG` for 8 GB and `build/release/MINIV898.IMG` for 512 MB.
Build commands do not install firmware on a device.
To publish both images through GitHub Actions, use `make gh-release VERSION=X.Y.Z`. See [release steps](docs/development.md#publish-a-release).

## References

- [Saved-file formats](docs/saved-files.md)
- [Theme format and editor](docs/themes.md)
- [Runtime and memory contracts](docs/reference/runtime.md)
- [Neo hardware notes](docs/neo-hardware.md)
- [Release history](docs/release-notes.md)

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [CREDITS](CREDITS.md).
External libraries and fonts keep their own licenses.
