# Architecture

Portable C11 modules contain the player logic and C interfaces. C++20 owns the playback session and rendering resources. The device, SDL simulator, and WebAssembly preview use the same app.

See [saved files](saved-files.md), [themes](themes.md), and [runtime](reference/runtime.md).

## Modules

| Path | Responsibility |
| --- | --- |
| `src/core` | Paths, UTF-8, hashing, timers, input gestures, strings, and power policy. |
| `src/library` | File tags, CUE and M3U readers, MP4 chapters, and text ordering. No database. |
| `src/playback` | File records, folder and playlist queues, resume records, bookmarks, and lyrics. |
| `src/engine` | Player, session, settings stores, Recent, history, covers, EQ, Bluetooth, clock, and card allocation. |
| `src/app` | Home, File manager, Recent, Now Playing, Settings, input routing, and rendering. |
| `src/gfx`, `src/ui`, `src/fonts`, `src/np_faces` | Drawing, lists, themes, text, and Now Playing scenes. |
| `src/image` | Bounded JPEG and PNG decoding. |
| `src/codec`, `src/dsp`, `src/sound` | Audio parsing, filters, EQ presets, and EQ files. |
| `src/hal` | Platform interfaces for files, audio, display, input, power, USB, and Bluetooth. |
| `src/platform` | Device drivers, SDL adapters, and WebAssembly preview. |
| `lib/` | External code and its licenses. |

Each module exposes headers through `include/<module>/`. CMake declares its dependencies.

## File identity and queues

Playback uses an absolute audio path and an optional CUE range. It does not use a global track number, database, or card fingerprint.

`FileTrack` owns its path and display text. Tag readers fill the current record when needed. A missing tag uses the existing filename fallback. Tag failure alone does not reject an otherwise readable file.

`PlayQueue` owns the source folder or playlist. File manager has a separate queue for playlist browsing. Browsing another folder does not change playback.

- A raw audio file starts a queue for its parent folder.
- A CUE source supplies track titles and CD-frame ranges.
- An M3U source supplies ordered file paths.
- Folder playback offers File names, Disc / Track, Title, and Newest first.
- CUE and M3U retain source order unless the user selects shuffle.
- Normal next/previous uses bounded current-folder enumeration. There is no recursive or background card scan.

The file browser uses a bounded sorted window. Names ignore ASCII case and compare numeric parts naturally. Equal numeric names use their original bytes as a tie-break.

Paths use up to 259 UTF-8 bytes, including the leading slash and volume prefix. A rejected file does not invalidate other folders. A malformed CUE sheet fails before partial playback starts.

## Ownership and lifecycle

`app.cpp` owns long-lived state. Screens borrow the player and stores. `PlaybackSession` owns Player, spoken bookmarks, Recent, and listen history. `AppRenderer` owns strip pixels, row hashes, and display transfer.

Step order is player, Bluetooth hook, one status snapshot, spoken bookmarks, Recent, then history.

`PlayerStatus.file` and `source` point into player-owned storage. They remain valid until the next track change. A publication token identifies the current logical track. Pause and audio-output release do not change it.

Startup loads settings, applies hardware, loads path-based stores, and restores the last file paused. Legacy indexed resume records do not load. Legacy path-based Recent entries remain available.

USB and shutdown checkpoint each retained store before audio release. Save failure does not bypass DMA or core-stop barriers. USB can proceed after a reported save failure. Shutdown attempts each store without an unbounded retry.

After USB storage returns, the app reopens files and restores paused playback. There is no rescan step. Clock setup appears when the clock is not configured.

## Audio

The HAL accepts a path, position, token, and range. It owns decoding. The player queues a look-ahead file with a new token. The backend publishes that token when it switches tracks.

A queued file can already belong to the backend. Shuffle and queue changes must respect that ownership. A failed explicit selection must not replace a working queue with an unrelated file.

Before USB, shutdown, or shared-memory reuse, audio must confirm DMA and core 1 have stopped. Timeout enters fail-stop. See [runtime stop rules](reference/runtime.md#stop-rules).

FLAC, ALAC, QOA, and APE normally use the FLAC core 1 image. MP3, AAC, Opus, and Vorbis use their own images. The existing core 0 FLAC fallback remains.

Spoken paths start with `Audiobooks`/`Audiobook` or `Podcasts`/`Podcast`. Matching ignores ASCII case. Spoken playback stays ordered. Skip becomes a 30 s forward or 15 s back jump. Bookmarks use path-derived keys and absolute file time for CUE ranges.

ReplayGain uses file tags in 0.5 dB steps. EQ remains disabled above 96 kHz and in USB DAC mode.

## Covers and lyrics

Cover art comes from the current file or a supported sibling image. The player does not create `covers.bin`.

The compact image decoder uses center sampling. It keeps a 75,264-byte pixel workspace and borrows the renderer's 21,760-byte strip during synchronous decoding. JPEG retains signed component samples until RGB565 conversion. PNG uses one row for in-place filtering. Decode loops service audio through an optional callback.

Art failure shows the existing placeholder. It does not stop audio. Old album-grid caches and Cover Flow do not exist.

Lyrics use a same-stem UTF-8 `.lrc` or `.LRC` file. Reads are bounded to 64 KiB, 160 lines, and 3,072 text bytes.

## Storage

`/.echo` on microSD holds settings and saved state. Card allocation creates missing files and grows undersized retained files without deleting previous bytes.

Resume and Recent use checksummed banks. The first new Recent bank starts after both legacy banks. A failed migration write leaves the old records readable.

The settings format is version 13, 52 bytes. Versions 1–12 load through migration with the screen-off lock disabled. Removed Music start choices become File manager. Old album shuffle becomes song shuffle. Retired option slots keep their byte positions.

Internal files use the `/:internal` prefix. Other audio paths refer to microSD. Application file writes to internal storage remain blocked. USB Storage and the updater use separate block-write paths.

Old index, cover, fingerprint, scan scratch, Favorites, music-folder, and ID-based Up Next files are unused. Firmware does not delete them automatically.

## Rendering and input

Screens return navigation actions. The app applies them to the screen stack. Screens do not own the stack.

Raw key transitions pass through the shared gesture and navigation logic. Controls remain active while other screens show. Hold Back returns Home.

The renderer draws strips and transfers changed rows only. Audio service runs at transfer boundaries. Wake and orientation changes invalidate row hashes.

Home contains Played, Recent, File manager, and Settings. Music and its indexed views are removed.

Shared text comes from `strings_*.def`. `tools/lang_pack.py` generates the English pack. The device has no built-in fallback, so image builds reject a stale pack.

Themes, glyph packs, and Now Playing scenes keep their existing formats. The WebAssembly preview uses a small sample card with real audio tags, art, and lyrics.

## Memory and checks

Device modules do not allocate from the heap. Buffers have fixed capacities. The core 0 stack is 16 KiB. Queue readers share the unused cover-workspace tail. Decoding keeps sorted page keys in a bounded stack backup and restores them afterward.

Image and memory limits remain hard gates. Code stays below the row-0 end. `.data`, `.bss`, and `.noinit` end at or below `0x0304C000`. Code, `.data`, and `.bss` together fit 437,600 bytes. `.data` holds only the 8-byte entry vector.

Metadata code shares the glyph table and font-cache window. A lease blocks font and theme access while that code runs. The next glyph or theme access reloads the table and resets the cache. Image decode code shares the Now Playing faces window and cannot replace active startup or face code. Neither module borrows audio memory. Their image payloads use part of the former rescan slot.

`make check` checks formatting, source rules, section rules, image tools, and the English pack. Behavior tests exercise the affected modules and callers. Host tests do not prove device timing or power-loss safety.
