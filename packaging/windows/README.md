# Windows recompilation builder

The launcher builds the Windows game from a ROM you select. The project and
its downloadable source do **not** contain or fetch a game ROM.

## Requirements

- Windows 10 or later
- MSYS2 installed with the UCRT64 environment
- GCC, CMake, Ninja, and SDL2 for UCRT64

In the MSYS2 UCRT64 terminal, install any missing build tools with:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2
```

By default, the launcher looks for MSYS2 in `%LOCALAPPDATA%\MSYS2`. If yours is
installed elsewhere, set `MSYS2_ROOT` to that folder before running it.

## Build

From the project folder, double-click
`packaging\windows\Build-Recompiled-Excitebike.bat`. Choose your Excitebike
`.nes` file when prompted. On success, the launcher opens `build-recompiled`;
start `excitebike_pc.exe` there.

The launcher checks the iNES file signature before building. It copies the
selected ROM into the build output so the executable can find it at startup;
your source ROM is left unchanged. If the build fails, keep the console open
and read the error printed above the prompt.
