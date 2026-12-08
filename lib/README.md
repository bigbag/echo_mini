# External libraries

Keep external code separate from application code in `src/`.
Keep each library's license, copyright notices, and recorded revision.
Do not reformat external code during an application change.

The upstream README files describe the full libraries.
This repository includes selected source files and uses its own CMake rules.
Build from the repository root, not from a library directory.

| Directory | Use | Source and license |
| --- | --- | --- |
| `ape/` | Monkey's Audio decoder. | Adapted from FFmpeg `apedec.c` and libdemac. See the [source notice](ape/ape.c) and [LGPL-2.1-or-later license](ape/COPYING.LGPLv2.1). |
| `gilb/` | APE hardware acceleration sequence. | GILB commit `2af2ecd84ed3a8aab8cac5dd0cede3684cb5189b`. The [source notice](gilb/ape_accel.c) names the original files and GPL-3.0 terms. |
| `libmad/` | Device MP3 decoder. | libmad 0.16.4. [GPL-2.0-or-later](libmad/COPYING). |
| `faad2/` | Fixed-point AAC decoder. | [Version 2.11.4](faad2/VERSION). [GPL-2.0-or-later](faad2/COPYING). |
| `opus/` | Fixed-point Opus decoder. | [Version 1.6.1](opus/VERSION). [BSD-3-Clause](opus/COPYING). |
| `tremor/` | Integer Ogg Vorbis decoder. | Tremor low-memory branch with Echo Mini patches. [BSD-style license](tremor/COPYING). |
| `qoa/` | QOA reference decoder. | [Pinned revision](qoa/VERSION). [MIT](qoa/LICENSE). |
| `dr_libs/` | Simulator FLAC, MP3, and WAV decoders. | [Pinned revision](dr_libs/COMMIT). [Public domain or MIT-0](dr_libs/LICENSE). |
| `libmad_libc/` | Minimal C library declarations for codec builds. | Project compatibility headers. |

The APE and GILB files contain device adaptations.
The Tremor copy contains local patches.
Do not replace these directories with an upstream release without checking the changes.

CMake selects source files and compiler options in `src/codec/` and `src/platform/`.
Source checks exclude this directory.
The firmware build and image checks still apply to linked library code.

See [CREDITS](../CREDITS.md) for upstream projects and font licenses.
