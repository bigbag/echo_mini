# Echo Mini Player

Replacement firmware for the Snowsky (FiiO) Echo Mini 8 GB and 512 MB.
Based on [EchoPod by BasilSkyWalk](https://github.com/BasilSkyWalk/echopod), with an English icon interface, file browsing, Recent, and CUE playback.
This project is not made or supported by FiiO.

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

The release image is `build/release/HIFIEC90.IMG`.
Build commands do not install firmware on a device.

## References

- [Library and saved-file formats](docs/library-format.md)
- [Theme format and editor](docs/themes.md)
- [Runtime and memory contracts](docs/reference/runtime.md)
- [Neo hardware notes](docs/neo-hardware.md)
- [Release history](docs/release-notes.md)

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [CREDITS](CREDITS.md).
External libraries and fonts keep their own licenses.
