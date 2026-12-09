# Firmware

Echo Mini Player builds on EchoPod for Snowsky (FiiO) Echo Mini 8 GB and 512 MB. It changes Home navigation and file access. It also changes the APE and 24-bit decode path, core and DMA stop safety, and ownership handling. It keeps the EchoPod audio engine, drivers, and file system support. It is not made or supported by FiiO. It comes with no warranty. See [known issues](known-issues.md). For install steps see [flashing](flashing.md). For recovery steps see [recovery](recovery.md).

## What it does

- Home has four Icon entries, and the interface uses English only. There is no style selector.
- Played opens Now Playing for the current track. It does not reload or seek. An empty player shows the empty state.
- Recent keeps five folders. Each entry stores folder, file, and position. The entries survive restart.
- File manager browses the microSD card and Internal storage. It plays audio and reads folders directly. It does not rename, copy, or delete.
- The default Start screen, Now Playing, opens the last available saved track paused at its saved position. If resume fails, the player tries the newest Recent entry. If that also fails, it stays on Home. Select Main menu to start at Home.
- Playback reads files and folders directly. There is no Music catalog, database, or scan. A microSD card stores settings and positions in `/.echo`.
- USB offers Storage, DAC, or Charge only. Eject both drives before unplug. See the [user guide](user-guide.md).
- Settings → Buttons → Lock when screen off blocks all player buttons except Power while the screen is off. Playback continues. The setting defaults to Off. Headphone controls stay active.

## Codecs and sheets

- The player decodes MP3, FLAC, APE, ALAC, AAC-LC, Opus, Ogg Vorbis, QOA, and WAV. Rates reach 192 kHz depending on codec. Opus always plays at 48 kHz. Low rates play upsampled.
- The APE decoder accepts format 3990, compression levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is narrower (format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek). Other profiles and gapless playback still need device checks. Large frames delay start and seek.
- HE-AAC plays its LC core only, and it plays without the high band. HE-AAC v2 plays in mono.
- The player reads external `.cue` sheets. It does not read embedded CUE tags, binary images, or `PREGAP`/`POSTGAP` silence.
- The player does not decode WebM, WMA, or DSD. It does not change speed. It reads lyrics only from `.lrc` or `.LRC` files next to songs.

## Limits

- Full audio paths hold up to 259 UTF-8 bytes, excluding the terminator. Count the leading slash and volume prefix. Application and device audio caches use the same 260-byte buffer size. Long display names clip at a UTF-8 boundary.
- File manager shows folders first, then files, in natural name order (`2` before `10`). Folder playback order follows Settings → Playback → Folder order.
- The settings file is version 13 (52 bytes). Versions 1–12 migrate on load with the screen-off lock disabled. Older firmware rejects the new version and uses defaults.
- Music, indexed lists, Favorites, and Cover Flow are removed.
- Project modules live in `src/`. Platform implementations live in `src/platform/`. Vendor code lives in `lib/`. Build rules live in [development](development.md). Hardware limits live in [device specifications](device-specifications.md) and [known issues](known-issues.md).
