"""Build the Finder application from the retail engine and the Tk trainer."""
import argparse
import hashlib
import json
import re
from importlib import metadata
from pathlib import Path
import subprocess
import sys
import sysconfig

from PyInstaller.config import CONF

root = Path(SPECPATH).parent
sys.path.insert(0, str(root))
from app_version import VERSION
sys.path.insert(0, str(root / "release"))
from package_windows import APP, CONTROLLER_ART, DISC_SHA256

parser = argparse.ArgumentParser()
parser.add_argument("--engine", type=Path, default=root / "engine-src/build/macos/melee")
parser.add_argument("--identity", help="Optional Developer ID Application signing identity")
parser.add_argument("--keychain", type=Path, help="Keychain containing the signing identity")
options = parser.parse_args()
if options.keychain and not options.identity:
    parser.error("--keychain requires a signing identity.")
engine = options.engine.resolve(strict=True)
if engine.name != "melee":
    parser.error("Pass the native macOS melee executable from the trainer build.")

staging = Path(CONF["workpath"]) / "trainer-resources"
staging.mkdir(parents=True, exist_ok=True)
# PyInstaller may relink and sign the nested executable. Record its final
# digest after assembling the bundle.
(staging / "training-build.json").write_text("{}\n", encoding="ascii")
(staging / "retail-runtime.json").write_text('{"disc":"GALE01-2"}\n', encoding="ascii")
datas = [(str(staging / f), "runtime") for f in ("retail-runtime.json", "training-build.json")]
datas += [(str(root / "engine-src/resources/gamecontrollerdb.txt"), "runtime/resources")]
datas += [(str(root / f), ".") for f in ("README.md", "PRACTICE.md", "replay_store.py", "engine_session.py")]
datas += [(str(root / "assets/gamecube" / f), "assets/gamecube") for f in CONTROLLER_ART]
for path in (root / "engine-src/licenses").rglob("*"):
    if path.is_file():
        path.read_text(encoding="utf-8-sig")
        datas.append((str(path), str(Path("licenses/native") / path.parent.relative_to(root / "engine-src/licenses"))))
datas.append((str(root / "release/python-runtime-notices.txt"), "licenses"))
datas.append((str(Path(sysconfig.get_path("stdlib")) / "LICENSE.txt"), "licenses/python"))
for package, license_name in (("PyInstaller", "COPYING.txt"), ("Pillow", "LICENSE")):
    dist = metadata.distribution(package)
    license_file = next(f for f in dist.files if f.name == license_name)
    datas.append((str(dist.locate_file(license_file)), "licenses/" + package))

analysis = Analysis(
    [str(root / "trainer_ui.py")], pathex=[str(root)],
    binaries=[(str(engine), "runtime")], datas=datas,
    hiddenimports=["PIL.ImageTk"], excludes=["pytest"],
)
exe = EXE(PYZ(analysis.pure), analysis.scripts, [], exclude_binaries=True,
          name=APP, console=False, upx=False)
bundle = COLLECT(exe, analysis.binaries, analysis.datas, name=APP, upx=False)
# The build machine may link a Homebrew dependency with a newer deployment
# target than the Python bootloader. Advertise the actual bundle requirement.
mach_paths = {src for _, src, kind in analysis.binaries if kind in {"BINARY", "EXTENSION"}}
load_commands = subprocess.check_output(["otool", "-l", *sorted(mach_paths)], text=True)
minimum_versions = re.findall(r"^\s*minos (\d+(?:\.\d+)*)\s*$", load_commands, re.MULTILINE)
minimum_macos = max(minimum_versions, key=lambda v: tuple(map(int, v.split("."))))
document_type = "io.github.project-slippi.replay"
situation_type = "io.github.sam-sharps.melee-training-lab.situation"
app = BUNDLE(
    bundle, name=APP + ".app", icon=str(root / "assets/gamecube/controller.png"),
    bundle_identifier="io.github.sam-sharps.melee-training-lab", version=VERSION,
    info_plist={
        "CFBundleDisplayName": APP,
        "CFBundleVersion": VERSION,
        "LSMinimumSystemVersion": minimum_macos,
        "NSHighResolutionCapable": True,
        "CFBundleDocumentTypes": [{
            "CFBundleTypeName": "Slippi Replay", "CFBundleTypeRole": "Viewer",
            "LSHandlerRank": "Alternate", "LSItemContentTypes": [document_type],
            "CFBundleTypeExtensions": ["slp"],
        }, {
            "CFBundleTypeName": "Training Lab situation", "CFBundleTypeRole": "Editor",
            "LSHandlerRank": "Owner", "LSItemContentTypes": [situation_type],
            "CFBundleTypeExtensions": ["mtlab"],
        }],
        "UTExportedTypeDeclarations": [{
            "UTTypeIdentifier": situation_type, "UTTypeDescription": "Training Lab situation",
            "UTTypeConformsTo": ["public.data"],
            "UTTypeTagSpecification": {"public.filename-extension": ["mtlab"]},
        }],
        "UTImportedTypeDeclarations": [{
            "UTTypeIdentifier": document_type, "UTTypeDescription": "Slippi Replay",
            "UTTypeConformsTo": ["public.data"],
            "UTTypeTagSpecification": {"public.filename-extension": ["slp"]},
        }],
    },
)
app_path = Path(app.name)
sign = ["codesign", "--force", "--sign", options.identity or "-"]
if options.identity:
    sign += ["--options", "runtime", "--timestamp"]
    if options.keychain:
        sign += ["--keychain", str(options.keychain.resolve(strict=True))]
    # Sign the finished, relocated binaries inside out, including Python's
    # extensions, before hashing the engine and sealing the outer bundle.
    frameworks = app_path / "Contents/Frameworks"
    nested = {(frameworks / dest).resolve(strict=True) for dest, _, kind in bundle.toc
              if kind in {"BINARY", "EXTENSION"}}
    for binary in sorted(nested):
        subprocess.run([*sign, str(binary)], check=True)
    for framework in sorted(frameworks.rglob("*.framework"), key=lambda p: -len(p.parts)):
        subprocess.run([*sign, str(framework)], check=True)

runtime = app_path / "Contents/Resources/runtime"
with (runtime / "melee").open("rb") as executable:
    engine_digest = hashlib.file_digest(executable, "sha256").hexdigest()
(runtime / "training-build.json").write_text(json.dumps({
    "engine_sha256": engine_digest, "disc_sha256": DISC_SHA256,
}) + "\n", encoding="ascii")
subprocess.run([*sign, str(app_path)], check=True)
subprocess.run(["codesign", "--verify", "--deep", "--strict", str(app_path)], check=True)
