# How the loader works

This describes the Windows build. The Linux build runs the same game-side code (`src/core.h`) and differs only where noted in [LINUX.md](LINUX.md).

## The executable

`SF2TURBO.EXE` is a **PE32** file built with Borland C++ 4.x and run under the Borland **DPMI32** extender (`32RTM.EXE` + `DPMI32VM.OVL`). It imports a handful of `kernel32`/`user32` functions, which 32RTM emulates under DOS. Its only anti-Windows check is `GetProcAddress(GetModuleHandle("kernel32.dll"), "Borland32")`, which must return non-NULL.

So the loader:

1. maps the PE manually (`load_pe`). It applies the base relocations, because the preferred base `0x100000` is usually not available on Windows, and it resolves imports to the real Win32 functions, through small wrappers where DOS behaviour differs (file names, `GetCommandLine`, `VirtualAlloc` with slack for the game's sprite overruns, the fake `Borland32` export).
2. identifies the build (size + CRC32, `src/versions.h`) and takes all game addresses from that table.
3. jumps to the entry point in the same process.

## Privileged instructions

The game still talks to hardware with `in`/`out`/`ins`/`outs`, `cli`/`sti`, `hlt` and `int`. Under Windows these raise exceptions. A **vectored exception handler** decodes and emulates them:

* **ports**: VGA palette (3C7h–3C9h), input status (3DAh, retrace), PIT (40h–43h), PIC, keyboard controller (60h/64h), game port (201h, "no joystick")
* **int 31h** (DPMI): 0000/0001/0002/0006, 0204/0205 (interrupt vectors), 0300 (real-mode int), 0400, 06xx, 090x (virtual interrupt flag)
* **int 10h**, **int 21h** AH=62h, **int 2Fh**

## Interrupts

The game installs its own IRQ0 (timer, programmed to **75 Hz**) and IRQ1 (keyboard) handlers through DPMI. A timer thread counts PIT ticks and 70 Hz vertical retraces, but the handlers always run **in the game thread, synchronously**. The loader never suspends the thread to inject them, since that caused random crashes. An IRQ is delivered at one of three points:

* right after an emulated instruction,
* on entry to a hooked game function,
* through a `PAGE_GUARD` armed on the page that holds the game's tick counter, so a game busy-waiting on the counter gets its interrupt.

Each delivery goes through a trampoline (`pushad; pushfd; push cs; call [vector]; popad; iretd`), because the game's IRQ0 handler only preserves EAX and DS. A virtual IF flag (`cli`/`sti`) is respected.

## Hooked game functions

A `jmp` at the start of each function leads to a thunk (`pushad; pushfd; push esp; call C; popfd; popad; ret`) that calls C code with the register block.

| Group | Functions | Replaced by |
|---|---|---|
| video | clear screen, scrolling blit, full-screen blit, rectangle blit, wait for retrace | copies into a 320×200 frame buffer, shown by the D3D11 (or GDI) presenter at 70 Hz |
| sound | driver init/shutdown, play sample, is playing, stop all | 16-voice mixer; samples are 8-bit unsigned mono, 8–16 kHz |
| CD | init, lock/unlock, status, TOC, play (MSF range), stop/pause, resume, volume | virtual CD backed by `audio\disc.txt` + WAV files; first STOP = pause, as on a real drive |
| menus | "read menu key" | the game's menus only react when exactly one key is down; the hook hides the gamepad's shadow keys |

The frame limiter also fixes a 1995 bug: some loops (the OPTIONS screen background) never wait for the retrace and run at CPU speed.

## The CD

The data track (ISO 9660, label `SF2`, 5559 sectors) holds:

```
BLD_INFO.CFG DEFAULT.CFG EUROLOGO.PCX GAMETEK.PCX IMAGE.DAT INSTALL.EXE LANGRC.RES README.TXT SF2TURBO.1 SOUNDCRD.PCX
```

followed by **44 Red Book audio tracks** (tracks 2–45).

`SF2TURBO.1` is a concatenation of **PKWARE DCL "implode"** streams, one per file. `IMAGE.DAT` is its CRLF text index: the file count, then 4 lines per file (name with backslashes, first byte, last byte, unpacked size). One quirk: apart from the first entry, a stream actually starts **one byte before** the listed offset, and the last one ends one byte past the archive. The setup unpacks the 1257 files with Mark Adler's `blast`, and the result matches the original DOS installer byte for byte.

The game checks for its CD with `FindFirstFile("Q:\sf2turbo.1")`. It also requires `fopen("Q:\sf2test.tst", "wb")` to **fail**, since the disc must be read-only. The loader maps drive Q: to the `cd` folder and denies writes to it.

## Configuration

`RESOURCE.CFG` is written by the game's DOS setup. Bytes 1–10 describe the digital and music devices; if they are zero ("no sound card"), the game turns off both the effects and the CD music. The loader always provides a sound card, so it fills in the values the DOS setup writes for a Sound Blaster when they are missing.

## Disc image readers (`src/discimage.h`)

All formats become the same track list (data track read as 2048-byte user data, audio tracks as 16-bit stereo PCM):

* **CUE**: multiple `FILE`s; `BINARY`/`MOTOROLA`/`WAVE`/`MP3`/`OGG`/`FLAC`; `MODE1/2048`, `MODE1/2352`, `MODE2/2336`, `MODE2/2352`, `AUDIO`; `INDEX 01`
* **MDS** (Alcohol): session block at 0x50, 80-byte track blocks (mode, point, sector size, start sector, file offset, footer with file name; `*.mdf` = same base name)
* **CCD** (CloneCD): `[TRACK n] MODE / INDEX 1`, data in the `.img`, 2352-byte sectors
* **NRG** (Nero): `NER5`/`NERO` footer; `DAOX`/`DAOI` and `ETN2`/`ETNF` chunks
* **ISO**: cooked (2048) or raw (2352, detected by the sync pattern), with loose audio files matched by the track number in their names

Audio is decoded with dr_wav / dr_mp3 / dr_flac / stb_vorbis, resampled to 44.1 kHz stereo if needed, and stored as `audio\trackNN.wav`.
