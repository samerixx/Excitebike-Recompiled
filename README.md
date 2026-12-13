# Excitebike PC

This Windows app runs the supplied, rebuilt Excitebike NES ROM in a bundled NES emulator, preserving the original game's graphics, sound, and gameplay. The ROM is assembled from the disassembly during the CMake build and copied beside the executable. The emulator core is vendored under `third_party/mit-nes-core` and retains its MIT license.

## Build

Requirements: Visual Studio with the C++ desktop workload, CMake 3.24+, and vcpkg; or MSYS2 UCRT64 with GCC, CMake, Ninja, and SDL2.

From a Visual Studio Developer PowerShell, with `VCPKG_ROOT` set to the vcpkg installation:

```powershell
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

For MSYS2, open the UCRT64 shell and install `mingw-w64-ucrt-x86_64-gcc`, `mingw-w64-ucrt-x86_64-cmake`, `mingw-w64-ucrt-x86_64-ninja`, and `mingw-w64-ucrt-x86_64-SDL2`, then run:

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Launch `build\Release\excitebike_pc.exe` (Visual Studio) or `build\excitebike_pc.exe` (MSYS2). Keep `_excitebike.nes` and the staged runtime DLLs beside the executable when distributing the build. To assemble the ROM separately, run `assemble.bat` from the repository root.

## Controls

In the original game, use **arrows/WASD** for directions, **Z** for NES A, **X** for NES B, **Enter** for Start, and **Right Shift** for Select. Standard SDL game controllers are supported. **F2** opens the PC track editor, **F1** returns to the game, **F11** toggles fullscreen, and **Esc** exits the editor or closes the app.

In the PC track editor, **Left/Right** selects a section, **Up/Down** changes elevation, **Space** cycles its obstacle, **[ / ]** removes or adds a section, and **N** renames the track. Left-click selects a section, right-click cycles its obstacle, and the mouse wheel changes elevation.

**Ctrl+S** saves a versioned `.ebtrack` file in the user's application-data `tracks` folder; **F3** opens that folder. **Ctrl+O** loads the same-named saved track, and dropping any `.ebtrack` file onto the app loads it. **Ctrl+C** copies an `EB1:` share code; paste it into a chat, forum, or other online service, then use **Ctrl+V** in the editor to import it. Sharing is user-initiated; the app does not upload tracks to a server.

The PC editor's `.ebtrack` files are currently independent of the NES ROM's built-in Design mode. The game itself remains the original ROM, but PC-edited tracks are not yet injected into that ROM; the original editor's track-memory layout still needs to be mapped and verified.

## Static translator prototype

`nes_recompiler` consumes whitespace-separated hexadecimal bytes and emits C++ for the supported 6502 instructions. Its current block decoder requires the block to end in `RTS` and all branch/jump targets to stay within that block. Unsupported instructions and external control-flow targets fail explicitly rather than producing partial native code. CTest compiles and executes generated fixtures for arithmetic/control flow and the real disassembly subroutine `sub_C32F` at `$C32F`.
