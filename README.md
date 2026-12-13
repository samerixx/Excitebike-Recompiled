# Excitebike Recompiled

A Windows build of Excitebike that keeps the original game and menus, with a
native C++ recompilation of the game's 6502 CPU code. The PPU and APU still use
the included NES hardware core, so this is a hybrid static recompilation—not a
complete rewrite of every NES component.

> **You need your own Excitebike ROM.** This project does not include, download,
> or distribute a `.nes` game ROM. Use a copy you are legally entitled to use.

## Try it on Windows

The easiest route is the Windows launcher. It asks you to choose your ROM,
builds the game, and opens the output folder.

1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** terminal.
2. Install the build tools:

   ```sh
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2
   ```

3. From the project folder, run `packaging\windows\Build-Recompiled-Excitebike.bat`.
4. Choose your `.nes` file in the file picker and wait for the build to finish.
5. Start `build-recompiled\excitebike_pc.exe`.

The launcher expects MSYS2 under `%LOCALAPPDATA%\MSYS2`. If yours is elsewhere,
set `MSYS2_ROOT` to its installation folder before starting the launcher. More
details are in [`packaging/windows/README.md`](packaging/windows/README.md).

The tested game image uses mapper 0 with the standard 16 KB PRG and 8 KB CHR
layout. NES 2.0 headers are supported for these standard sizes; extended ROM
sizes are not supported. The selected ROM is copied beside the built
executable so the game can start without the original file picker path.

## Build from the command line

With MSYS2 UCRT64 tools available on `PATH`, provide the path to your ROM:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DEXCITEBIKE_ROM="C:/path/to/Excitebike.nes"
cmake --build build
ctest --test-dir build --output-on-failure
```

The existing disassembly-based assembly path remains the default when
`EXCITEBIKE_ROM` is omitted. See `CMakeLists.txt` for the supported build
options.

## Controls

| Action | Keyboard |
|---|---|
| Directions | Arrow keys or WASD |
| A / B | Z / X |
| Start / Select | Enter / Right Shift |
| Pause menu | Up/Down, then Enter or Z |
| Open settings | F1 |
| Fullscreen | F11 |
| Return to title | Backspace |
| Quit | Esc |

Standard SDL game controllers are supported. The in-game **Design** menu keeps
its original layout: **Save** and **Load** open Windows file dialogs and use
shareable `.ebtrack` files. Files stay on your computer; the game does not
upload them anywhere.

F1 settings include display mode and master, music, and effects volume. The
widescreen mode expands the game view rather than stretching the 4:3 image.
Settings are saved in your Windows application-data folder.

## Modifications & Improvements

* **Widescreen Support:** Added support for widescreen aspect ratios.
* **Track Builder Fixes:** Fixed saving and loading custom tracks in Design mode. Tracks are now properly saved in the `.ebtrack` format inside `%AppData%\Roaming` (e.g., `C:\Users\user\AppData\Roaming\Excitebike\ExcitebikePC\tracks`).

## About & Development Status

* **AI-Assisted Project:** Parts of this project, including the fixes and modifications, were developed with AI assistance. I am currently a cs student just starting out with static/dynamic recompilation and learning the inner workings of the **MOS 6502** processor.
* **Work in Progress:** This repository is actively evolving—expect further updates, refinements, and bug fixes in the future as I continue learning!

## What is recompiled?

During the build, the recompiler translates the Excitebike PRG and the
disassembly seed in `bank_FF.asm` into C++ and links the generated code into
`excitebike_pc`. The generated CPU code retains instruction-level game flow;
the NES core continues to provide memory, PPU, APU, interrupts, and DMA. The
included CTest suite checks game startup, track-file handling, audio mixing,
and generated CPU instructions.
