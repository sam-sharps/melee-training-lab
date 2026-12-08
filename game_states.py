"""Bind native match checkpoints to their exact build, match rules and input history."""

import hashlib
import json
import os
from tempfile import NamedTemporaryFile
from functools import lru_cache
from pathlib import Path

WORLD_FILES = ("game-info.bin", "settings.bin", "spawn.bin", "ucf.bin")
INPUT_FILES = ("timeline.bin", "processed.bin", "seeds.bin", "prestate.bin", "stage-events.bin", "limits.bin")
TAPE_FILES = WORLD_FILES + INPUT_FILES


@lru_cache(maxsize=1024)
def _content(path, size, modified, changed, inode):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def content(path):
    try:
        stat = path.stat()
    except FileNotFoundError:
        return None
    return _content(path, stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns, stat.st_ino)


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def state_directory(data, identity):
    return data / "game-states" / digest(identity)


def hexadecimal_digest(value):
    return isinstance(value, str) and len(value) == 64 and all(c in "0123456789abcdef" for c in value)


def runtime_digest(data, executable, expected):
    # The Windows executable contains debug symbols. Hash it once per actual
    # file revision. Cache only a digest we measured on this machine.
    stat = executable.stat()
    identity = [str(executable.resolve()), stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns, stat.st_ino, expected]
    cached = data / "game-states" / "runtime.json"
    try:
        receipt = json.loads(cached.read_text(encoding="utf-8"))
        measured = receipt["sha256"]
        if receipt["file"] == identity and hexadecimal_digest(measured) and (not expected or measured == expected):
            return measured
    except (OSError, ValueError, KeyError, TypeError):
        pass
    measured = _content(executable, *identity[1:5])
    temp = None
    try:
        after = executable.stat()
        if (after.st_size, after.st_mtime_ns, after.st_ctime_ns, after.st_ino) == tuple(identity[1:5]):
            cached.parent.mkdir(parents=True, exist_ok=True)
            with NamedTemporaryFile(mode="w", encoding="utf-8", dir=cached.parent, delete=False) as stream:
                temp = Path(stream.name)
                json.dump({"file": identity, "sha256": measured}, stream)
            os.replace(temp, cached)
    except OSError:
        pass
    finally:
        if temp and temp.exists():
            try:
                temp.unlink()
            except OSError:
                pass
    return measured


def describe(data, identity, source, setup, assist, executable, disc, *, draft=False):
    # The installed build manifest pins the disc digest. Also bind its actual
    # file identity so replacing a disc can't silently reuse stale snapshots.
    disc_stat = disc.stat()
    expected_engine = None
    try:
        manifest = json.loads((executable.parent / "training-build.json").read_text(encoding="utf-8-sig"))
        engine_digest = str(manifest.get("engine_sha256", "")).lower()
        if hexadecimal_digest(engine_digest):
            expected_engine = engine_digest
        disc_digest = manifest["disc_sha256"].lower()
        if not hexadecimal_digest(disc_digest):
            raise ValueError("Invalid disc digest")
    except (OSError, ValueError, KeyError, AttributeError, TypeError):
        disc_digest = content(disc)
    media = [disc_digest, str(disc.resolve()), disc_stat.st_size, disc_stat.st_mtime_ns, disc_stat.st_ino]
    players = sorted((p["port"], p["character_id"], p.get("costume", 0),
                      p.get("stocks", 4), bool(p.get("ucf_cardinals", True))) for p in setup["players"])
    world = digest([1, runtime_digest(data, executable, expected_engine), media, setup["stage_id"], setup.get("seed", 0), setup.get("slippi_online", False),
                    setup.get("frozen_stadium"), setup.get("spawns", []), players,
                    setup["first_frame"], bool(setup.get("assist", assist)),
                    [content(source / name) for name in WORLD_FILES]])
    tape = digest([world, [content(source / name) for name in INPUT_FILES]])
    directory = state_directory(data, identity)
    if draft:
        directory = directory / "drafts"
    directory.mkdir(parents=True, exist_ok=True)
    target = directory / (tape + ".state")
    # Repeated edits or game upgrades must not accumulate a full memory image
    # forever. Drafts have their own budget and cannot evict the recorded tape.
    try:
        groups = {}
        for path in directory.glob("*.state*"):
            stem, _, suffix = path.name.partition(".")
            if stem != tape and len(stem) == 64 and suffix in ("state", "state.warm", "state.fork"):
                groups.setdefault(stem, []).append(path)
        if len(groups) > 2:
            newest = sorted(groups.values(), key=lambda paths: max(p.stat().st_mtime_ns for p in paths),
                            reverse=True)
            for group in newest[2:]:
                for path in group:
                    path.unlink(missing_ok=True)
    except OSError:
        pass
    return world, target
