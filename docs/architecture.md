# Architecture

EchoPod is replacement firmware for the Snowsky Echo Mini. Portable C11 modules hold domain logic and C interfaces. C++20 owns the playback session and rendering resources. The same app runs on the device, in the SDL simulator, and in the WebAssembly preview.

See [library format](library-format.md), [themes](themes.md), and [runtime](reference/runtime.md) for image offsets and core/DMA stop rules.

## Layers

```mermaid
flowchart TD
  Platform["src/platform/sim, device, web"] --> Interface["ECHO_INTERFACE: echo_app by default"]
  Interface --> Engine["echo_engine"]
  Interface --> Drawing["ui, gfx, fonts, np_faces"]
  Engine --> Domain["core, library, playback, settings, sound"]
  Interface --> HAL["echo_hal: C interfaces"]
  Engine --> HAL
  Platform -. implements .-> HAL
```

| Layer | Path | May depend on | Purpose |
|---|---|---|---|
| core | `src/core` | nothing | Deadlines, key gestures, frame stats, UTF-8, strings, hashing, random, power policy |
| gfx | `src/gfx` | core | RGB565 blend, rects, clipped canvases, strips, 4-bit text, perspective images |
| fonts | `src/fonts` | gfx | Generated glyph tables |
| ui | `src/ui` | core, gfx | Screen stack, nav intents, lists, menus, toasts, header, marquee, fades, theme types |
| image | `src/image` | core | Cover decode: bump arena, 112 px area-average grid, inflate, PNG, JPEG |
| library | `src/library` | core, image | Block cache, database reader, browse queries, favorites, covers reader |
| codec | `src/codec` | core | FLAC, ALAC, APE, QOA, MP4 record stream; decode into caller buffers. APE core lives in `lib/ape/` |
| playback | `src/playback` | core, library | Play queue, gapless look-ahead, resume format, spoken bookmarks, lyrics |
| settings | `src/settings` | core, playback | Values, defaults, option tables, file format |
| dsp | `src/dsp` | nothing | Fixed-point peaking/shelf filters, design, preamp, headroom check |
| sound | `src/sound` | core, dsp | EQ presets, Custom bands, `equalizer.bin` |
| hal | `src/hal` | core, dsp (types) | Display, input, clock, files, audio, power, system, Bluetooth |
| np_faces | `src/np_faces` | core, gfx, ui, playback, settings | Now Playing scene machine. Never depends on app |
| engine | `src/engine` | core, gfx, ui, library, playback, settings, sound, hal | `PlaybackSession` and all screens need: player, settings, library, favorites, EQ, Bluetooth, spoken/music folders, history, scrobbler, clock, rescan, card files, update record. Holds `app/app.h` and `app/startup.h` contracts |
| app | `src/app` | engine and above | EchoPod interface: theme store, screen tree, browse, Settings, Now Playing, Bluetooth link, frame overlay, renderer owner, main step |
| platform | `src/platform/*` | interface, hal, codec, OS/SDL | Implements hal, owns `main()` |

CMake enforces this. Each module exposes only `include/<module>/`. A module includes only targets it links.

Another interface can replace EchoPod on the same engine. `ECHO_ENGINE_ONLY=ON` builds modules without `src/app` and its tests. `ECHO_INTERFACE` names the linked interface instead of `echo_app`. A project adding echopod as a subdirectory with both set supplies its own interface library. The interface implements `app/app.h`, `app_startup_borrow` / `app_startup_return`, and `INTERFACE_CARD_FILES` / `INTERFACE_CARD_FILE_COUNT`.

## Ownership

`src/app/app.cpp` is the composition root. It owns long-lived objects. Screens borrow the player and const spoken/Recent views. They do not own stores.

| Owner | State |
|---|---|
| `PlaybackSession` | Player, spoken bookmarks, Recent, listen history. Restore, ordered updates, checkpoints, library invalidation |
| `AppRenderer` | Strip pixels, row hashes, frame diff, display transfer. No nav or idle policy |
| `AppState` | Settings, library store, clock, screens, policies. Lifetime of both owners |

Step order: player, Bluetooth hook, one `PlayerStatus`, then spoken bookmarks, Recent, history, in that order.

| Checkpoint | Save policy |
|---|---|
| Rescan | All required saves must succeed before playback or memory is released |
| USB | Best effort. Save errors do not refuse storage or DAC handover |
| Shutdown | Best effort. Attempt each store without unbounded retry |

Logical player release never writes a second resume record. No destructor performs these operations.

## Screens and input

A `Screen` is a title plus `enter`, `handle_key`, `update`, `draw`. `handle_key` returns none, push, pop, or pop-to-root. The app applies it to the `ScreenStack`. Screens never touch the stack.

Raw key transitions go `hal` to `core/key_tracker` (gestures: press, long press, repeat) to `ui/navigation` (intents: previous, next, select, back, home). Remap buttons in one place. Volume keys repeat, except on screens that set `hold_volume_keys` (Now Playing), where they are tap-hold-repeat so a hold skips. The app switches type when the top screen changes. Screen instances are static. A long Play is `NAVIGATION_OPTIONS`. Smart Play: play on the loaded track pushes Now Playing without restart.

Lists draw the selected row in the theme selection shape. The chevron marks rows that open another screen. Menu rows can hide by callback.

## Session and lifecycle

Start: load settings, apply hardware, restore saved volume/shuffle/repeat, then let a valid resume file override them. Resume identity needs a successful library fingerprint read. Zero is a valid fingerprint. Recent-path fallback applies when numeric identity does not match. The start-screen setting pushes its path so Back still leads home.

Stop: save resume and settings, turn the screen off, and call `hal_power_off()`. The simulator quits. The device cuts battery power or enters charge mode while USB supplies power.

Rescan aborts nothing silently. Startup makes one recovery attempt for an absent or unreadable index. A known full card reports its error without retry. Charging-only mode defers work. A failed attempt never retries alone. The manual command stays available. After USB storage writes, or an SD restart, `engine/music_check` compares path, size, and modification fingerprint. A change requests the same foreground scan. There is no background scan worker.

Scan order is fixed: save bookmarks, Recent, resume first. Any required save failure aborts before playback release. After that checkpoint, release logical playback, then call `hal_audio_shutdown()` before the scanner borrows audio or core memory. The HAL call must return before any overlay or scratch reuse. `RescanOutcome.library_write_attempted` marks a possible partial write. Success reopens and validates before restoring position as paused. Any failed index-write attempt invalidates the library source, row cache, track IDs, and browse state. Saved resume and bookmarks stay unchanged. Cover-file failure alone never invalidates a published index. The index is overwritten in place. This is not a power-loss transaction.

## Power, clock, battery

`core/power_policy` owns key meaning, screen timeout, and sleep timer. Tap of Power toggles the screen. Long Power asks shutdown. With the screen off, play and volume keys run as on Now Playing without waking. Menu and Back do nothing. Settings save each time the screen goes off. Low battery shuts down the same way with "Battery low": below 3450 mV for 2 s without USB power, checked every 250 ms. Percent is the mean of the last 64 one-second readings through the stock 11-point curve. While charging it reads 50 mV lower and never shows above 99 %.

Clock follows the work, never the screen. While audio is idle the app runs 200 MHz screen-on and 96 MHz screen-off. While audio is up it leaves the clock to the audio HAL and only reports screen state. `core/wall_clock` is the calendar (2000–2099, zone in 15-minute steps). `engine/clock_store` adopts the chip time when valid and no earlier than the day before the firmware build. Sources that set the clock: echo-sync `/.echo/clock.bin` applied after a USB session that wrote to the card, and Settings Date & time. A first start after a firmware change asks once, unless echo-sync already set it.

## Storage and persistence

Without a mounted card, Music lists say "No microSD card" and settings saves say a card is needed. On the device, `hal_file_write` overwrites an existing file from offset 0. File reservation handles allocation. A zero-filled settings or state file reads as missing.

At every `app_start`, before the first frame, `engine/card_files` reserves each owned file (`/.echo/settings.bin`, `resume.bin`, `favorites.bin`, `library.db` at 4 MB, `covers.bin` at 80 MB, `scan.bin`, `folders.bin`, `history.bin`, and the rest) as one contiguous run. An existing file is left alone, whatever its size. Only `covers.bin` grows, at rescan. Creation zeroes the first 4 KB and writes the file allocation chain. The write count depends on the file system.

The settings file is version 11, 52 bytes, with `EMST` magic and a checksum over bytes 0–47. Old option slots never move. Slot 18 keeps the retired internal-storage choice. Bytes 18 and 45 are reserved and read as zero. Versions 1–10 still load. Missing fields use defaults. The equalizer keeps its own `/.echo/equalizer.bin` so the settings format does not change. Bookmarks and folder exclusions use path hashes. Favorites use album-artist/title keys. Listen history stores text and timestamps. Clock records store time and UTC offset. These records do not need new identities after a rescan. A library format change can require a rebuild. See [library format](library-format.md).

Music folders leave top-level card or internal roots out of the library. At most 32 folder keys live in `/.echo/folders.bin`. The rescan adapter and cover pass share one skip rule. The PC indexer takes the same keys.

Internal storage joins the same namespace. A path starting with `/:internal` is on the internal user volume. Every other path is on the card. Application file writes to `/:internal` fail. USB Storage and the updater use separate block-write paths. The card root listing ends with one folder, `:internal`, when that volume mounts. The scanner, fingerprint, and cover pass walk it like any folder. Spoken word uses only the card's top-level `Audiobooks`/`Podcasts` folders.

## Text, themes, faces

Shared UI text uses `STRING(STR_NAME, ...)` entries in `src/core/include/core/strings_*.def` and `i18n_text()`. Early-boot notices and the icon Home view also contain English literals. Variables use `{0}`..`{9}` placeholders. There is no language setting. `tools/lang_pack.py` builds `src/lang/packs/en.bin` (12-byte header, one u16 offset per string, shared equal strings, at most 8 KB). Host builds use built-in English when the pack is missing or invalid. Device builds do not include that fallback, so the pack and its table stay covered by the image CRC. Music data keeps its own UTF-8 text.

Themes are packed by `tools/theme_pack.py` from `assets/themes/*.toml` into `src/themes/packs`, listed in theme order. The device image carries them after the glyph faces. Settings lists thirteen built-in themes, then up to 8 `/Themes/*.echotheme` files. [Themes](themes.md) is the author guide.

Now Playing faces are scenes, not C: each face theme names a scene script compiled by `tools/scene_compile.py` and run by `src/np_faces/scene.c`. An old stored face value adopts its theme once at start. The editor preview builds the app to WebAssembly with `src/platform/web` and no imports.

## Audio

`hal/audio.h` is high level: `play(path, start, token)`, `queue_next`, pause, resume, seek, volume, status. The backend decodes. Gapless: when a track starts, the player queues the next with a new token. The backend switches without a gap and reports the token. `queue_next` answers false once the backend already opened the queued track, so that track is committed and a shuffle change rebuilds around it. Shuffle is seeded. The resume file stores the queue plan, cursor, track, and position, so the exact queue rebuilds after power-off. A library fingerprint rejects stale resume files. The player saves on start, track change, pause, every 15 s while playing, and in `app_stop()`.

Equalizer design limits Q to 10. The sample loop does not clamp each filter stage. The starting preamp is the negative largest audible boost, or 0 dB if no band boosts. A supplied preamp can lower that starting value. Design then adds the summed audible high-shelf gains to compensate for the filter representation. The linear preamp is capped at 0 dB. The headroom check can reduce it further.

FLAC, ALAC, QOA, and APE normally use the FLAC core 1 image. Core 1 designs their filters per stream rate and equalizes output slots. If core 1 cannot start for FLAC, FLAC uses software decoding on core 0. Core 0 equalizes unfiltered output, including the other formats. The choice is previewed as the highlight moves and saved on leave.

Spoken word is identified by first folder (`Audiobooks`/`Audiobook`, `Podcasts`/`Podcast`, ASCII case-insensitive). A spoken start from 0 asks the bookmark. Skip becomes jump (+30 s, −15 s); a jump past the end starts the next track. The queue stays in order. Bookmarks keep the 128 newest in `/.echo/bookmarks.bin`, written on start notes every 5 s, on play/pause change, on stop, on track change, every 30 s, at shutdown, and before USB.

Listen history logs each played song to `/.echo/history.bin` with one aligned sector write per record, so a power cut tears at most one record. Plays under 1 s of listening drop. USB writes a computer record used as time anchor. `engine/scrobbler_log` exports AudioScrobbler 1.1 lines. Settings gates following in one place in `PlaybackSession::step`.

ReplayGain moves the DAC PCM volume register by the track or album gain in 0.5 dB steps, never past the volume curve level-50 value.

## Rendering and responsiveness

The panel owns the full image. `AppRenderer` owns one `HAL_DISPLAY_WIDTH × 34` strip, one hash per display row (320 rows both orientations), frame diff, and transfer timing. It paints background or wallpaper, draws each strip, hashes, and sends only changed rows. Normal frames use 34-row strips, notices 6-row strips. Each display write holds at most four rows, then calls `hal_audio_service`. Audio and Bluetooth also run at strip boundaries. An unchanged frame sends no pixels but still services the system. Wake invalidates hashes, so the first frame redraws every row. Orientation change resets the row count.

Frames are demand-driven: a key event, animation, 100 ms idle (`IDLE_RENDER_MS`), or the next marquee pixel. The app renders during slides, fades, and motion. Player saves mark for later and flush after the drawn frame, never during a slide or fade, with the audio ring topped up first. Browse levels share a fixed pool of 6 and a visible-row cache refreshed in `update`, never in `draw`.

## Memory and image budget

Portable modules and the device application do not allocate from the heap. Buffers have fixed capacities. Host platform helpers can allocate in `src/platform/sim` and `src/platform/web`. Decoder arenas are described in [runtime](reference/runtime.md#core-1). `echo_target_audit` checks portable objects for heap calls and enforces the app RAM budget. It also checks device ELF files for allocating C++ runtime symbols, exceptions, RTTI, static guards, and dynamic initialization. The device stack is 16 KB. Boot paints the unused part and Diagnostics shows the high-water mark.

Image rules are hard limits. Code stays below the row-0 end. `.bss` ends below `0x0304C000`. Code, `.data`, and `.bss` together stay within 437,600 bytes. Larger totals stayed black before the first instruction. `.data` holds only the 8-byte entry vector. Overlays, resident tables, and faces sit beyond the firmware end and are read by the firmware itself. Every image build runs the size gate before packaging. See [runtime](reference/runtime.md).

Code rules: no comments in C, C++, CMake, or Python. Names and small functions carry intent. Prose belongs in `docs/`. Types are `PascalCase`, functions and variables `snake_case` with module prefix, constants `UPPER_SNAKE_CASE`. Functions do one thing, stay short, take at most 4 parameters. Mutable app ownership stays in `app.cpp`. Core, gfx, and ui rules each have a unit test.

## Generated code and tests

Generated outputs are never edited by hand: `src/fonts/` from `tools/font_build.py`, `src/fonts/packs/` from `tools/glyph_pack.py`, `src/library/sort_fold_table.*` from `tools/fold_table.py`, `src/lang/packs/en.bin` from `tools/lang_pack.py`, `src/themes/packs` from `tools/theme_pack.py`. Up-to-date tests fail when a committed output differs from a fresh build.
`make check` and device image builds also reject an English text pack that differs from the catalogue.

Qualification is separate builds, fast tests, source checks, and artifact gates. `make test` does not qualify a device image. `test_app` drives the composed app through a fake HAL. Host builds run under UndefinedBehaviorSanitizer.

## Device and simulator

`src/platform/device/logic` holds hardware-free driver logic tested on the host: key ladder, debounce scanner, panel streams, tick clock, SD setup and retry, eMMC layout, Bluetooth protocol, USB descriptors and mass-storage commands, USB audio sink and drift, FAT reader. `src/platform/device/board` holds registers, startup, linker script, and HAL implementations. `src/platform/device/core1` holds the second-core decoders and its own linker script. Third-party code lives in `lib/` and compiles without project warning flags; source checks skip it.

Simulator: `--card DIR` maps `/` read-only, `--system-dir DIR` maps `/.echo/`, `--internal DIR` maps `/:internal`. Windowed mode plays through SDL audio with resampling to 48 kHz and two decoder slots for gapless. Headless mode uses a silent backend on a virtual clock. `--keys` scripts input for screenshot runs.

Device build packs `build/<preset>/platform/device/echo_device.elf` into `build/<preset>/HIFIEC90.IMG` with `tools/make_image.py`. Release links the short diagnostics menu instead of the developer menu. See [firmware](firmware.md), [device specification](device-specifications.md), [flashing](flashing.md), [recovery](recovery.md), and [development](development.md).
