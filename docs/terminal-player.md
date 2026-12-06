# Echo Mini Player interface

This is an experimental EchoPod fork for the SNOWSKY ECHO MINI 8 GB and 512 MB. It adds a list interface inspired by [cardputer_adv_player](https://github.com/bigbag/cardputer_adv_player). It uses the existing EchoPod drivers, audio engine, codecs and filesystem support.

## Navigation

Home contains File manager, Play mode, Equalizer, System settings, Recent, Music and Diagnostics. Now Playing appears after a track is loaded. The volume rocker moves through lists. Play opens the selected item. Back returns to the parent. Hold Back to return Home. Existing playback, screen-off and USB controls remain available.

- File manager reads directories directly. The root shows microSD contents and an Internal storage entry when available. It shows non-hidden directories and files, including files outside the current music index. It does not rename, copy or delete files.
- Selecting indexed audio starts that file through the existing player. Ordinary folder playback uses the files in that folder. Browsing other directories does not change the playing queue. Album shuffle retains the existing library-wide behavior.
- Unindexed or excluded audio needs System settings → Library → Music folders / Rescan library before playback. Unsupported files cannot be played. M3U playlists remain available through Music → Playlists.
- Play mode exposes the existing Shuffle and Repeat choices. Equalizer opens the preset picker, including user preset files and the existing Custom editor.
- Recent keeps five folders. Each row shows its folder, last track and saved position. Playing another track in the same folder updates that entry. Selecting a row resolves the saved path in the current index, then resumes the exact file. A missing file stays in the list. A position beyond a shortened file restarts at zero.
- Music retains Artists, Album Artists, Albums, Genres, indexed Folders, All Songs, Playlists and Favorites. Audiobook and podcast shelves move here from Home.

Directory order follows the filesystem. Lists page through a small cache. Long display names are clipped at a UTF-8 boundary; selection uses the complete name. Paths remain limited to 259 UTF-8 bytes plus the terminator. The file browser supports 32 nested directories. Large directory walks and path searches can take time; they service audio while working.

The default theme and any saved theme remain available. Select System settings → Display → Theme → Phosphor for green text and a flat green selection. This phase does not add a new font or new language packs. New interface labels and error messages are English.

## Recent storage

`/.echo/recent.bin` is reserved at 4096 bytes. It contains two 2048-byte banks with a version, sequence number and checksum. Each successful save replaces the other bank. Loading uses the newest valid bank. A torn or corrupt bank can fall back to the preceding complete save. This does not guarantee recovery from filesystem metadata damage or every power failure.

Positions are updated in memory during playback. Writes occur every 15 seconds, on pause, before audio release to USB, at shutdown and before rescan. Failed writes remain pending, with background retries at one-second intervals. A rescan is postponed if Recent cannot be saved. Power loss or shutdown before a successful save can still lose the latest position. The file is kept with the existing system files on microSD; it is not a separate internal-storage database.

Paths include the volume. Internal paths use the existing `/:internal/` namespace. Entries remain valid when a library rebuild changes track numbers. They do not identify a physical card: inserting another card with the same path can refer to another file.

## Memory and compatibility

Cover Flow and the Home artwork panel are removed from the active interface. Their display settings are hidden. A saved Cover Flow start screen opens Albums. The Folders start screen opens File manager. Existing settings format and option numbers remain compatible. Theme Home scenes are ignored; colours, fonts, wallpaper and Now Playing themes remain supported.

The half-size artwork cache shrinks from seven slots to one. Now Playing keeps its full-size cover. Existing Cover Flow helper code remains in the source for upstream unit coverage, but is not connected to the device interface. Restoring that interface requires restoring its cache capacity.

Linker regions and the image format are unchanged. The build produces `HIFIEC90.IMG` for 8 GB and `MINIV898.IMG` for 512 MB. These two custom images are byte-identical; the filenames match the stock update mechanisms. Model-specific stock recovery images remain different.

USB still detects a host and offers Storage, DAC or Charge only. A charger uses ordinary charging. The previous stabilization changes remain in this build. USB DAC is still UAC1 at 44.1/48 kHz, 16/24 bit, without EQ. Local codec and FAT32/exFAT capabilities are unchanged. This phase adds no APE, WMA, DSD, NTFS or ext filesystem support.

## Verification

Validation on 2026-12-06: all 189 CTest checks pass. The application suite has 234 cases; the new Recent store and file manager suites have 10 and 11 cases. The target audit reports 95,582 of 131,072 bytes in its src/ static RAM budget, with no heap use. This audit is separate from the complete linked firmware memory map.

The host tests cover directory paging, Back history, independent playback and browsing, both volume paths, UTF-8 names, path limits, missing storage and unindexed files. Recent tests cover the five-folder limit, persistence, corrupt and truncated banks, failed writes, retry timers and clock wrap. They also cover pause, USB release, shutdown, rescan, restart, changed track numbers, a shortened file and exact playback failure without skipping to another file.

Application tests follow the new menu. Tests for removed Cover Flow and Home artwork behavior are replaced by interface tests. Audio engine, codec, USB, updater, battery and filesystem regression suites remain enabled. Headless screenshots use synthetic WAV files on a simulated microSD and internal volume. Simulator frame timings are not device performance measurements.

See [stabilization.md](stabilization.md) for Linux build instructions and outstanding hardware checks. Neither ECHO MINI variant has been flashed or physically tested in this workspace. Screen-off gapless playback, Bluetooth routing, USB host compatibility, update/rollback and power-loss behavior still need device validation.
