# Contributor guide

Keep the README short and written for players. Document controls in [the practice guide](PRACTICE.md). The desktop app and the adapted native game in `engine-src` are maintained together here.

## Find your way around

- `trainer_ui.py` is the app window. It owns the shared state, the menus and the event loop, and passes each snapshot to the parts below.
- `match_header.py`, `practice_pane.py`, `library_panel.py`, `details_editor.py` and `practice_tools.py` are the parts of that window. `dialogs.py` and `recording_picker.py` cover the game area while open. Shared styling lives in `ui_theme.py`.
- `practice_surface.py` hosts the running game. `pad_overlay.py` draws the controllers, frame badge and input editor.
- `session_worker.py` runs `LabSession` (`session.py`) on its own thread. Each action the interface can send is a `do_<action>` method in `session_commands.py`.
- `engine_session.py` starts the native game and exchanges commands and status with it. The game side is `engine-src/src/pc/training_lab.inc`. Rebuild the engine on both platforms after changing it.

Tests that need a window use the real app from `tests/desk.py` with its session calls mocked.

## Build the Windows player

Building and packaging the app requires no game disc. Playing a situation uses the player's unmodified US 1.02 disc.

1. On Windows x64, install MSYS2 with UCRT64 GCC, CMake, Ninja and libusb, Python 3.13 with Tk, and Inno Setup 6. The native build downloads its pinned dependencies on the first configure.
2. Run `.\engine-src\build-windows.ps1` from PowerShell. Its `-ToolchainBin` and `-Python` options select a nondefault toolchain or interpreter.
3. In a Python 3.13 virtual environment, run `python -m pip install PyInstaller==6.22.3`. Then run the packager with the compiled retail engine and its third-party notices. The packager finds DLLs in the build output and UCRT64 toolchain. Supply additional directories with `--dll-dir` if needed. The installer is written to `dist\MeleeTrainingLab-Setup.exe`.

```powershell
python release/package_windows.py --engine engine-src/build/melee.exe --licenses engine-src/licenses --iscc "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
```

Before staging a release, run `python release/check_source.py` to check tracked files for disc images, personal data, unexpected binaries and the retail artwork formerly stored in source arrays. Use `python -m unittest discover -s tests` for the replay and desktop tests. Run the installer on a fresh Windows system and select a matching user-supplied ISO to exercise the native game.

`app_version.py` supplies the version for the updater, the Windows installer and the Mac app. Tag the build commit `vX.Y.Z` to match `VERSION`. Upload `MeleeTrainingLab-Setup.exe` and `MeleeTrainingLab-macOS-arm64.zip` to the same draft GitHub release and include both SHA-256 checksums in its notes. Publish it as the latest stable release after both assets are ready. The app and the README use those exact asset names. Test each published download as an upgrade from an older updater-enabled build, including relaunch and access to the existing library.

## Build the macOS app

On Apple Silicon, install the Xcode Command Line Tools and the Homebrew packages `gcc`, `cmake`, `ninja`, `pkg-config` and `libusb`. Use a native arm64 Python 3.13 with Tk. Verify that `python3.13 -m tkinter` opens a window.

```sh
./engine-src/build-macos.sh
python3.13 -m venv .venv
.venv/bin/python -m pip install PyInstaller==6.22.3 Pillow==13.0.0
.venv/bin/python -m PyInstaller --noconfirm release/macos.spec
open "dist/Melee Training Lab.app"
```

The bundle includes the engine, Tk, Pillow and their runtime libraries. On first launch, choose a retail US 1.02 ISO. To sign with a Developer ID, append `-- --identity "Developer ID Application: …"` to the PyInstaller command. If that identity lives in a dedicated signing keychain, also pass `--keychain /path/to/keychain-db`. The packager signs the finished app and verifies its signature. The app declares the minimum macOS version required by its bundled binaries. To archive it, run `ditto -c -k --keepParent "dist/Melee Training Lab.app" dist/MeleeTrainingLab-macOS-arm64.zip`.

For a smoke test, open an unmarked singles replay from Finder or **Library → Open replay…**, seek well into the match, and take over a fighter. Then mark a second frame, reopen it from the library and confirm its retry point. Run the shared tests with `.venv/bin/python -m unittest discover -s tests`.

## Shared situation format

`.mtlab` v1 is a ZIP archive using stored or deflated entries. The reader and writer live in `situation_file.py`. Keep the format version independent of the app version and retain support for existing files when adding a new version.

- `manifest.json` is UTF-8 JSON with `format` equal to `melee-training-lab`, integer `version` 1, boolean `full_replay`, a nonempty `situations` array and the zero-based `selected` index. The first row is the original. Each variation’s `parent` indexes an earlier row. Further parentless rows are manual marks on a full replay. They reuse row zero’s setup and tape and can have their own recording slots and child variations.
- Rows carry `title`, `notes`, `date`, `port`, `marker`, inclusive `start` and `end`, portable practice `settings`, slot `weights` and `files`. Ports are zero-based. Frame numbers, including optional `fork_frame` and `recorded_end`, are signed source frames at 60 Hz. Each tape has a two-player `setup` with match rules and player identities. Variations own complete recordings so they can outlive their parents.
- Optional `settings.input_unlock` and `settings.force_at` use inclusive source frames. The first admits new controller presses, the second hands over even at neutral. Omit unset values on export. A saved variation plays its own inputs with both points initially disabled.
- Each `files` key is an allowed tape, reference or slot filename. Its value lists the lowercase SHA-256 digests of successive 64 KiB blocks, with a possibly shorter final block. Each distinct `blocks/<digest>` contains those uncompressed bytes after ZIP decoding. `timeline.bin` uses the little-endian `MLABPAD1` header and four 8-byte pad reports per frame. See `RecordingTape` in `fighter_recordings.py` for processed reports and per-fighter recording identity. Optional `original.slp` holds the unchanged match bytes.
- Import validates the archive in staging before writing the library. Use fresh local IDs, resolve only known file names and never trust sender paths. Limits are 256 rows, 4 MiB of manifest and 512 MiB of expanded data including repeated blocks. Local folder assignments, hidden flags, machine preferences, live edits and checkpoints stay out of the file.
