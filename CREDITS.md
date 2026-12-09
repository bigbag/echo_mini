# Credits

Echo Mini Player is based on [EchoPod by BasilSkyWalk](https://github.com/BasilSkyWalk/echopod) and uses GPL-3.0-or-later (`LICENSE`).
External components keep their own licenses. See [the library index](lib/README.md).

- **[ReChord](https://github.com/brnomt/ReChord)** (GPL-3.0): Echo Mini hardware research, drivers, and recovery instructions. See [Device specifications](docs/device-specifications.md).
- **The livetrack.club Echo Mini debrick guide**, on which the maskrom recovery steps build.
- **[libmad](https://codeberg.org/tenacityteam/libmad)** 0.16.4, by Underbit Technologies and the Tenacity team (GPL-2.0-or-later): the MP3 decoder on the player (`lib/libmad`).
- **[Apple Lossless Audio Codec](https://github.com/macosforge/alac)** by Apple (Apache-2.0): the project's ALAC decoder (`src/codec/alac.c`) follows its reference decoder's algorithm; no Apple code is included.
- **[FAAD2](https://github.com/knik0/faad2)** 2.11.4, by M. Bakker, Nero AG and the FAAD2 contributors (GPL-2.0-or-later): the AAC decoder on the player and in the simulator (`lib/faad2`, built fixed-point and AAC-LC only).
- **[Opus](https://opus-codec.org)** 1.6.1, by the Xiph.Org Foundation, Skype, Octasic, Jean-Marc Valin, Timothy B. Terriberry, CSIRO, Gregory Maxwell, Mark Borgerding and Erik de Castro Lopo (BSD-3-Clause): the Opus decoder on the player and in the simulator (`lib/opus`, built fixed-point, decoder only).
- **[Tremor](https://gitlab.xiph.org/xiph/tremor)** 1.0.0 (lowmem), by the Xiph.Org Foundation (BSD-3-Clause), as patched in [echo-mini-newfw](https://github.com/berettavexee/echo-mini-newfw): the integer Ogg Vorbis decoder in `lib/tremor`, with its adapter in `src/platform/vorbis`.
- **[QOA](https://github.com/phoboslab/qoa)** by Dominic Szablewski (MIT): the QOA decoder on the player and in the simulator (`lib/qoa`, the reference implementation, with `src/codec/qoa.c` as a streaming adapter; `tools/qoa_fixture.py` follows its encoder for the test fixtures).
- **[dr_libs](https://github.com/mackron/dr_libs)** by David Reid (public domain or MIT-0): FLAC, MP3 and WAV decoding in the simulator (`lib/dr_libs`).
- **FFmpeg and libdemac**: the source of the adapted Monkey's Audio decoder in `lib/ape`. See its LGPL-2.1-or-later license and source notices.
- **GILB**: the APE hardware register sequence in `lib/gilb/ape_accel.c`. The source records the commit and GPL-3.0 terms.
- **[Inter](https://github.com/rsms/inter)** by Rasmus Andersson and the Inter project authors (SIL Open Font License 1.1): the UI font, pre-rendered into `src/fonts` (`assets/fonts/inter/OFL.txt`).
- **[rkdeveloptool](https://github.com/rockchip-linux/rkdeveloptool)** by Rockchip (GPL-2.0): used for maskrom recovery. It isn't included; `tools/patch_rkdeveloptool.py` patches a checkout for the Echo Mini.
- **chuqiao ([foxchuqiao](https://github.com/foxchuqiao))**: the first Simplified Chinese interface translation in earlier releases (pull request 11).
- **velppa ([velppa](https://github.com/velppa))**: the comparison with FiiO's 4.0.0 firmware behind 0.9.1 (issue 12), made with Claude Code.
- **[pid.codes](https://pid.codes)**: the USB vendor ID `1209`.

Snowsky and FiiO are trademarks of their owners. Echo Mini Player is not made, endorsed or supported by FiiO.
