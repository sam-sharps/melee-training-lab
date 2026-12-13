"""Check the tracked source tree before preparing a release (no ISO required)."""

from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
# These symbols previously contained GX textures, debug geometry or font tables.
RETAIL_GRAPHICS = (
    "grPu_803E6E20", "lbl_80408630", "HSD_DebugLineGlyphs",
    "lbColl_SpherePositions", "lbColl_SphereNormals", "lbColl_SphereDisplayList",
    "lbColl_CylinderPositions", "lbColl_UnknownData", "lbColl_CylinderNormals",
    "lbColl_CylinderDisplayList", "HSD_SisLib_8040C680", "lbl_8040C8C0",
    "HSD_SisLib_8040CB00", "HSD_DebugFontAtlas", "HSD_SisLib_FontAtlas",
)
INITIALIZER = re.compile(
    rb"\b(?:" + b"|".join(n.encode() for n in RETAIL_GRAPHICS) +
    rb")\s*\[[^\]]*\]\s*(?:ATTRIBUTE_ALIGN\([^)]*\)\s*)?=\s*\{"
)
ART = {"controller.png", "controller-legacy.gif", *(
    f"shortcut-{direction}.gif" for direction in ("down", "left", "right", "start", "up")
)}
PRIVATE_EXTENSIONS = {".iso", ".gcm", ".rvz", ".dol", ".nmsb", ".dat", ".slp", ".slpz", ".mtlab", ".sqlite3"}


def main():
    tree = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT)
    files = [Path(p.decode()) for p in tree.split(b"\0") if p]
    if Path("engine-src/CMakeLists.txt") not in files:
        raise SystemExit("Run this check in the standalone repository with its engine source staged.")
    errors = []
    for rel in files:
        if rel.suffix.lower() in PRIVATE_EXTENSIONS or rel.parts[0] in {"evidence", ".runtime"}:
            errors.append(f"Game or personal data: {rel}")
            continue
        data = (ROOT / rel).read_bytes()
        artwork = rel == Path("assets/app-icon.ico") or (rel.parent == Path("assets/gamecube") and rel.name in ART)
        if b"\0" in data and not artwork:
            errors.append(f"Unexpected binary file: {rel}")
        if rel.parts[0] == "engine-src" and rel.suffix in {".h", ".c", ".cpp", ".inc"}:
            match = INITIALIZER.search(data)
            if match:
                errors.append(f"Game artwork initialized in source: {rel} ({match[0][:60]!r})")
    if errors:
        raise SystemExit("\n".join(errors))
    print(f"Checked {len(files)} source files.")


if __name__ == "__main__":
    main()
