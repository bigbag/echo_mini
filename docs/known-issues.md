# Known issues

This firmware is experimental and it comes with no warranty. For install see [flashing](flashing.md). For unbrick see [recovery](recovery.md). For use see the [user guide](user-guide.md). For scope see [firmware](firmware.md).

## Safety

- Keep volume low before playback. Top volume is near stock maximum.
- The player shuts down on low battery and refuses battery-only start below 3400 mV. Install needs a fresh reading between 3800 and 4400 mV. USB power does not bypass it.
- A power cut during install can leave the player unable to start. Install only with a charged battery. Maskrom recovery is the only known way back.

## Not yet checked on hardware

This branch still needs device checks for playback, pause, seek, resume, manual scan, USB storage, USB DAC, charge-only mode, reconnect, and shutdown. Until then treat timing, charging current, USB compatibility, Bluetooth routing, and screen-off gapless as unproven.

- Confirm DMA and core 1 stop before their memory is reused.
- Host tests do not prove power-loss safety or rollback on odd slot layouts.

## Not supported

- The player has no WebM, WMA, DSD, or NTFS/ext support. Convert WebM Opus with `ffmpeg -i in.webm -c copy out.opus`.
- The player has no embedded CUE tags, binary disc images, or `PREGAP`/`POSTGAP` silence. External `.cue` sheets are supported.
- The player has no Bluetooth PIN pairing, LDAC or other extra codecs, and no speed control.
- The player reads no lyrics inside music files. It reads only `.lrc` files next to songs (UTF-8, 3 KB, 160 lines).
- File manager does not rename, copy, or delete.
- The interface is English Icons only.

## Limited formats

- The APE decoder accepts format 3990, levels 1000 through 5000 in steps of 1000, 8-bit, 16-bit, and 24-bit samples, and mono and stereo channels. Device-tested coverage is format 3990, level 2000, 16-bit stereo, 44.1 kHz, with pause, resume, and seek. Other profiles and gapless playback still need device checks. Large frames delay start and seek. Restart after firmware update before APE play.
- HE-AAC plays its LC core without the high band and it sounds dull. HE-AAC v2 plays in mono.
- ALAC above two channels or with 32-bit samples does not play. AAC above two channels does not play. Opus above stereo, packets above 60 ms, and chained streams are limited. QOA above stereo does not play.
- MP3 gapless needs a LAME tag. Files without one keep a short gap. After seek or mid-track resume, the silent end is not trimmed.
- Low rates (8–32 kHz) play upsampled. The equalizer stays off for tracks above 96 kHz.
- Rare scripts show as `?` (emoji, Arabic, Hebrew, Thai, and others). See the [user guide](user-guide.md) for the covered sets.

## USB and library

- Eject both drives before unplug. Early unplug can lose changes. The card can report as not cleanly closed, so run filesystem repair if asked.
- First connect to a new computer can fail. Unplug and try again.
- DAC is UAC1 only: 44.1 or 48 kHz, 16 or 24 bit, no EQ, about 20 ms delay. Higher rates do not fit. Screen-off DAC, media keys, and Linux/Mac hosts are not yet checked.
- Scan runs in the foreground. Large cards take minutes and block use. Do not connect USB mid-scan.
- Library file is 4 MB. Very large libraries can fill it. Covers grow to 8,192 albums, and art past that is missing.
- macOS `._` files are ignored but take space.

## Reports

Include steps, prior FiiO version, and Diagnostics lines: Firmware, Last start, Last stack, Last USB, USB errors, Last update. Photograph any STALL or FAULT screen and press RST, not Power, to keep the log.
