# Training Lab native engine

This tree contains the adapted Melee simulation, its desktop port and the Training Lab input, checkpoint, frame-stepping and rendering code. The trainer opens the engine with `melee.exe --no-card "path\to\game.iso"` and provides its local training session through `MELEE_LAB_DIR`.

Supply a retail **Super Smash Bros. Melee, USA, revision 2 (NTSC-U 1.02)** GameCube ISO. The engine verifies the decoded disc size (1,459,978,240 bytes) and SHA-1 (`d4e70c064cc714ba8400a849cf299dbd1aa326fc`) and reads the game’s files and fonts directly from it. The build requires no disc image. Generated Stage Builder catalog exports, artwork geometry, launcher images, game fonts, gameplay screenshots, shaders captured from games and sample replays are outside this tree.

## Windows build

Use 64-bit Windows, MSYS2 UCRT64 GCC/G++, Ninja, CMake 3.25 or newer, libusb, Git and Python 3.13. From the MSYS2 UCRT64 shell, install build tools with:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-libusb git
```

From PowerShell in this directory, run:

```powershell
.\build-windows.ps1
```

The build downloads the dependencies declared in CMake. With an existing CMake FetchContent source cache, pass `-DependencyCache path\to\_deps`. Set `-ToolchainBin` for a non-default MSYS2 location or `-Python` for a specific Python executable. The build writes `build\melee.exe` and associated runtime libraries. The desktop release adds its remaining DLL dependencies and the notices from `licenses`.

## Build on macOS

On an Apple Silicon Mac, install the Xcode Command Line Tools and Homebrew’s `gcc`, `cmake`, `ninja`, `pkg-config` and `libusb` packages. Run `./build-macos.sh` from this directory. The executable is `build/macos/melee`. The desktop trainer launches it with the user's verified ISO and displays its Metal output in the app.

## Source

The native port originates from [999sian/melee-pc at 0fb0af3](https://github.com/999sian/melee-pc/tree/0fb0af3304d3469308b5574369a6ec86f145632f). It incorporates the existing Stage Builder native adaptation and the Training Lab simulation hooks. This training build mounts a retail disc directly, uses the desktop app’s menus, and uses the original stage configuration for retail play. The upstream decompilation and Aurora revisions are in `src/UPSTREAM_COMMIT` and `extern/aurora/UPSTREAM_COMMIT`. Upstream distinguishes the decompiled game from the port code in its [licensing notice](licenses/LICENSE.md).
