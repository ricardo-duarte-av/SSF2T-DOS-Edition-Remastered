# Third-party components

| Component | Files | Licence |
|---|---|---|
| **blast** (PKWARE DCL "implode" decompressor) by Mark Adler, from the zlib `contrib/` tree | `third_party/blast.c`, `third_party/blast.h` | zlib licence (see the header of `blast.h`) |
| **puff** (deflate decoder) by Mark Adler, from the zlib `contrib/` tree | `third_party/puff.c`, `third_party/puff.h` | zlib licence |
| **LZMA SDK** (7z reader) by Igor Pavlov | `third_party/lzma/` | Public domain |
| **dr_mp3**, **dr_flac**, **dr_wav** by David Reid | `third_party/dr_*.h` | Public domain (Unlicense) or MIT-0, your choice |
| **stb_vorbis** by Sean Barrett and contributors | `third_party/stb_vorbis.c` | Public domain (Unlicense) or MIT, your choice |
| **stb_image** by Sean Barrett and contributors (artwork loading, Linux version) | `third_party/stb_image.h` | Public domain (Unlicense) or MIT, your choice |
| **stb_truetype** by Sean Barrett and contributors (move list panel text, Linux version) | `third_party/stb_truetype.h` | Public domain (Unlicense) or MIT, your choice |
| **DejaVu Sans** fonts (move list panels, Linux version; copied into the AppImage at build time, with their licence) | not in the repository | Bitstream Vera / DejaVu free font licence |
| **SDL3** (window, OpenGL, sound, gamepads, file dialogs; Linux version, linked statically into the AppImage, downloaded at build time) | not in the repository | zlib licence |
| **DejaVu Sans Mono Bold** glyphs, rasterised to an 8×16 bitmap font for the settings menu | `src/font.h` | Bitstream Vera / DejaVu font licence (free use, modification and redistribution) |

The example bezel `artwork/example_cabinet.png` and the application icon `res/ssf2t.ico` were made for this project and are covered by the project's MIT licence.

The RTPatch reader (`src/rtpatch.h`) is original code written from the reverse-engineered format description of **rtptool** by Sandy Carter (https://github.com/bwrsandman/rtptool, MIT licence), adapted to the format version 2.00 used by the 1995 patches.

## Not included

* The game, *Super Street Fighter II Turbo* (PC CD-ROM, Eurocom / GameTek 1995, © Capcom). You need your own disc.
* The official 1.5 and 1.6 patches (free on PCGamingWiki): put them in the `patches` folder.
* Third-party bezels and artwork. Put any image you like in the `artwork` folder.
