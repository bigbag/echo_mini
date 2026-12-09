# Flashing Echo Mini Player builds

This guide covers all installs: release builds and builds you made yourself. Read it fully before you flash. Before you flash any own build, make sure you can recover the player ([recovery](recovery.md)).

Keep file-copy updates and maskrom writes separate. A file-copy update uses the running firmware's updater. A maskrom write bypasses it and overwrites raw internal storage.

## First install from stock

The first install goes through the stock updater. Use the stock file name for your model. The stock updater does not know `ECHOMINI.IMG`.

- 8 GB model: `HIFIEC90.IMG`.
- 512 MB model: `MINIV898.IMG`.

Steps:

1. Build the release image. The build writes the same bytes to `build/release/HIFIEC90.IMG` and `build/release/MINIV898.IMG`. Use the name for your model.
2. Remove earlier `HIFIECnn.IMG`, `MINIVnnn.IMG`, and `ECHOMINI.IMG` files from the top level of internal storage. The stock updater selects the highest-numbered image.
3. While the stock firmware runs, copy the intended image to the top level of internal storage under the stock name.
4. Compare checksums of the copy against the build output. The two hashes must match.
5. Unmount both volumes ("ECHO MINI" and the SD card). Eject both drives.
6. Unplug. Take the microSD card out. Restart the player.

The source code does not establish which stock firmware versions or host systems have been tested. Never install an image built for the other model.

## Later updates with the Echo Mini Player updater

The Echo Mini Player updater takes `ECHOMINI.IMG`. It prefers that name over numbered names. This name works only after Echo Mini Player runs. It does not work on the stock firmware.

1. Charge the player first. The updater needs a known charge reading between 3800 mV and 4400 mV, no older than 2 s. It postpones the install ("Update postponed") when the charge is low, high, unknown, or stale. Reconnect USB after charging to retry.
2. Connect the player. It shows "Computer found". Two drives appear: internal storage ("ECHO MINI") and the SD card.
3. Copy the new image to the top level of internal storage as `ECHOMINI.IMG`.
   - Linux: use the internal volume's mount path in place of `/path/to/internal`. Run `cp build/release/HIFIEC90.IMG "/path/to/internal/ECHOMINI.IMG"`, then `cmp build/release/HIFIEC90.IMG "/path/to/internal/ECHOMINI.IMG"`. Continue only if `cmp` reports no difference.
   - Windows (PowerShell): `Copy-Item build\release\HIFIEC90.IMG E:\ECHOMINI.IMG`, with E: the internal drive. Then compare with `Get-FileHash` on both files.
   - macOS: `cp -X build/release/HIFIEC90.IMG "/Volumes/ECHO MINI/ECHOMINI.IMG"`, then `rm -f "/Volumes/ECHO MINI/._ECHOMINI.IMG"` and compare with `shasum -a 256` on both files.
4. Unmount both volumes. Eject both drives. The player shows "Checking ECHOMINI.IMG", then "Installing update" with a percentage, then "Update installed".
5. Unplug. Hold Power to switch off. Switch on again. The new build starts.

Updater rules: [image selection](../src/platform/device/board/update.c) and [installation](../src/platform/device/logic/updater.c).

- It checks the image shape, rows, entry vector, header copy and CRC before writing. It skips an image that is already installed.
- If the image fits each slot, it writes slot 2 first, then slot 1.
- If the image exceeds one slot but fits the firmware area from slot 1, it writes one copy starting at slot 1. Some 8 GB units need this path for a 32 MiB stock image. Losing power during this single-copy path can leave no bootable slot. Recovery then needs maskrom (see [recovery](recovery.md)).
- It reads back every chunk.
- On the 8 GB model, it accepts the stock 8 GB image and refuses the 512 MB image.
- On the 512 MB model, it also tries `ECHOMINI.IMG` first. Without that file, it takes the highest-numbered `MINIVnnn.IMG` (000 to 999). It accepts the stock 512 MB image and refuses the 8 GB image.
- On the 8 GB model it also accepts the highest-numbered `HIFIECnn.IMG` (up to 97) as a fallback name. Prefer `ECHOMINI.IMG`.

Never unplug or power off during "Installing update".

## Going back to the stock firmware

Copy the stock image for your model with the Echo Mini Player updater. Check the model name first. The 8 GB updater refuses the 512 MB image, and the 512 MB updater refuses the 8 GB image.

1. Remove earlier update images from the top level of internal storage: `ECHOMINI.IMG`, `HIFIECnn.IMG`, and `MINIVnnn.IMG`. The updater tries `ECHOMINI.IMG` before numbered files.
2. Copy the stock image to the top level of internal storage: `HIFIECnn.IMG` for the 8 GB model, `MINIVnnn.IMG` for the 512 MB model.
3. Compare checksums of the copy against the stock file. The two hashes must match.
4. Unmount both volumes. Eject both drives. The player installs the stock firmware.
5. Unplug. Hold Power to switch off. Switch on again. The stock firmware starts.

When the player does not start at all, use [maskrom recovery](recovery.md) instead.

## Fallback: a direct maskrom write (experts only)

Use this only when neither the stock updater nor the Echo Mini Player updater takes the file. This writes raw slots. Verify your model layout first. Wrong sectors destroy the firmware.

The commands below use the measured 8 GB layout: slot 1 at rockusb sector 0, slot 2 at sector 69632 (`0x11000`). Do not use these sector numbers for the 512 MB model or Neo. Confirm the slot locations from your player's layout before you write. Read both first sectors. Each must be 512 bytes with `RKnanoFW` at offset `0x1F8`. These signatures alone do not prove the slot locations.

1. Build the release image and cut the slot contents:

   ```sh
   cmake --preset release &&
   cmake --build --preset release &&
   head -c 5242880 build/release/HIFIEC90.IMG > build/release/slot.bin &&
   test "$(wc -c < build/release/slot.bin)" -eq 5242880
   ```

2. Enter maskrom ([recovery](recovery.md), step 2). Connect only the target player.
3. Run this chain from the repository root. Stop if any check fails. It checks both headers, then writes and verifies the full 5 MiB in slot 2 before it writes slot 1.

   ```sh
   cd tmp/rkdeveloptool &&
   check_dir=$(mktemp -d ./verify.XXXXXX) &&
   test "$(wc -c < ../../build/release/slot.bin)" -eq 5242880 &&
   ./rkdeveloptool ld | tee "$check_dir/devices.txt" &&
   test "$(grep -c '^DevNo=' "$check_dir/devices.txt")" -eq 1 &&
   grep -q 'Maskrom' "$check_dir/devices.txt" &&
   ./rkdeveloptool td &&
   ./rkdeveloptool rl 0 1 "$check_dir/slot1-header.bin" &&
   ./rkdeveloptool rl 69632 1 "$check_dir/slot2-header.bin" &&
   test "$(wc -c < "$check_dir/slot1-header.bin")" -eq 512 &&
   test "$(wc -c < "$check_dir/slot2-header.bin")" -eq 512 &&
   test "$(tail -c 8 "$check_dir/slot1-header.bin")" = RKnanoFW &&
   test "$(tail -c 8 "$check_dir/slot2-header.bin")" = RKnanoFW &&
   ./rkdeveloptool wl 69632 ../../build/release/slot.bin &&
   ./rkdeveloptool rl 69632 10240 "$check_dir/slot2-readback.bin" &&
   cmp ../../build/release/slot.bin "$check_dir/slot2-readback.bin" &&
   ./rkdeveloptool wl 0 ../../build/release/slot.bin &&
   ./rkdeveloptool rl 0 10240 "$check_dir/slot1-readback.bin" &&
   cmp ../../build/release/slot.bin "$check_dir/slot1-readback.bin" &&
   ./rkdeveloptool rd
   ```

   Every read has an output file, as required by the pinned tool. `cmp` must report no difference. The restart runs only after both full read-backs match. Verification files stay in the ignored `tmp/` tree.

## What to check after an install

- **Home screen:** Played, Recent, File manager, and Settings. Without a usable card, Home reports no card and settings do not persist.
- **Settings → Diagnostics → Firmware:** the commit you built.
- **Keys:** Settings → Diagnostics → Key test.
- **Power:** a tap turns the screen off and on. Holding Power for 2 s switches the player off. With a cable in, it shows the charge screen instead. Holding Power again turns the player back on.
- **USB:** "Computer found" appears, and the drives mount within about 10 s.
- **Card:** on the first start with a card, the player creates `/.echo` for saved state, including settings, resume, Recent, bookmarks, and listening history. It does not build a library index or scan the card in the background. If the card has no room for a state file, it says "The card is full".

## When something goes wrong

| Symptom | Next step |
|---|---|
| Black screen, but the drives appear over USB | Copy a fixed image with the updater |
| Black screen and nothing over USB | Use [maskrom recovery](recovery.md), then a direct maskrom write of a fixed image |
| "Update not installed" | The file is not a valid image for this player. Rebuild it and copy it again |
| "Update failed" | Copy the file again and retry before turning the player off |
| A STALL or FAULT screen | Photograph the values, then press RST, not Power, to preserve the Diagnostics record |
