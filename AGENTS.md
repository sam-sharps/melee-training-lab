# Contributor guide

Keep the README short and written for players. Document controls in [the practice guide](PRACTICE.md). The desktop app and the adapted native game in `engine-src` are maintained together here.

## Build the Windows player

Building and packaging the app requires no game disc. Playing a situation uses the player's unmodified US 1.02 disc.

1. On Windows x64, install MSYS2 with UCRT64 GCC, CMake, Ninja and libusb, Python 3.13 with Tk, and Inno Setup 6. The native build downloads its pinned dependencies on the first configure.
2. Run `.\engine-src\build-windows.ps1` from PowerShell. Its `-ToolchainBin` and `-Python` options select a nondefault toolchain or interpreter.
3. In a Python 3.13 virtual environment, run `python -m pip install PyInstaller==6.22.3`. Then run the packager with the compiled retail engine and its third-party notices. The packager finds DLLs in the build output and UCRT64 toolchain. Supply additional directories with `--dll-dir` if needed. The installer is written to `dist\MeleeTrainingLab-Setup.exe`.

```powershell
python release/package_windows.py --engine engine-src/build/melee.exe --licenses engine-src/licenses --iscc "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

Before staging a release, run `python release/check_source.py` to check tracked files for disc images, personal data, unexpected binaries and the retail artwork formerly stored in source arrays. Use `python -m unittest discover -s tests` for the replay and desktop tests. Run the installer on a fresh Windows system and select a matching user-supplied ISO to exercise the native game.

Attach `MeleeTrainingLab-Setup.exe` to the GitHub release. Copy the SHA-256 line from `dist/MeleeTrainingLab-Setup.exe.sha256` into the release notes so players can verify their download.
