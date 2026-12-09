# Known issues

This firmware is experimental and it comes with no warranty. For install see [flashing](flashing.md). For unbrick see [recovery](recovery.md). For use see the [user guide](user-guide.md). For scope see [firmware](firmware.md).

## Safety

- Keep volume low before playback. Increase it slowly after you connect headphones.
- The player shuts down on low battery and refuses battery-only start below 3400 mV. Install needs a fresh reading between 3800 and 4400 mV. USB power does not bypass it.
- A power cut during install can leave the player unable to start. Install only with a charged battery. If neither firmware slot boots, use maskrom recovery.

## After audio or storage changes, re-check on hardware

Re-check playback, pause, seek, resume, folder and playlist navigation, USB storage, USB DAC, charge-only mode, reconnect, and shutdown. Timing, charging current, USB compatibility, Bluetooth routing, and screen-off gapless stay unproven until checked. Device-tested format coverage stays narrow (see Limited formats).

- Confirm DMA and core 1 stop before their memory is reused.
- Host tests do not prove power-loss safety or rollback on odd slot layouts.

## Screen-off button lock

The screen-off button lock works during playback on an 8 GB Echo Mini with build `c4657d0`, as confirmed by its owner. See [controls](user-guide.md#usb-and-power).
The lock in USB DAC mode, on the 512 MB model, and on Neo still needs separate hardware checks.

## Not supported

- The player has no WebM, WMA, DSD, or NTFS/ext support. Convert WebM Opus with `ffmpeg -i in.webm -c copy out.opus`.
- The player has no embedded CUE tags, binary disc images, or `PREGAP`/`POSTGAP` silence. External `.cue` sheets are supported.
- The player has no Bluetooth PIN pairing, LDAC or other extra codecs, and no speed control.
- The player reads UTF-8 `.lrc` or `.LRC` files next to songs, not embedded lyrics. It reads up to 64 KiB and retains at most 160 lyric lines in a 3,072-byte text buffer.
- File manager does not rename, copy, or delete.
- The interface is English Icons only.

## Limited formats

- The APE decoder accepts format 3990, levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek. Other profiles and gapless playback still need device checks. Large frames delay start and seek. Restart after firmware update before APE play.
- HE-AAC plays its LC core without the high band and it sounds dull. HE-AAC v2 plays in mono.
- ALAC above two channels or with 32-bit samples does not play. AAC and QOA above two channels do not play.
- Device Opus playback supports mono or stereo at 48 kHz. Packets must fit 4,096 bytes and 120 ms. Chained Ogg streams are not supported.
- MP3 gapless needs encoder delay and padding in a LAME tag. Without them, encoder padding remains. After a mid-file seek or resume, end padding can remain.
- Low rates (8–32 kHz) play upsampled. The equalizer stays off for tracks above 96 kHz.
- Unsupported characters show as `?`. See the covered sets in the [font configuration](../assets/fonts/glyph_pack.json). Emoji and scripts such as Arabic, Hebrew, and Thai are not included.

## USB and files

- Eject both drives before unplug. Early unplug can lose changes. The card can report as not cleanly closed, so run filesystem repair if asked.
- First connect to a new computer can fail. Unplug and try again.
- DAC is UAC1 only: 44.1 or 48 kHz, 16 or 24 bit, without EQ. Its audio queue targets 20 ms; total host-to-output latency is not measured. Higher rates do not fit. Screen-off DAC, media keys, and each host need separate device checks.
- Full audio paths have a 259-byte UTF-8 limit, excluding the terminator. Count the leading slash and volume prefix. A file with a longer path can appear in File manager but cannot play. A folder with a longer path cannot open. Shorten the path. Other files remain usable.
- macOS `._` files are ignored but take space.
- Cover decoding has a fixed workspace. Large or unsupported images show no cover. Audio playback does not require art.
- Small JPEG covers can show colour and detail errors when enlarged.

## Reports

Include steps, prior FiiO version, and Diagnostics lines: Firmware, Last start, Last stack, Last USB, USB errors, Last update. Photograph any STALL or FAULT screen and press RST, not Power, to keep the log.
