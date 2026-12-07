# Echo Mini Player interface

This is an experimental EchoPod fork for the SNOWSKY ECHO MINI 8 GB and 512 MB. It adds Home navigation and a file interface inspired by [cardputer_adv_player](https://github.com/bigbag/cardputer_adv_player). It uses the existing EchoPod drivers, audio engine, codecs and filesystem support.

## Navigation

Home contains Played, Recent, File manager and Settings. The rocker selects an entry. Play opens it. Back returns to the parent. Hold Back to return Home. Played opens the current track without a reload, seek or change to the pause state. If no track is loaded, Played opens the empty player. Startup restores the last available file paused at its saved position. See [the navigation and audiobook guide](home-views-ru.md) for seeking, folder order and update instructions.

- File manager reads directories directly. The root shows microSD contents and an Internal storage entry when available. It shows non-hidden directories and files, including files outside the current music index. It does not rename, copy or delete files.
- Selecting indexed audio starts that file through the existing player. Ordinary folder playback uses the files in that folder. Browsing other directories does not change the playing queue. Folder queues constrain both song and album shuffle to the current folder. Starting a file replaces the previous Up Next queue.
- Unindexed or excluded audio needs Settings → Library → Music folders / Rescan library before playback. Unsupported files cannot be played. M3U playlists remain available through Settings → Music → Playlists.
- Settings exposes Shuffle and Repeat directly. Equalizer opens the preset picker, including user preset files and the existing Custom editor.
- Recent keeps five folders. Each row shows its folder, last track and saved position. Playing another track in the same folder updates that entry. Selecting a row resolves the saved path in the current index, then resumes the exact file. A missing file stays in the list. A position beyond a shortened file restarts at zero.
- Music retains Artists, Album Artists, Albums, Genres, indexed Folders, All Songs, Playlists and Favorites. Audiobook and podcast shelves move here from Home.

Directory order follows the filesystem. Lists page through a small cache. Long display names are clipped at a UTF-8 boundary; selection uses the complete name. Paths remain limited to 259 UTF-8 bytes plus the terminator. The file browser allows 32 directory transitions, but the scanner has a separate 32-level stack including its root; an internal-volume prefix consumes an additional level. The playback path limit can be reached first. Large directory walks and path searches can take time; they service audio while working.

Both indexers reject an audio path that exceeds 259 UTF-8 bytes, including the leading slash and the internal-volume prefix. The scan reports the error before it replaces the library. Shorten the path and scan again.

Desktop sync uses the saved Folder order setting. Missing or invalid settings use File names.

Settings → Display → Interface style selects Text or Icons. Text is the default. Both styles use the same navigation and playback state. Theme and Accent color remain separate choices. Existing theme packages retain their fonts, wallpaper, custom layouts and player faces. The standard player uses a smaller cover in Text and a larger cover in Icons. Portrait settings show values below their labels. Recent shows the folder, filename and position on separate portrait lines. New Home labels and file-manager errors are English.

## Recent storage

`/.echo/recent.bin` is reserved at 4096 bytes. It contains two 2048-byte banks with a version, sequence number and checksum. Each successful save replaces the other bank. Loading uses the newest valid bank. A torn or corrupt bank can fall back to the preceding complete save. This does not guarantee recovery from filesystem metadata damage or every power failure.

Positions are updated in memory during playback. Writes occur every 15 seconds, on pause, before audio release to USB, at shutdown and before rescan. Failed writes remain pending, with background retries at one-second intervals. A rescan is postponed if Recent, the player resume or spoken bookmarks cannot be saved. Power loss or shutdown before a successful save can still lose the latest position. The file is kept with the existing system files on microSD; it is not a separate internal-storage database.

Paths include the volume. Internal paths use the existing `/:internal/` namespace. Entries remain valid when a library rebuild changes track numbers. They do not identify a physical card: inserting another card with the same path can refer to another file.

## Memory and compatibility

Cover Flow and the Home artwork panel are removed from the active interface. Their display settings are hidden. A saved Cover Flow start screen opens Albums. The Folders start screen opens File manager. Existing option numbers remain unchanged. Settings versions 1–10 migrate to version 11 (52 bytes). The new style defaults to Text when an older file is loaded. Older firmware rejects version 11 and uses default settings. Theme Home scenes are ignored; colours, fonts, wallpaper and Now Playing themes remain supported.

The half-size artwork cache shrinks from seven slots to one. Now Playing keeps its full-size cover. Existing Cover Flow helper code remains in the source for upstream unit coverage, but is not connected to the device interface. Restoring that interface requires restoring its cache capacity.

Linker regions and the image format are unchanged. The build produces `HIFIEC90.IMG` for 8 GB and `MINIV898.IMG` for 512 MB. These two custom images are byte-identical; the filenames match the stock update mechanisms. Model-specific stock recovery images remain different.

USB still detects a host and offers Storage, DAC or Charge only. A charger uses ordinary charging. The previous stabilization changes remain in this build. USB DAC is still UAC1 at 44.1/48 kHz, 16/24 bit, without EQ. FAT16, mirrored FAT32 and single-FAT exFAT are supported. The player refuses unmirrored FAT32 and multi-FAT exFAT before writing to them. This prevents allocation through a stale FAT copy. This phase adds no APE, WMA, DSD, NTFS or ext filesystem support.

See [build instructions](../README.md#developer-commands) and [hardware limits](known-issues.md#device-validation) before installing this branch.
