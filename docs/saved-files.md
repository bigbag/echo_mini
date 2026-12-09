# Saved files

The player stores state in `/.echo` on microSD. Audio files can also live on internal storage. Playback does not require a library database.

Do not delete `/.echo` to fix an unreadable audio file. That directory contains settings and saved positions.

## Files

| File | Content |
| --- | --- |
| `settings.bin` | Display, sound, controls, startup, and playback choices. |
| `resume.bin` | Last audio path, queue source, position, and source entry. |
| `recent.bin` | Five folders with their last file and position. |
| `bookmarks.bin` | Up to 128 audiobook and podcast bookmarks. |
| `history.bin` | Listening records with text and timestamps. |
| `equalizer.bin` | EQ selection and custom bands. |
| `bluetooth.bin` | Saved Bluetooth state and devices. |
| `clock.bin` | Optional time and UTC-offset record. |
| `update.bin` | Last firmware update result. |
| `theme.bin` | Selected theme state. |
| `history-exported.txt` | Last listening-history export position, when exported. |

At startup, the engine creates and reserves space for its state files and `theme.bin`. It grows undersized files without clearing their previous contents. Files can contain unused reserved space after their records. Other files are created when needed.

## Settings

`settings.bin` uses `EMST` magic and version 13. The record has 52 bytes. Its checksum covers bytes 0–47. Retired option slots keep their positions. Byte 45 stores the screen-off lock (0: Off, 1: On). Bytes 18 and 46–47 stay reserved.

Versions 1–12 migrate on load with the screen-off lock set to Off. Removed Music start choices become File manager. The old Views choice remains Views. Album shuffle becomes song shuffle. Other settings retain their values.

Older firmware does not read version 13. It uses defaults after a downgrade.

## Playback locations

A location contains these fields:

| Field | Encoding |
| --- | --- |
| Audio path | 260 bytes, NUL-terminated UTF-8. |
| Queue source | 260 bytes, NUL-terminated UTF-8. A folder or CUE/M3U path. |
| Position | Little-endian `u32`, absolute audio-file milliseconds. |
| Entry | Little-endian `u16`, unshuffled source entry. |

CUE playback subtracts the selected range start when it restores the relative position. If a saved playlist no longer identifies the same file, restore opens the saved audio path rather than a different playlist entry.

## Resume

`resume.bin` uses two checksummed banks. Each version-2 bank has 542 bytes:

| Offset | Content |
| --- | --- |
| 0 | `EMRS` magic. |
| 4 | Version `u32`, value 2. |
| 8 | Sequence `u32`. |
| 12 | Audio path. |
| 272 | Queue source. |
| 532 | Absolute position `u32`. |
| 536 | Source entry `u16`. |
| 538 | Checksum `u32` over bytes 0–537. |

The player writes the other bank and adopts its sequence only after a successful write. A valid record restores paused playback.

Old indexed resume records cannot identify files without their database. The player rejects them and tries the newest path-based Recent entry. It does not delete bookmarks or Recent during that fallback.

## Recent

Version 2 uses two 4096-byte banks with `ERCT` magic. The header contains version, sequence, and count as `u32` values. Entries start at offset 16. Each 526-byte entry stores one playback location. The checksum occupies the final four bytes of the bank.

Recent keeps one entry per audio folder. Playing another file in that folder replaces its entry. The newest folder appears first.

The reader also accepts version-1 banks of 2048 bytes. Their entries contain one audio path and an absolute position. The first version-2 write starts at offset 4096, after both old banks. A failed write leaves the old records readable.

## Bookmarks and history

Bookmarks retain their existing path-derived keys and binary format. A bookmark holds a book key, file key, absolute position, chapter, and completion flags. CUE ranges do not change the stored file position.

History retains its 512-byte slot format and 2048-slot ring. Records contain artist, album, title, playback positions, and timestamps. The player reads this text from the current file record, not an index.

Checksums detect invalid records. They do not make the FAT filesystem safe against every power loss. Eject both USB drives before you unplug the player.

## Unused old files

These files are no longer read or created:

- `library.db`
- `covers.bin`
- `build.tmp`
- `scan.bin`
- `rescan_times.bin`
- `favorites.bin`
- `folders.bin`
- `upnext.bin`

You can remove these files to recover card space. Firmware leaves them in place. Do not remove the retained state files listed above.
