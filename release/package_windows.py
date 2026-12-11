"""Freeze the Windows desktop app and assemble its retail-only installer."""

import argparse
import hashlib
from importlib import metadata
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from app_version import VERSION

APP = "Melee Training Lab"
CONTROLLER_ART = (
    "ATTRIBUTION.txt", "controller.svg", "controller.png", "controller-legacy.gif", "shortcuts.svg",
    "shortcut-down.gif", "shortcut-left.gif", "shortcut-right.gif", "shortcut-start.gif", "shortcut-up.gif",
)
NATIVE_DLLS = (
    "dxcompiler.dll", "dxil.dll", "libbz2-1.dll", "libpng16.dll",
    "libwinpthread-1.dll", "libzstd.dll", "msvcp140.dll", "msvcp140_atomic_wait.dll",
    "nod.dll", "sdl3.dll", "vcruntime140.dll", "vcruntime140_1.dll", "webgpu_dawn.dll", "zlib1.dll",
)
DISC_SHA256 = "0de05981a34156b9cedcef73c73d4244ac05cf6149ab3c9cfed917698819e464"


def resolve_runtime_dlls(engine, extra_dirs, ucrt, vc_redist):
    build = engine.parent
    locations = [build, *extra_dirs, ucrt, *sorted((build / "_deps").glob("*nod*/bin"))]
    vc_names = {"msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll"}
    result = {}
    for name in NATIVE_DLLS:
        folders = [*locations, vc_redist] if name in vc_names else locations
        candidates = (name, "libnod.dll") if name == "nod.dll" else (name,)
        path = next((folder / filename for folder in folders for filename in candidates
                     if (folder / filename).is_file()), None)
        if path is None:
            raise FileNotFoundError(f"Missing {name}. Supply its build or redistributable directory with --dll-dir.")
        result[name] = path
    return result


def write_installer_checksum(installer):
    with installer.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    checksum = installer.with_suffix(".exe.sha256")
    checksum.write_text(f"{digest}  {installer.name}\n", encoding="ascii", newline="\n")
    return checksum


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True, help="Compiled retail Training Lab melee.exe")
    parser.add_argument("--dll-dir", type=Path, action="append", default=[], help="Additional runtime DLL directory")
    parser.add_argument("--toolchain-bin", type=Path, default=Path("C:/msys64/ucrt64/bin"))
    parser.add_argument("--vc-redist", type=Path, default=Path(os.environ.get("SystemRoot", "C:/Windows")) / "System32")
    parser.add_argument("--licenses", type=Path, required=True, help="Engine's collected third-party notices")
    parser.add_argument("--iscc", type=Path, default="ISCC.exe", help="Inno Setup compiler")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("Build the Windows installer on Windows.")
    if not args.engine.is_file() or not args.licenses.is_dir():
        parser.error("Provide a built retail engine and its notices.")
    dlls = resolve_runtime_dlls(args.engine, args.dll_dir, args.toolchain_bin, args.vc_redist)
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="training-lab-") as temp:
        work = Path(temp)
        subprocess.run([
            sys.executable, "-m", "PyInstaller", "--noconfirm", "--windowed", "--noupx", "--onedir",
            "--icon", str(ROOT / "assets" / "app-icon.ico"),
            "--contents-directory", ".", "--name", APP, "--distpath", str(work / "dist"),
            "--workpath", str(work / "build"), "--specpath", str(work),
            *(arg for name in CONTROLLER_ART
              for arg in ("--add-data", f"{ROOT / 'assets' / 'gamecube' / name};assets/gamecube")),
            # The fidelity report identifies the exact importer and launcher source bytes.
            "--add-data", f"{ROOT / 'replay_store.py'};.", "--add-data", f"{ROOT / 'engine_session.py'};.",
            str(ROOT / "trainer_ui.py"),
        ], check=True)
        app = work / "dist" / APP
        runtime = app / "runtime"
        runtime.mkdir()
        shutil.copyfile(args.engine, runtime / "melee.exe")
        controller_db = Path("resources/gamecontrollerdb.txt")
        mappings = next((root / controller_db for root in (args.engine.parent, ROOT / "engine-src")
                         if (root / controller_db).is_file()), None)
        if mappings is None:
            raise FileNotFoundError("The SDL gamepad mappings are missing from the engine source.")
        (runtime / "resources").mkdir()
        shutil.copyfile(mappings, runtime / controller_db)
        for name, path in dlls.items():
            shutil.copyfile(path, runtime / name)
        notices = app / "licenses"
        notices.mkdir()
        if not any(args.licenses.iterdir()):
            raise ValueError("No engine notices found")
        for file in args.licenses.rglob("*"):
            if file.is_file():
                if file.suffix.lower() not in {".md", ".txt", "", ".rst", ".html"}:
                    raise ValueError(f"Unexpected file in notices: {file.name}")
                file.read_text(encoding="utf-8-sig")
                dest = notices / "native" / file.relative_to(args.licenses)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(file, dest)
        base = Path(sys.base_prefix)
        shutil.copyfile(base / "LICENSE.txt", notices / "Python.txt")
        shutil.copyfile(ROOT / "release" / "python-runtime-notices.txt", notices / "Python-dependencies.txt")
        pyinstaller = metadata.distribution("PyInstaller")
        bootloader_notice = next(f for f in pyinstaller.files if f.name == "COPYING.txt")
        shutil.copyfile(pyinstaller.locate_file(bootloader_notice), notices / "PyInstaller.txt")
        with args.engine.open("rb") as stream:
            engine_digest = hashlib.file_digest(stream, "sha256").hexdigest()
        (runtime / "training-build.json").write_text(json.dumps({
            "engine_sha256": engine_digest, "disc_sha256": DISC_SHA256,
        }), encoding="utf-8")
        (runtime / "retail-runtime.json").write_text('{"disc":"GALE01-2"}\n', encoding="ascii")
        for name in ("README.md", "PRACTICE.md"):
            shutil.copyfile(ROOT / name, app / name)
        forbidden = {".iso", ".gcm", ".dol", ".slp", ".slpz", ".nmsb", ".rvz", ".gcs", ".sqlite3"}
        if any(p.suffix.lower() in forbidden for p in app.rglob("*")):
            raise ValueError("Unexpected game or user data in installer input")
        subprocess.run([str(args.iscc), "/Qp", f"/DAppVersion={VERSION}", f"/DPayload={app}", f"/DOutput={out}",
                        str(ROOT / "release" / "installer.iss")], check=True)
    installer = out / "MeleeTrainingLab-Setup.exe"
    checksum = write_installer_checksum(installer)
    print(installer)
    print(checksum)


if __name__ == "__main__":
    main()
