# User guide

This guide covers Echo Mini Player. For scope see [firmware](firmware.md). For install see [flashing](flashing.md). For recovery see [recovery](recovery.md). For limits see [known issues](known-issues.md). The interface uses English and icons only.

## Home

Home has Played, Recent, File manager, and Settings. The rocker moves the selection. Play opens the entry. Back returns one level. Hold Back to return Home. Music keeps playing across screens.

When enabled, the clock appears on the right, just before the battery indicators.

- Played opens Now Playing for the current track. It does not reload or seek. If no track is loaded, it shows the empty player.
- Recent lists five folders. Each row shows folder, last file, and saved position. Select a row to resume that file at that position. A missing file stays listed. A position past a shortened file starts at zero.
- File manager shows card folders and Internal storage. Folders come first, then files. Names use alphabetical order with numeric parts (`Chapter 2` before `Chapter 10`), not copy order. It does not rename, copy, or delete.

File names ignore ASCII letter case. Other characters use Unicode code-point order, without locale-specific collation. Equal numeric names use the full original name as a tie-break. Large directories need another scan when the cached window changes; playback stays serviced.

![File manager](images/file-manager.png)

Screenshots use the player renderer in the simulator with sample files. They are not device photographs.

## Startup

The default Start screen is Now Playing. It opens the last file paused at its saved position. If the resume record cannot restore a track, the player tries the newest Recent entry. If that entry also fails, the player stays on Home. It does not try older Recent entries.

Start screen offers Main menu, Now Playing, and Folders. Folders opens File manager. Older Music start choices use Folders.

## Playback

![Now Playing](images/now-playing.png)

- Play pauses or resumes. Hold Play on Now Playing to enter seek. Then tap + or - for 5 s steps. Hold + or - for 15 s steps. Play confirms the position. Back cancels it.
- Settings → Buttons → Volume buttons selects the rocker action on Now Playing and when the screen is off:
  - **Tap: volume, hold: skip** is the default.
  - **Tap: skip, hold: volume** switches tracks on a tap.
  - **Tap: volume, hold: seek** seeks in 5 s steps while held.
- On Now Playing, a hold soon after a volume tap continues to change volume in the two tap-volume modes.
- Settings → Buttons → Menu button → Next track makes a Menu tap skip forward on Now Playing and when the screen is off. On Now Playing, hold Menu to open Up Next. The default Menu action opens Up Next on a tap and Equalizer on a hold.
- Put audiobooks and podcasts in a top-level `Audiobooks` or `Podcasts` folder on the microSD card. For these tracks, skip commands jump 30 s forward or 15 s back instead of switching tracks. This includes rocker and Menu skip commands. Shuffle is disabled for these tracks.
- For books of separate files set Shuffle to Off and Repeat to Off. Start from File manager plays that file, then the rest of that folder in order, then it stops. It does not enter nearby folders.
- Settings → Playback → Folder order selects File names, Disc / Track, Title, or Newest first. Title uses the tag title, or the name-derived title when the tag is absent. Newest first uses the file modification date; files without a date come last. Equal titles or dates use file name order. The choice applies when you open a new queue. File manager always shows natural name order. CUE and M3U keep their entry order.
- Shuffle Songs shuffles the current queue. Repeat offers Off, One, or All. The queue stays in the playing folder or playlist when you browse elsewhere.
- Recent and audiobook bookmarks keep paths and positions. Recent saves every 15 s, on pause, before USB handover, and at shutdown. Power loss before a save can lose the latest position.

## Music files

- Put audio on a microSD card (FAT32 or exFAT) or internal storage in any folder layout. No preparation tool, database, or scan is needed.
- The player decodes MP3, FLAC, APE, ALAC, AAC-LC, Opus, Ogg Vorbis, QOA, and WAV. See [firmware](firmware.md) and [known issues](known-issues.md) for rate and channel limits.
- The APE decoder accepts format 3990, levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek. Other profiles still need device checks. Large frames delay start and seek.
- Covers come from the current file or a `cover`, `folder`, `front`, or `albumart` JPEG or PNG beside it. The player decodes art when needed. Large images that exceed the decode workspace show no cover.
- Lyrics come from UTF-8 `.lrc` or `.LRC` files next to songs, not embedded tags. The loader reads up to 64 KiB of the file. It keeps at most 160 lyric lines in a 3,072-byte text buffer.

## CUE sheets

- Keep the `.cue` file and its audio files on the same volume. Use relative names in the sheet.
- Single-file and multi-file sheets are supported. Progress and seek start at the picked track. The player does not split the audio.
- Open the `.cue` file in File manager, then select a track. Opening the audio image directly plays it as one file.
- A malformed sheet is rejected without blocking other files. Referenced files must stay on the same volume.

## Playlists and saved files

- Open `.m3u` or `.m3u8` in File manager. Missing files stay listed. Selecting one reports an error. Other entries remain usable. Unsupported references are skipped.
- Settings, Recent, bookmarks, and listening history live in `/.echo` on the card. Keep this directory to retain saved state.
- Old library and cover databases are unused. You can remove `library.db`, `covers.bin`, `build.tmp`, `scan.bin`, `rescan_times.bin`, `favorites.bin`, `folders.bin`, and `upnext.bin` from `/.echo`. Do not remove the directory itself.
- Full audio paths must fit 259 UTF-8 bytes, including the leading slash and volume prefix. Shorten a path that exceeds this limit. One rejected path does not block other files.

## Sound extras

- The equalizer lives under Settings, and it offers presets, user preset files, and the Custom editor. The equalizer stays off for tracks above 96 kHz and in USB DAC mode. ReplayGain lives under Settings → Sound, and it offers Off, Track, or Album gain from file tags.
- Bluetooth lives under Settings, and it pairs, connects, and forgets headphones. To return to wired headphones, pause playback, connect the wire, and press Play.
- Themes live under Settings → Display → Theme, and Accent color stays separate. Portrait values show below labels.

## USB and power

- USB mode is Storage, DAC, or Charge only. DAC is UAC1 at 44.1 or 48 kHz, 16 or 24 bit, without EQ. Music stops in DAC mode. Drives do not appear in DAC mode.
- For copies, connect the player, copy to card or internal storage, eject both drives, then unplug. If unplug comes first, changes can be lost and the player warns.
- Power toggles the screen. With Lock when screen off set to Off, Play and the volume buttons still control playback in the dark. Menu also controls playback when Menu button is set to Next track. Other keys do not turn the screen on. The screen also follows Settings → Display → Screen timeout (10 s through 5 min, or Never). Brightness offers levels 1 through 10.
- Settings → Buttons → Lock when screen off defaults to Off. Set it to On to block all player buttons except Power while the screen is off. A Power tap wakes the screen. Playback continues. This also blocks volume and media keys in USB DAC mode until Power wakes its screen. Headphone controls are not locked.
- Auto off offers Off, 1, 5, or 10 min without a key press. It never acts while music plays or while USB supplies power.
- Hold Power to turn the player off. Settings → Buttons → Power on selects Press or Hold for the next start.
- The player charges on USB, on or off. The charge screen shows the level for 5 s, and then it goes dark. Any key shows it again. Start with a charged battery, because firmware checks voltage before install.

## Settings kept

![Settings](images/settings.png)

- Shuffle, Repeat, Bluetooth, Equalizer, and Sleep timer sit at the top of Settings. Theme and Accent color stay separate. Portrait values show below labels.
- Use Start screen to select the startup screen. See [Startup](#startup).
- Diagnostics is at the end of Settings. For a fault report note Firmware, Last start, Last stack, Last USB, USB errors, and Last update.
