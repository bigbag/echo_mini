# Recovering a player through maskrom

If the player does not start at all, the chip maskrom mode can still write the stock firmware back from a computer over USB. This is the last resort and it destroys data. The normal way back to the stock firmware is a file copy (see [Going back to the stock firmware](flashing.md#going-back-to-the-stock-firmware)).

Maskrom writes go straight to internal storage, below the file system. A wrong command can leave the player unable to start until a later write succeeds. Follow the steps exactly. Do not run any command not listed here.

This covers only the **8 GB** model. Never write an image built for another model.

The procedure follows the ReChord Linux debrick guide and the livetrack.club debrick guide. The repository does not establish which player and host combinations have been tested with this procedure.

## What you need

- The stock firmware for your model, from the official Echo Mini firmware page. Only the **8 GB** model is covered here.
- A data USB cable (not charge-only), plugged into a port on the computer itself, not a hub.
- A paperclip for the RST hole.
- The patched `rkdeveloptool` (below). Never use any other `rkdeveloptool` binary: the upstream tool does not know this device.

Internal storage may be wiped. If the player still shows its drive over USB, copy off anything you want to keep first. If you can still see the drive, remove any `HIFIECnn.IMG` file from the top level of internal storage before you write. The stock firmware installs such a file at its first start, and that would put the old image straight back.

## 1. Build the patched `rkdeveloptool` (once)

The upstream tool needs a 5000 ms command timeout, 32 sectors per transfer, and maskrom detection for USB ID `2207:262d`. `../tools/patch_rkdeveloptool.py` applies these changes and uses the device descriptor to identify this maskrom device. It prints `ok: Echo Mini changes applied`. It refuses a source it does not recognise or one that is already patched.

Build it inside the ignored `tmp/` directory, not inside the repo sources:

### Windows

Install [MSYS2](https://www.msys2.org) as in [development](development.md#windows). Add `mingw-w64-clang-x86_64-autotools`, `mingw-w64-clang-x86_64-libusb` and `git`. Then, in an MSYS2 CLANG64 shell, from the repository folder:

```sh
mkdir -p tmp && cd tmp
git clone https://github.com/rockchip-linux/rkdeveloptool.git
cd rkdeveloptool
git checkout 304f073752fd25c854e1bcf05d8e7f925b1f4e14
python ../../tools/patch_rkdeveloptool.py .
autoreconf -fi
mkdir -p build-clang64 && cd build-clang64
../configure --prefix=/clang64
make AM_CPPFLAGS='-Wall -Wextra -Wreturn-type -fno-strict-aliasing -D_FILE_OFFSET_BITS=64 -D_LARGE_FILE $(LIBUSB1_CFLAGS)'
./rkdeveloptool -v
cd ..
cp build-clang64/rkdeveloptool.exe .
```

The `make` line drops the upstream `-Werror`, as the MSYS2 package does. The tool prints `rkdeveloptool ver 1.32`. The copy puts it in `tmp/rkdeveloptool`, the path used below and in [flashing](flashing.md). It needs `C:\msys64\clang64\bin` on the PATH when it runs.

### macOS

```sh
brew install libusb automake autoconf pkgconf
mkdir -p tmp && cd tmp
git clone https://github.com/rockchip-linux/rkdeveloptool.git
cd rkdeveloptool
git checkout 304f073752fd25c854e1bcf05d8e7f925b1f4e14
python3 ../../tools/patch_rkdeveloptool.py .
./autogen.sh && ./configure && make CXXFLAGS="-g -O2 -Wno-vla-cxx-extension"
./rkdeveloptool -v
```

Apple clang treats two run-time-sized arrays in the upstream `main.cpp` as errors. The `CXXFLAGS` work around that.

### Linux

Install a C++ compiler, make, git, Python 3, autoconf, automake, libtool, pkg-config, and the libusb development files with your package manager. From the repository root:

```sh
mkdir -p tmp && cd tmp
git clone https://github.com/rockchip-linux/rkdeveloptool.git
cd rkdeveloptool
git checkout 304f073752fd25c854e1bcf05d8e7f925b1f4e14
python3 ../../tools/patch_rkdeveloptool.py .
./autogen.sh && ./configure && make
./rkdeveloptool -v
```

## 2. Enter maskrom

1. Unplug USB. Press the **RST** hole with the paperclip so the player is fully off. Do not use the Power button.
2. Hold **every button except Power**: play/pause, menu, back and the volume rocker.
3. Still holding, plug the USB cable in. Let go after 2–3 seconds.
4. The screen stays completely black. That is expected.

### Windows only: bind maskrom to WinUSB (once per computer)

1. With the player in maskrom, Windows lists `USB\VID_2207&PID_262D` with no driver.
2. Run [Zadig](https://github.com/pbatard/libwdi/releases) (signed by Akeo Consulting) and allow the admin prompt.
3. Options → List All Devices. Pick the entry whose USB ID reads `2207` `262D` (it shows as "Unknown Device #1"). Check both numbers: replacing another device driver breaks that device.
4. Set the target to WinUSB and click Install Driver.

Only maskrom mode uses this ID, so the normal USB drives of the player stay unaffected.

## 3. Check the connection

From `tmp/rkdeveloptool`, with only the target player connected:

```sh
./rkdeveloptool ld
./rkdeveloptool td
```

Continue only when `ld` shows exactly one device in `Maskrom` mode and `td` says `Test Device OK.`

## 4. Write the stock firmware

1. Check the image. For stock 3.7.0 (`HIFIEC37.IMG`), `sha256` must be `eba715acbc55875fd3be4b9b1f5f58c777bca130049320043ffc09bc2866b228`.
2. Use the verified image in the tool directory, or give its full path. Write it, then restart only if the write succeeds:

   ```sh
   ./rkdeveloptool wl 0 HIFIEC37.IMG &&
   ./rkdeveloptool rd
   ```

   `wl` writes 32 MiB in small transfers and prints about 2,000 progress lines up to 100%. Do not unplug. Do not let the computer sleep before it finishes. `rd` prints `Reset Device OK.`
3. The player should start the stock firmware. When it stays black, unplug USB, press RST, then press Power. Settings → About shows the version you wrote.

## Rules

- Never run `db`: it fails on this boot ROM and can wedge USB. Never write anything except the whole stock image: no `ul`, `ef`, `wlx`, unpacked parts or RKAF tools.
- When a command fails or hangs (more than about one minute with no progress), the session is wedged. Press Ctrl+C, unplug, press RST, enter maskrom again and start over from `ld`.
- When `wl` fails twice the same way, try another USB port, cable or computer. The ReChord recoveries ran from Linux, which is the fallback.
- A failed `wl` can leave the player unable to start until a later `wl` succeeds.

## When it goes wrong

| Symptom | Try |
|---|---|
| Nothing with `2207:262d` appears | Repeat step 2. Use a data cable and a port directly on the computer. |
| `ld` says `Loader`, not `Maskrom` | The patch did not apply. Rebuild the tool. |
| `ld` lists nothing on Windows | Bind the device to WinUSB with Zadig (step 2). |
| `td` hangs or times out | Unplug, press RST, and start again. On Linux, disable USB autosuspend first. |
| The player will not start after `rd` | Press RST, wait 10 s, then press Power. |
