# Native Linux version

The Linux version is the same loader as the Windows one, rebuilt natively: no Wine, no Proton, no DOSBox. It
offers the same features: setup from the disc image, official patches, CD music, filters, artwork, the F1 menu,
gamepads, the Akuma and Super shortcuts, the move list panels, saving when the window is closed. It ships as a single AppImage.

## Running it

```sh
chmod +x SSF2T-x86_64.AppImage
./SSF2T-x86_64.AppImage                       # first run: the setup asks for your disc image
./SSF2T-x86_64.AppImage --setup ~/SF2.cue     # setup without dialogs
```

Requirements: x86-64 Linux with 32-bit program support in the kernel (`IA32_EMULATION`, on in every mainstream
distribution: Steam needs it too), OpenGL 3.3 (any driver from the last ten years, including Mesa's software
renderer), X11 or Wayland. Sound goes through PipeWire, PulseAudio or ALSA, whichever is there. No 32-bit libraries
are needed. If FUSE is missing, run it with `--appimage-extract-and-run`.

**Data folder.** The AppImage itself is read-only, so the files the setup creates (`game`, `cd`, `audio`),
`ssf2t.ini`, `ssf2t.log`, `artwork`, `patches` and `screenshots` go into a folder called **`ssf2t-data` next to the
AppImage**. Move the two together and everything keeps working. Put the official patches in `ssf2t-data/patches`.
If that folder cannot be written, `~/.local/share/ssf2t` is used. `SSF2T_HOME=/some/folder` chooses another one.

**Gamepads.** Any controller SDL knows (Xbox, PlayStation, Switch Pro, 8BitDo and most others), with the Xbox
button names in the F1 menu: A = bottom, B = right, X = left, Y = top.

**Move list panels** are drawn with DejaVu Sans, which comes with the AppImage (if you build it yourself, it is
taken from the system: `fonts-dejavu-core` on Debian / Ubuntu).

**File dialogs** (setup) use the desktop's file chooser through xdg-desktop-portal, or zenity. Without either one,
run the setup with `--setup <image>`.

## How it works

The game's code is the original 32-bit x86 code, run natively, so it needs a 32-bit process. Graphics drivers for
32-bit processes are often not installed any more, so the work is split between two programs inside the AppImage:

| Program | | Does |
|---|---|---|
| `ssf2t-core` | 32-bit, static (no library from the system) | loads `SF2TURBO.EXE`, runs it, emulates its hardware: the same `core.h` as Windows |
| `ssf2t` | 64-bit, SDL3 + OpenGL | window, filters, artwork, move list panels, F1 menu, keyboard, gamepads, sound output, setup, patches |

They share one memory block (`memfd`): frame buffer, palette, frame counter, keyboard queue, settings, the sound
ring, and the **game image itself**, so the gamepad and menu code read the game's key tables exactly as the
Windows UI thread does.

What changes in `ssf2t-core` compared with Windows (`src/compat_posix.h`, `src/core_linux.c`):

* **Imports.** The game's 48 kernel32/user32 imports are small POSIX implementations (stdcall). Files: DOS paths,
  `\` separators and any letter case are resolved against the Linux file system; drive `Q:` is still the `cd`
  folder.
* **Privileged instructions.** `in`/`out`/`cli`/`sti`/`hlt`/`int nn` raise `SIGSEGV` on Linux too. The signal
  handler turns the `ucontext` into a Win32 `CONTEXT` and calls the same vectored handler as Windows, on its own
  signal stack (the handler builds IRQ frames just below the game's `ESP`).
* **`PAGE_GUARD`** (IRQ delivery to a game busy-waiting on its tick counter) becomes `mprotect(PROT_NONE)` with a
  one-shot restore in the handler.
* **Thread block at `FS:`.** Borland's runtime keeps its exception chain at `fs:[0]` and reads the stack base at
  `fs:[4]`. The game thread gets a fake Win32 TIB through a GDT TLS slot (`set_thread_area`). `RaiseException` and
  `RtlUnwind` walk that chain.
* **Memory** for the game is mapped below 2 GB, as Windows does for 32-bit programs.
* **`int 80h`**, which is a system call on Linux, appears in the game's table of `int nn; ret` stubs. That stub is
  patched to `ud2` and handled like any other unsupported software interrupt.

## Building

```sh
sudo apt install gcc-multilib cmake pkg-config \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev fonts-dejavu-core
make linux       # build/ssf2t + build/ssf2t-core (SDL3 is downloaded, checked and built static the first time)
make appimage    # build/SSF2T-x86_64.AppImage
```

`build/ssf2t` can be run directly from `build/`; then the data folder is `build/` itself (or `SSF2T_HOME`).
The SDL3 development headers above are only needed to build: the program loads X11, Wayland, OpenGL and the sound
libraries at run time, and only needs `libc` and `libm` to start.

## Testing without a screen

The test variables of the Windows version work (`SF2T_SHOT`, `SF2T_SHOTFINAL`, `SF2T_EXIT`, `SF2T_AUTOKEY`,
`SF2T_RAWSC`, `SF2T_AUTOVK`, `SF2T_FAKEPAD`, `SF2T_CLOSEAT`, `SF2T_WATCH`, `SF2T_POKE`, `SF2T_MEMDUMP`), plus `SF2T_WINSIZE=WxH` for the starting window size. With SDL's offscreen
driver the whole program runs headless, OpenGL included:

```sh
SSF2T_HOME=/tmp/ssf2t SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy SF2T_SHOT=140 SF2T_SHOTFINAL=1 SF2T_EXIT=20 build/ssf2t
```

`ssf2t-core --base <data folder>` alone also runs the game headless (`SF2T_EXIT`, `SF2T_SHOT`, `SF2T_AUTOKEY`).
