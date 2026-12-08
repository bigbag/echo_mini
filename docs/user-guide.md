# User guide

This guide covers this fork only. For scope see [firmware](firmware.md). For install see [flashing](flashing.md). For unbrick see [recovery](recovery.md). For limits see [known issues](known-issues.md). The interface uses English only with Icons. There is no style selector.

## Home

Home has Played, Recent, File manager, and Settings. The rocker moves the selection. Play opens the entry. Back returns one level. Hold Back to return Home. Music keeps playing across screens.

When enabled, the clock appears on the right, just before the battery indicators.

- Played opens Now Playing for the current track. It does not reload or seek. If no track is loaded, it shows the empty player.
- Recent lists five folders. Each row shows folder, last file, and saved position. Select a row to resume that file at that position. A missing file stays listed. A position past a shortened file starts at zero.
- File manager shows card folders and Internal storage, including files outside the music index. Folders come first, then files. Names use alphabetical order with numeric parts (`Chapter 2` before `Chapter 10`), not copy order. It does not rename, copy, or delete.
- Music lives under Settings. It keeps Artists, Album Artists, Albums, Genres, Folders, All Songs, Playlists, Favorites, Audiobooks, and Podcasts. M3U playlists open under Playlists.

File names ignore ASCII letter case. Other characters use Unicode code-point order, without locale-specific collation. Equal numeric names use the full original name as a tie-break. Large directories need another scan when the cached window changes; playback stays serviced.

## Startup

The default Start screen is Now Playing. It opens the last file paused at its saved position. The player loads the queue first. If the queue is missing, the player uses the newest Recent entry. If that file is missing or outside the index, the player shows Home. The player does not try older Recent entries in turn.

Select Main menu to open Home instead. The track can remain loaded and paused. Older settings with the former Main menu default still open Now Playing. Select Main menu again to use Home. Other start choices open their own screens.

## Playback

- Play pauses or resumes. Hold Play on Now Playing to enter seek. Then tap + or - for 5 s steps. Hold + or - for 15 s steps. Play confirms the position. Back cancels it.
- Volume rocker use follows Settings → Buttons → Volume buttons. The default taps change volume and holds skip tracks. Right after a tap, a hold keeps changing volume.
- Audiobook and podcast folders use 30 s forward and 15 s back jumps with held Vol+ and Vol- on Now Playing.
- For books of separate files set Shuffle to Off and Repeat to Off. Start from File manager plays that file, then the rest of that folder in order, then it stops. It does not enter nearby folders.
- Settings → Library → Folder order selects File names, Disc / Track, Title, or Newest first for folder playback. Title uses the tag title, or the name-derived title when the tag is absent. Newest first uses the file modification date, not the copy date; files without a date come last. Equal titles or dates use file name order. Rescan after each change. File manager always shows natural name order; an opened CUE keeps its track order.
- Shuffle Songs shuffles the folder queue and starts the picked file first. Shuffle Albums stays in the folder. Start from File manager or Recent replaces Up Next.
- Each book and episode keeps its own mark in `/.echo/bookmarks.bin`. Recent writes every 15 s, on pause, before USB audio release, at shutdown, and before rescan. Power loss before a save can lose the latest position.

## Music files

- Put music on a microSD card (FAT32 or exFAT) in any folder layout. Internal storage can also hold music. The library mixes both sources.
- The player decodes FLAC, ALAC, AAC-LC, Opus, Ogg Vorbis, QOA, MP3, and WAV. See [firmware](firmware.md) and [known issues](known-issues.md) for rate and channel limits.
- The APE decoder accepts format 3990, levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek. Other profiles still need device checks. Large frames delay start and seek.
- Covers come from art in the first tracks or from `cover`, `folder`, `front`, or `albumart` JPEG or PNG files next to tracks.
- Lyrics come from UTF-8 `.lrc` or `.LRC` files next to songs, not embedded tags. The loader reads up to 64 KiB of the file. It keeps at most 160 lyric lines in a 3,072-byte text buffer.

## CUE sheets

- Keep the `.cue` file and its audio files on the same volume. Use relative names in the sheet.
- Single-file and multi-file sheets are supported. Progress and seek start at the picked track. The player does not split the audio.
- The library shows CUE tracks, and it does not add a second entry for the image. File manager still shows both files.
- A missing file, an invalid track, an excluded folder, or a cross-volume reference blocks import. The audio files stay playable.

## Library scan

- The scan runs in the foreground, and it blocks use until it finishes. Let it finish before USB connect.
- Start the scan by hand with Settings → Library → Rescan library. Do this after copies, after USB changes if no scan starts, after Folder order changes, and after firmware update if art or order looks wrong.
- Settings → Library → Music folders ticks top-level folders in or out. Back saves the choice and rebuilds without unticked folders.
- The library, covers, settings, Recent, and bookmarks live in `/.echo` on the card. A card is required. Without a card, Home reports no card and settings do not persist. Do not delete `/.echo` unless a rebuild is wanted.
- Keep full audio paths to 259 UTF-8 bytes or less, including the leading slash and volume prefix. The fingerprint index supports 32 levels and 1024 path bytes. Paths beyond scanner limits stop the scan with an error. Shorten the path and scan again.

## Sound extras

- The equalizer lives under Settings, and it offers presets, user preset files, and the Custom editor. The equalizer stays off for tracks above 96 kHz and in USB DAC mode. ReplayGain lives under Settings → Sound, and it offers Off, Track, or Album gain from file tags.
- Bluetooth lives under Settings, and it pairs, connects, and forgets headphones. To return to wired headphones, pause playback, connect the wire, and press Play.
- Themes live under Settings → Display → Theme, and Accent color stays separate. Portrait values show below labels.

## Computer sync

- The host tool `tools/echo_sync.py` builds the same library on a computer and writes it to `/.echo` on the card. It also writes covers and the scan fingerprint.
- Copy music to the card, run the tool against the card mount, eject the card, and put it back in the player. If the music matches the fingerprint, the player keeps the computer library and skips its own scan.
- The tool reads Music folders exclusions from the card, so it leaves the same folders out. It can also include internal storage when the player is connected over USB.

## USB and power

- USB mode is Storage, DAC, or Charge only. DAC is UAC1 at 44.1 or 48 kHz, 16 or 24 bit, without EQ. Music stops in DAC mode. Drives do not appear in DAC mode.
- For copies, connect the player, copy to card or internal storage, eject both drives, then unplug. If unplug comes first, changes can be lost and the player warns.
- Power toggles the screen, and any key lights it again. The screen also follows Settings → Display → Screen timeout (10 s through 5 min, or Never). Brightness offers levels 1 through 10.
- Auto off offers Off, 1, 5, or 10 min without a key press. It never acts while music plays or while USB supplies power.
- Hold Power to turn the player off. Settings → Buttons → Power on selects Press or Hold for the next start.
- The player charges on USB, on or off. The charge screen shows the level for 5 s, and then it goes dark. Any key shows it again. Start with a charged battery, because firmware checks voltage before install.

## Settings kept

- Shuffle, Repeat, Bluetooth, Equalizer, and Sleep timer sit at the top of Settings. Theme and Accent color stay separate. Portrait values show below labels.
- Use Start screen to select the startup screen. See [Startup](#startup).
- Diagnostics lives at the end of Settings, after Music. For a fault report note Firmware, Last start, Last stack, Last USB, USB errors, and Last update.
