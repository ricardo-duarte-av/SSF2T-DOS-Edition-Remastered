# SSF2T DOS Edition Remastered

**The forgotten PC CD-ROM version of *Super Street Fighter II Turbo* (Eurocom / GameTek, 1995), running natively on modern Windows and Linux. No DOSBox, no compromises: its exclusive CD soundtrack plays, and gamepads, CRT filters, bezels and a full settings menu are added on top.**

*[Leggimi in italiano](README.it.md)*

![Title screen with the CRT filter and the example bezel](docs/screenshots/title.png)

## Why this version matters

The 1995 DOS port of *Super Street Fighter II Turbo* is one of the most unusual versions of the game, and one of the easiest to lose:

* **🎵 A soundtrack you won't hear anywhere else.** The CD-ROM edition has its own arranged music, played as CD audio tracks. It isn't in the arcade original, the floppy release (which uses MIDI) or any later collection, and many players consider it one of the best soundtracks *Super Turbo* ever had.
* **🥊 Giant sprites.** At the 320×200 DOS resolution the fighters fill much more of the screen than in other versions, which gives fights an in-your-face feel.
* **🎨 Its own palettes.** Several colour choices differ from the original and give the port a look of its own.

Running it today is a chore: DOS extender, CD checks, Sound Blaster setup, CD audio that emulators often get wrong, and a frame-rate bug in the options screen that has been there since 1995. **This project makes the original disc playable again with one click, and keeps it playable.** The game's own code and data are used unchanged, so what you see and hear is the 1995 version.

## What the remaster adds

![The F1 settings menu](docs/screenshots/settings_menu.png)

* **⚙️ In-game settings menu (F1 or Back + Start)**, usable with keyboard or pad, with the game paused while it is open
* **📺 Modern video**: Direct3D 11, window or borderless fullscreen (Alt + Enter), 4:3 / integer-scaled / stretched, and **Sharp, Smooth, Scanline and CRT** filters (curvature, phosphor mask, glow, vignette)
* **🖼️ Artwork and bezels**: drop any PNG/JPG into `artwork`. Opaque images fill the sides; transparent bezels go over the game, with adjustable game size. An original cabinet example is included.
* **🎮 Gamepads**: XInput (Xbox and compatibles) for two players, remappable buttons, D-pad and stick, and working game menus
* **🎵 The CD soundtrack**, read from your own disc image and mixed with the original sound effects, with separate music and effects volume
* **👹 Akuma and Super character shortcuts**: pick the secret boss, or the old "Super" version of any fighter, with one button held, no code needed (optional)
* **📜 Move list panels**: at the sides of the game, the Super Combo, special moves and tips of your character, changing with the cursor on the select screen
* **🎵 Music speed-up fix**: the fast "near KO" music no longer carries over into the next rounds (a bug of the 1995 game)
* **🌍 Multi-language**: English, Italiano, Português, Español (menu and setup)
* **💿 One-click setup** from almost any disc image (CUE/BIN, MDS/MDF, CCD/IMG, NRG, ISO + MP3/OGG/FLAC/WAV tracks), or from an existing installation, **and the official 1.5 / 1.6 patches applied automatically**
* **📁 Fully portable**: one folder and relative paths only. Rename it, move it, put it on a USB stick.
* **🐞 Fixes**: the 1995 options-screen speed bug is gone thanks to a proper frame limiter; F12 screenshots

The game code runs unmodified. No game file is part of this project. **You need your own copy of the CD.**

---

## Quick start

1. Download `ssf2t.zip` from the [Releases](../../releases) page, or [build it](#building), and extract it to any folder.
2. Run **`ssf2t.exe`**. On the first run the setup asks for **your disc image**.
3. Wait a few seconds while the game files are unpacked and the CD audio tracks are converted, then play.

To run the setup again (for example with a better image), start `ssf2t.exe --setup`, or delete the `game` folder.

### Linux

A native Linux version is available as a single AppImage, with the same features. No Wine, no Proton, no 32-bit libraries.

1. Download `SSF2T-x86_64.AppImage` from the [Releases](../../releases) page.
2. `chmod +x SSF2T-x86_64.AppImage`, then run it. The setup asks for your disc image, as on Windows.

Everything the setup creates, the settings and the `patches` and `artwork` folders go into **`ssf2t-data` next to the AppImage**. Any controller SDL recognises works as a gamepad. Details, requirements and how it works: **[docs/LINUX.md](docs/LINUX.md)**.

### Supported disc images

| Format | Notes |
|---|---|
| **.cue + .bin** | single-file or one file per track. Tracks can also be **WAV, MP3, OGG or FLAC** (`FILE "x.mp3" MP3` etc.) |
| **.mds + .mdf** | Alcohol 120% |
| **.ccd + .img** (+ .sub) | CloneCD |
| **.nrg** | Nero (v1 and v2, DAO and TAO) |
| **.iso + audio files** | a data-track ISO with the audio tracks next to it as WAV/MP3/OGG/FLAC. Any name works as long as it contains the track number (`Track 02.mp3`, `SF2 - 02.flac`…) |
| **.bin / .img without a sheet** | data track only: the game works, but without music |

The image must be the **CD version**. That is the one with the Red Book soundtrack; the floppy version uses MIDI and is not supported.

**Already have an installed game folder?** Cancel the file picker. The setup then offers to copy an existing installation (for example one already patched to **1.6**), and afterwards asks for the disc image to take the music from.

### Supported game versions

| Version | `SF2TURBO.EXE` | |
|---|---|---|
| 1.0, original CD (US) | 1,900,544 bytes, CRC32 `bf996840` | installed from the disc by the setup |
| 1.5, official US patch | 1,908,736 bytes, CRC32 `8720f0dc` | 1.0 + the 1.5 patch |
| 1.6, official patch | 1,818,624 bytes, CRC32 `e656242b` | 1.5 + the 1.6 patch: **recommended** |

### Official patches: the `patches` folder

Version 1.0 has bugs that the official patches fix, Akuma's included. The 1.5 patch also adds the MIDI music, the sound card setup and more. Put the patches in a **`patches`** folder next to `ssf2t.exe`, exactly as you downloaded them. They are free on [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Super_Street_Fighter_II_Turbo). The setup applies them automatically, in the right order:

```
ssf2t\
  patches\
    ssf2t.zip                  1.0 -> 1.5 (US)
    SF2TUSC6.ZIP               1.5 -> 1.6
    pat-01643-ssf2tukc5.7z     1.0 -> 1.5 (UK)
    pat-01643-ssf2tukc6.7z     1.5 -> 1.6
```

* `.zip`, `.7z`, self-extracting `.exe` and plain `PATCH.RTP` files are all read, also archives inside archives.
* Each patch carries checksums of the files it starts from, so the loader picks only the ones that fit your files and chains them (1.0 → 1.5 → 1.6). The others are skipped and nothing is touched. A patch is applied whole or not at all.
* Patches added later are applied at the next start, with no need to run the setup again. `ssf2t.log` lists what was applied.
* The patches are read by the loader's own RTPatch reader, and the result is identical, byte for byte, to the original DOS `PATCH.EXE`.

The UK 1.5 patch is for the UK disc. Only the US disc has been tested so far: if you have a UK disc and it is not recognised, please open an issue with the size and CRC shown in the message.

Any other executable is rejected with a message showing its size and CRC. See [docs/PORTING.md](docs/PORTING.md) to add a version.

---

## Folder layout and portability

Everything lives next to `ssf2t.exe`, and only **relative paths** are used. You can **rename or move the folder**, put it on a USB stick or another PC, and it keeps working.

```
ssf2t\
  ssf2t.exe        the loader
  ssf2t.ini        your settings (created on first change)
  ssf2t.log        log of the last run (useful for bug reports)
  artwork\         bezels / backgrounds (PNG, JPG, BMP)
  screenshots\     F12 screenshots
  game\            created by the setup: the game files (high scores are saved here too)
  cd\              created by the setup: what the game sees on its "CD" (drive Q:)
  audio\           created by the setup: one WAV per CD audio track + disc.txt
```

`game`, `cd` and `audio` are made from your own disc. Don't share them.

---

## Controls

| Key | Action |
|---|---|
| **F1**, or **Back + Start** on the pad | settings menu (the game pauses) |
| **Alt + Enter** | window / borderless fullscreen |
| **F12** | screenshot |

**Gamepad** (XInput: Xbox 360 / One / Series and compatibles). Controller 1 is player 1 and controller 2 is player 2. The D-pad or the left stick moves. The default buttons are **X Y RB** for punches (light, medium, heavy) and **A B RT** for kicks. **Start** works as Enter and **Back** as Esc. The pad works in the game's menus too.

Keep the game's own control options set to **keyboard**: the pad sends the keys configured for each player.

## Secrets of the PC version

The original codes work, keyboard or pad:

* **Play as Akuma**: on the player select screen, rest the cursor about 2 seconds each on **Ryu → T. Hawk → Guile → Cammy → Ryu**, then press **Jab** (light punch). Be quick between stops: the select screen has a time limit.
  **Shortcut:** set *F1 → Game → Akuma* to *Back/Tab + Jab*. Then put the cursor on Ryu, hold **Back** on the pad (or **Tab** on the keyboard) and press Jab. The loader completes the game's own code for you, so it works exactly like the original.
* **"Super" (old) version of a character**: select with Jab, quickly enter the character's 4-direction code, then press Jab again. For example, Ryu is Right, Right, Right, Left. You only have about one second.
  **Shortcut:** set *F1 → Game → Super characters* to *Hold Start/Backspace*. Then hold **Start** on the pad (or **Backspace** on the keyboard) while you select the character with any button. The loader types the game's own code for that character, so it works exactly like the original (you hear the character's name again). Super versions have no Super Combo.
* **Colours**: each punch and kick button picks a different colour. Holding one or two buttons while choosing gives two more.

## Settings menu (F1)

* **Video**: window or fullscreen; aspect (4:3, integer-scaled 4:3, stretch); filter (**Sharp**, **Smooth**, **Scanline**, **CRT**); scanline strength; curvature, phosphor mask, glow and vignette for CRT
* **Artwork**: pick an image from the `artwork` folder, choose how it fits, set the game size (to line up with a bezel's window), **move list panels** (off, player 1, player 2), and open the folder
* **Audio**: music volume, effects volume
* **Game**: **language** (English, Italiano, Português, Español), frame limiter, **Akuma shortcut**, **Super characters shortcut**
* **Player 1 / 2 pad**: assign the six attacks to any button (A B X Y LB RB LT RT L3 R3)

The language defaults to your Windows language and can be changed from the menu. The setup windows use it too.

### Artwork and bezels
Put images in the `artwork` folder and choose one in the menu. The folder is read again every time the menu opens.
* An **opaque image** (for example a 16:9 picture) is drawn on both sides of the game.
* A **PNG with transparency** (a bezel with a transparent "screen") is drawn **over** the game. If the hole is smaller than the screen, lower *Game size* until it fits. 16:9 bezels made for MAME or RetroArch with a 4:3 screen work.

Two original examples are included: `example_cabinet.png` and `example_panels.png`, made for the move list panels (its two frames are exactly where the panels go; colours inspired by the game's artwork, no image from it). No third-party artwork is shipped or downloaded.

**Move list panels.** When there is room at the sides (a 16:9 screen with the game in 4:3), the loader draws two panels for the character of player 1 (or player 2, set in *F1 → Artwork*): tips on the left, Super Combo and special moves on the right. They follow the cursor on the player select screen and stay during the fight, over the artwork too. The text always stays inside its panel (the font gets smaller if needed) on a dark background, so it reads over any bezel. Directions are shown for a player facing right; `[←]` means hold about 2 seconds (charge). They need Direct3D (not the GDI fallback).

## Command line

| Option | Effect |
|---|---|
| `--setup [image or folder]` | run the setup again, optionally without the dialogs |
| `NOSOUND`, `NOSFX`, `NOLEVELSFX` | passed to the game (`NOSOUND` also disables the CD music; `NOLEVELSFX` needs the 1.5 or 1.6 patch) |

---

## Building

You need a 32-bit (i686) MinGW-w64 GCC. The game is a 32-bit program loaded into the loader's own process, so the loader must be 32-bit too. It runs fine on 64-bit Windows.

```sh
# Linux (Debian/Ubuntu)
sudo apt install gcc-mingw-w64-i686 make
make            # -> ssf2t.exe
make dist       # -> dist/ssf2t.zip

# Windows: MSYS2, "MINGW32" shell
pacman -S mingw-w64-i686-gcc make
make CC=gcc
```

GitHub Actions builds every push and attaches `ssf2t.zip` and `SSF2T-x86_64.AppImage` to each release (`.github/workflows/build.yml`).

**Native Linux build**: `make linux` or `make appimage` (needs `gcc-multilib`, `cmake` and the SDL3 build headers; the list is in [docs/LINUX.md](docs/LINUX.md)).

The only dependencies are Windows system DLLs. Direct3D 11 and the XInput DLL are loaded at run time. Without them the loader falls back to GDI or runs without a gamepad.

## How it works

`ssf2t.exe` does not emulate a PC. It loads the game's original 32-bit executable (`SF2TURBO.EXE`, a Borland DPMI32 program) into a normal Windows process and replaces the DOS hardware the game expects:

| The game expects… | The loader provides… |
|---|---|
| VGA mode 13h, palette ports | Direct3D 11 renderer (GDI fallback) with filters |
| PIT timer, keyboard IRQs | timer and keyboard interrupts delivered to the game's own handlers |
| HMI sound drivers (Sound Blaster, GUS…) | a 16-voice mixer playing the game's own samples |
| MSCDEX + the CD's Red Book audio tracks | a virtual CD drive fed by your disc image |
| DOS keyboard controls | XInput gamepads with remappable buttons |

On Linux the same code runs in a 32-bit game process next to a 64-bit SDL3/OpenGL window process: see **[docs/LINUX.md](docs/LINUX.md)**.

See **[docs/TECHNICAL.md](docs/TECHNICAL.md)** for the PE loading, interrupt and port emulation, the hooked game functions, the CD archive format (PKWARE DCL streams indexed by `IMAGE.DAT`) and the virtual CD.

## Troubleshooting

* **"Unknown version of SF2TURBO.EXE"**: the executable isn't one of the two supported builds. Check the size and CRC shown against the table above.
* **No music**: the image had no audio tracks (plain ISO or BIN without a cue). Run `ssf2t.exe --setup` with a full image.
* **The game says the CD is missing**: the `cd` folder is missing or empty. Run the setup again.
* Anything else: look at `ssf2t.log`, and attach it if you open an issue.

## Stay updated

New versions are published on the [Releases](../../releases) page. To get notified automatically, add this project to **[KZ Release Tracker](https://github.com/kingpinzero/kz-release-tracker)**: a small portable Windows app, from the same author, that follows the latest release of the projects you care about (GitHub, GitLab, Codeberg, Gitea/Forgejo) and tells you when a new one comes out. No account, no token.

## More projects by the same author

* **[KZ Release Tracker](https://github.com/kingpinzero/kz-release-tracker)**: one place to follow the releases of all your ports, recompilations, emulators and tools.
* **[TOTO: Prism Arts Rally Collection](https://github.com/kingpinzero/TOTO)**: static recompilation of *Rally de Africa* and *Rally de Europe* (PlayStation) for Windows, with native widescreen, PGXP precision and extended draw distance.

## Legal

This project contains **no part of the game** and does not help you obtain it. It is an independent compatibility layer for people who own the original disc. *Super Street Fighter II Turbo* is © Capcom. The PC version was developed by Eurocom and published by GameTek. All trademarks belong to their owners. This project is not affiliated with or endorsed by any of them.

Licence: MIT (see [LICENSE](LICENSE)). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
