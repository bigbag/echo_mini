# Firmware

This fork builds on EchoPod for Snowsky (FiiO) Echo Mini 8 GB and 512 MB. It changes Home navigation and file access. It also changes the APE and 24-bit decode path, core and DMA stop safety, and ownership handling. It keeps the EchoPod audio engine, drivers, and file system support. It is not made or supported by FiiO. It comes with no warranty. See [known issues](known-issues.md). For install steps see [flashing](flashing.md). For unbrick steps see [recovery](recovery.md).

## What it does

- Home has four Icon entries, and the interface uses English only. There is no style selector.
- Music lives under Settings. It keeps Artists, Album Artists, Albums, Genres, Folders, All Songs, Playlists, Favorites, Audiobooks, and Podcasts.
- Played opens Now Playing for the current track. It does not reload or seek. An empty player shows the empty state.
- Recent keeps five folders. Each entry stores folder, file, and position. The entries survive restart.
- File manager browses the microSD card and Internal storage. It plays audio and reads folders directly. It does not rename, copy, or delete.
- The default Start screen, Now Playing, opens the last file paused at its saved position. If the file is missing or outside the index, the player shows Home. Select Main menu to open Home instead.
- The library scans in the foreground. Run Settings → Library → Rescan library after copy changes or after USB changes if no scan starts. A microSD card is required. The library, settings, and positions live in `/.echo` on the card.
- USB offers Storage, DAC, or Charge only. Eject both drives before unplug. See the [user guide](user-guide.md).

## Codecs and sheets

- The player decodes MP3, FLAC, APE, ALAC, AAC-LC, Opus, Ogg Vorbis, QOA, and WAV. Rates reach 192 kHz depending on codec. Opus always plays at 48 kHz. Low rates play upsampled.
- The APE decoder accepts format 3990, compression levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is narrower (format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek). Other profiles and gapless playback still need device checks. Large frames delay start and seek.
- HE-AAC plays its LC core only, and it plays without the high band. HE-AAC v2 plays in mono.
- The player reads external `.cue` sheets. It does not read embedded CUE tags, binary images, or `PREGAP`/`POSTGAP` silence.
- The player does not decode WebM, WMA, or DSD. It does not change speed. It reads lyrics only from `.lrc` or `.LRC` files next to songs.

## Limits

- Keep full audio paths to 255 UTF-8 bytes or less, excluding the terminator. Count the leading slash and volume prefix. Application buffers hold 260 bytes including the terminator, but the device audio engine caches only 256. Longer accepted paths can fail during seek or next-track playback. Long display names clip at a UTF-8 boundary.
- The fingerprint index supports 32 levels and 1024 path bytes. Deeper or longer paths can fail first.
- Display order in File manager follows the file system. Folder playback order follows Settings → Library → Folder order.
- The settings file is version 11 (52 bytes). Older firmware rejects it and uses defaults.
- Cover Flow and the Home artwork panel are removed. Related display settings are hidden.
- Project modules live in `src/`. Platform implementations live in `src/platform/`. Vendor code lives in `lib/`. Build rules live in [development](development.md). Hardware limits live in [device specifications](device-specifications.md) and [known issues](known-issues.md).
