# Changelog

## v1.3 (in progress)

* **Official patches applied automatically.** Put the 1.5 and 1.6 patches (free on PCGamingWiki) in a `patches` folder next to `ssf2t.exe`, as `.zip`, `.7z`, self-extracting `.exe` or `PATCH.RTP`. The setup, and every start, applies the ones that fit your files in chain: 1.0 → 1.5 → 1.6. New RTPatch 2.00 reader, byte-identical to the original DOS `PATCH.EXE`.
* **Version 1.5 (US patch) supported**, and the version previously listed as "1.5" is correctly named **1.6** (1.5 + the 1.6 patch).
* **Closing the window saves like "Exit to DOS"**: with the X or Alt+F4 the game's configuration (keys and options changed in its menus) and the high scores are saved.
* **Native Linux version** (`SSF2T-x86_64.AppImage`): same features as the Windows one, without Wine or Proton and without 32-bit libraries. The game runs in a small static 32-bit process next to a 64-bit SDL3/OpenGL window; any SDL-supported controller works. See [docs/LINUX.md](docs/LINUX.md).
* **No more Windows "ding"** with Alt + key combinations. Alt+F4 closes the game.
* **Super characters shortcut** (*F1 → Game → Super characters*): hold Start on the pad, or Backspace, while selecting, and you get the old "Super" (SSF2) version of that fighter. The loader types the game's own secret code, which otherwise has to be entered in about one second.
* **Move list panels** (*F1 → Artwork*): at the sides of the game, tips on the left and the Super Combo and special moves on the right, for the character of player 1 or 2, in the 4 languages. They follow the cursor on the select screen. The text always stays inside its panel. New example bezel `example_panels.png`, with two frames exactly where the panels go.
* **Fix for the 1995 music speed-up bug**: when a player gets close to KO the CD switches to the fast part of the stage music; the game never switched back, so the fast music went on into the next rounds. Now each new round starts with the normal music again.


## v1.2

* **Fix: punches and kicks not working** with game version 1.0 (the one the setup installs from the disc). The pause on Start added in v1.1 sent the game its pause code, and with version 1.0 that left the controls broken on many PCs. The pause on Start has been removed: Start works as Enter again, as in v1.0, and the Pause key is no longer passed to the game.
* Fights are always paced at 70 Hz, even with the F1 frame limiter off (version 1.0 has no other wait in its fight loop).
* The Akuma shortcut and the icon from v1.1 are unchanged.

## v1.1

* **Akuma shortcut.** New *F1 → Game → Akuma* option. With the cursor on Ryu, hold **Back** on the pad (or **Tab** on the keyboard) and press Jab to play as Akuma, without entering the secret code. The loader only completes the game's own code, so the result is identical to the original. The default is still the original code.
* ~~Pause on Start~~ (removed in v1.2: it broke the controls with game version 1.0).
* **Icon.** `ssf2t.exe` has its own icon (original artwork) and version information.
* README: a "Secrets of the PC version" section (Akuma, the "Super" characters, colours).
* CI: tagging a version (or publishing a release) builds `ssf2t.zip` and attaches it to the release.

## v1.0

* First public release: native Windows loader for the PC CD-ROM version (1.0 and 1.5), CD soundtrack, Direct3D 11 with CRT filters, artwork and bezels, XInput gamepads, F1 settings menu in four languages, setup from CUE/BIN, MDS/MDF, CCD/IMG, NRG and ISO + audio images, fully portable folder.
