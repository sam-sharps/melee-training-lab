"""A portable, versioned Training Lab situation and its saved input recordings."""

import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import struct
import tempfile
import uuid
import zipfile
import zlib

from engine_session import write_json
from fighter_recordings import MAX_FRAMES, RecordingTape
from frame_inputs import PAD
from game_states import TAPE_FILES
from library_labels import automatic_title
from preview_settings import clip_offsets
from replay_sources import replay_names
from replay_store import CHARACTERS, STAGES, REFERENCE_FIELDS


EXTENSION = ".mtlab"
FORMAT = "melee-training-lab"
VERSION = 1
BLOCK = 64 * 1024
MAX_ROWS = 256
MAX_MANIFEST = 4 * 1024 * 1024
MAX_BYTES = 512 * 1024 * 1024
SLOTS = tuple(f"slot{i}.pad" for i in range(1, 7))
SLOT_HEADER = struct.Struct("<8sI")
FILES = (*TAPE_FILES, "reference.csv", *SLOTS)
SETUP_FIELDS = ("stage_id", "seed", "slippi_online", "frozen_stadium", "first_frame",
                "last_frame", "spawns", "frame_seeds", "stage_events", "version", "date")
PLAYER_FIELDS = ("port", "character_id", "costume", "stocks", "ucf_cardinals", "code", "name", "type")


def _require(valid):
    if not valid:
        raise ValueError("The shared situation is incomplete or invalid.")


def _integer(value, low, high):
    _require(type(value) is int and low <= value <= high)
    return value


def _text(value):
    _require(isinstance(value, str) and "\0" not in value)
    value.encode("utf-8")
    return value


def _subset(data, fields):
    return {field: data[field] for field in fields if field in data}


def remember_source(path, directory):
    """Keep the original file with a full-game import, even if it later moves."""
    saved = directory / "source.slp"
    if saved.exists():
        return
    with tempfile.NamedTemporaryFile(dir=directory, delete=False) as temp:
        pending = Path(temp.name)
    try:
        shutil.copyfile(path, pending)
        with pending.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest()[:32] != directory.name:
                raise ValueError("The replay changed while opening. Please open it again.")
        os.replace(pending, saved)
    finally:
        pending.unlink(missing_ok=True)


def _setup(source):
    """Keep only stable game data. Runtime launch options belong to this computer."""
    setup = _subset(source, SETUP_FIELDS)
    first = _integer(setup["first_frame"], -123, 0)
    _integer(setup["last_frame"], first, first + MAX_FRAMES - 1)
    # Match the native launcher's accepted stage, fighter and stock ranges.
    stage = _integer(setup["stage_id"], 1, 32)
    setup["stage"] = STAGES.get(stage, f"Stage {stage}")
    _integer(setup.get("seed", 0), 0, 0xffffffff)
    for key in ("slippi_online", "frozen_stadium", "frame_seeds"):
        if setup.get(key) is not None:
            _require(type(setup[key]) is bool)
    for key in ("version", "date"):
        _text(setup.get(key, ""))
    _integer(setup.get("stage_events", 0), 0, MAX_FRAMES * 8)
    _require(len(source["players"]) == 2)
    ports = set()
    setup["players"] = []
    for src in source["players"]:
        player = _subset(src, PLAYER_FIELDS)
        ports.add(_integer(player["port"], 0, 3))
        player["character"] = CHARACTERS[_integer(player["character_id"], 0, len(CHARACTERS) - 1)]
        _integer(player.get("costume", 0), 0, 31)
        _integer(player.get("stocks", 4), 1, 99)
        _integer(player.get("type", 0), 0, 3)
        _require(type(player.get("ucf_cardinals", True)) is bool)
        for key in ("name", "code"):
            _text(player.get(key, ""))
        setup["players"].append(player)
    _require(len(ports) == 2)
    spawns = setup.get("spawns", [])
    _require(isinstance(spawns, list) and len(spawns) <= 2)
    for port, x, y, facing in spawns:
        _require(_integer(port, 0, 3) in ports)
        _require(all(type(n) in (int, float) and math.isfinite(n) and abs(n) < 10000 for n in (x, y, facing)))
    return setup


def _family(lab, rows, selected):
    family = lab.version_family(rows, selected)
    if not family or family[0]["kind"] == "version":
        raise ValueError("Open the original replay before sharing this variation.")
    if family[0]["kind"] == "replay":
        # Mark moment creates a separate root with its own descendants.
        for row in rows.values():
            if lab.is_replay_moment(family[0], row):
                family.extend(lab.version_family(rows, row))
    if len(family) > MAX_ROWS:
        raise ValueError("This situation has too many variations to share in one file.")
    return family


def _slot_frames(path):
    size = path.stat().st_size
    if not size:
        return 0
    _require(size >= SLOT_HEADER.size)
    with path.open("rb") as stream:
        magic, count = SLOT_HEADER.unpack(stream.read(SLOT_HEADER.size))
    _require(magic == b"MLABSLO1" and count <= MAX_FRAMES and size == SLOT_HEADER.size + count * PAD.size)
    return count


def _encode(archive, lab, family, selected):
    indices = {row["id"]: i for i, row in enumerate(family)}
    entries = []
    written = set()
    total = 0
    for index, row in enumerate(family):
        # Marks on a full match share its immutable tape, even after import.
        mark = index > 0 and row["kind"] != "version"
        _, start, end = lab.preview_range(row)
        settings = lab.copy_practice_settings(row, row)
        settings.pop("lead_seconds")
        settings.pop("end_offset")
        # Older readers reject unknown settings. Keep ordinary v1 files
        # compatible when the new opponent options aren't in use.
        if not settings.get("opponent_tracks"):
            settings.pop("opponent_tracks", None)
        if settings.get("opponent_start") != "frame":
            settings.pop("opponent_frame", None)
        if settings.get("opponent_start") == "input":
            settings.pop("opponent_start")
        for point in ("input_unlock", "force_at"):
            if settings.get(point) is None:
                settings.pop(point, None)
        entry = dict(title=row["title"], notes=row.get("notes", ""), date=row.get("date", ""),
                     port=row["port"], marker=row["marker"], start=start, end=end,
                     settings=settings, weights=lab.weights_for(row), files={})
        if not mark:
            directory, setup = lab.prepare(row)
            if not (directory / "timeline.bin").is_file():
                raise ValueError("Save a recorded situation before sharing it.")
            entry["setup"] = _setup(setup)
        if row["kind"] == "version":
            entry["parent"] = indices.get(row.get("parent_id"), indices[row["root_id"]])
            entry.update(_subset(row, ("fork_frame", "fork_port", "recorded_end")))
        if index == 0:
            source = Path(row["path"]) if row.get("path") else directory / "source.slp"
            if source.is_file():
                total += source.stat().st_size
                if total > MAX_BYTES:
                    raise ValueError("The replay is too large to share.")
                archive.write(source, "original.slp")
        # Identical stretches of inputs and world state occur in most forks.
        # Each block is compressed once, even across differently sized tapes.
        for name in SLOTS if mark else FILES:
            path = (lab.slots_dir(row) if name in SLOTS else directory) / name
            if not path.is_file():
                continue
            # Stopping a capture before the first tick can leave an empty slot.
            if name in SLOTS and not _slot_frames(path):
                continue
            blocks = entry["files"][name] = []
            with path.open("rb") as stream:
                while data := stream.read(BLOCK):
                    total += len(data)
                    if total > MAX_BYTES:
                        raise ValueError("The recordings are too large to share in one file.")
                    digest = hashlib.sha256(data).hexdigest()
                    blocks.append(digest)
                    if digest not in written:
                        archive.writestr("blocks/" + digest, data)
                        written.add(digest)
        entries.append(entry)
    manifest = dict(format=FORMAT, version=VERSION, selected=indices[selected["id"]],
                    full_replay=family[0]["kind"] == "replay", situations=entries)
    data = json.dumps(manifest, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode("utf-8")
    if len(data) > MAX_MANIFEST:
        raise ValueError("The recording metadata is too large to share in one file.")
    archive.writestr("manifest.json", data)


def export_situation(lab, identity, path):
    path = Path(path)
    if path.suffix.lower() != EXTENSION:
        raise ValueError("Save the shared situation with the .mtlab extension.")
    rows = lab.all_rows()
    if identity not in rows:
        raise ValueError("Choose a situation to share.")
    selected = rows[identity]
    family = _family(lab, rows, selected)
    if lab.active and lab.active[0]["id"] in {r["id"] for r in family} and lab.engine.running():
        lab.engine.persist_slots()
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False, suffix=".tmp") as temp:
        tmp = Path(temp.name)
    try:
        with zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            _encode(archive, lab, family, selected)
        os.replace(tmp, path)
    finally:
        tmp.unlink(missing_ok=True)
    return len(family)


def _read_manifest(archive):
    infos = archive.infolist()
    _require(len(infos) <= MAX_BYTES // BLOCK + MAX_ROWS * len(FILES) + 2)
    names = set(archive.namelist())
    _require(len(names) == len(infos))
    _require(all(i.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED) for i in infos))
    _require(sum(i.file_size for i in infos) <= MAX_BYTES + MAX_MANIFEST)
    _require(archive.getinfo("manifest.json").file_size <= MAX_MANIFEST)
    manifest = json.loads(archive.read("manifest.json"))
    _require(manifest["format"] == FORMAT)
    if type(manifest["version"]) is not int or manifest["version"] != VERSION:
        raise ValueError("This file uses a different Training Lab format. Check for updates.")
    rows = manifest["situations"]
    _require(isinstance(rows, list) and 0 < len(rows) <= MAX_ROWS)
    _integer(manifest["selected"], 0, len(rows) - 1)
    _require(type(manifest["full_replay"]) is bool)
    allowed = {"manifest.json", "original.slp"}
    # Limit expanded disk use, including every repeated reference to a block.
    remaining = MAX_BYTES
    if "original.slp" in names:
        remaining -= archive.getinfo("original.slp").file_size
        _require(remaining >= 0)
    for i, row in enumerate(rows):
        files = row["files"]
        _require(isinstance(files, dict))
        if i and "parent" not in row:
            _require(manifest["full_replay"] and files.keys() <= set(SLOTS) and "setup" not in row)
        else:
            _require("timeline.bin" in files and files.keys() <= set(FILES))
        for chunks in files.values():
            _require(isinstance(chunks, list))
            for digest in chunks:
                _require(isinstance(digest, str) and len(digest) == 64)
                name = "blocks/" + digest
                size = archive.getinfo(name).file_size
                _require(0 < size <= BLOCK)
                remaining -= size
                _require(remaining >= 0)
                allowed.add(name)
    _require(names <= allowed)
    return manifest


def _recording(archive, entry, directory, slots, setup):
    if directory:
        directory.mkdir()
    for name, blocks in entry["files"].items():
        if name in SLOTS:
            slots.mkdir(exist_ok=True)
            path = slots / name
        else:
            path = directory / name
        with path.open("wb") as stream:
            for digest in blocks:
                data = archive.read("blocks/" + digest)
                _require(hashlib.sha256(data).hexdigest() == digest)
                stream.write(data)
        if name in SLOTS:
            _require(_slot_frames(path) > 0)
    if not directory:
        return
    tape = RecordingTape(directory, setup)
    _require(tape.last == setup["last_frame"])
    for name, size in (("spawn.bin", 48), ("game-info.bin", 312), ("ucf.bin", 4),
                       ("seeds.bin", tape.count * 4), ("prestate.bin", tape.count * 64)):
        path = directory / name
        if path.exists():
            _require(path.stat().st_size == size)
    stages = directory / "stage-events.bin"
    if stages.exists():
        _require(stages.stat().st_size % 12 == 0)
    reference = directory / "reference.csv"
    if reference.exists():
        with reference.open("rb") as stream:
            fields = stream.readline(256).rstrip(b"\r\n").decode("ascii").split(",")
            _require(len(fields) >= 2 and tuple(fields) == REFERENCE_FIELDS[:len(fields)])
            # No quoted or multi-line fields. The reference is numeric data.
            for line in stream:
                _require(len(line) <= 1024 and line.count(b",") == len(fields) - 1
                         and not line.strip(b"0123456789+-.eE,naif\r\n"))
    write_json(directory / "setup.json", setup)
    return tape.setup_key()


def _row(lab, entries, item, asset, setup, full):
    first, last = setup["first_frame"], setup["last_frame"]
    players = {p["port"]: p for p in setup["players"]}
    port = _integer(item["port"], 0, 3)
    _require(port in players)
    other = next(p for p in players if p != port)
    row = dict(id=asset, asset=asset, kind="replay" if full and not entries else "custom",
               title=_text(item["title"]), notes=_text(item["notes"]), date=_text(item["date"]),
               first_frame=first, last_frame=last, marker=_integer(item["marker"], first, last),
               port=port, opponent_port=other, occupied_ports=list(players),
               player=players[port]["character"], opponent=players[other]["character"],
               stage=setup["stage"], stage_id=setup["stage_id"], **replay_names(setup["players"], port))
    if "parent" not in item and automatic_title(row):
        row["title"] = ""
    if "parent" in item:
        parent = entries[_integer(item["parent"], 0, len(entries) - 1)]
        row.update(kind="version", parent_id=parent["id"], root_id=parent.get("root_id", parent["id"]))
        for key in ("recorded_end", "fork_frame"):
            if item.get(key) is not None:
                row[key] = _integer(item[key], first, last)
        row["fork_port"] = _integer(item.get("fork_port", -1), -1, 3)
    elif entries:
        _require(full)
        row["replay_id"] = entries[0]["id"]
        row["id"] = f"moment-{entries[0]['asset']}-{row['marker']}"
    raw = item["settings"]
    _require(isinstance(raw, dict) and not raw.keys() & {"lead_seconds", "end_offset"})
    settings = lab.validated_settings(raw, portable=True)
    _require(settings.get("port", port) in players)
    settings.update(clip_offsets(row, _integer(item["start"], first, last), _integer(item["end"], first, last)))
    row["practice_settings"] = settings
    weights = item.get("weights", {})
    _require(isinstance(weights, dict) and weights.keys() <= set("123456"))
    row["slot_weights"] = {slot: _integer(weight, 0, 100) for slot, weight in weights.items()}
    return row


def _decode(lab, archive, stage):
    manifest = _read_manifest(archive)
    entries = []
    source = None
    for item in manifest["situations"]:
        mark = bool(entries) and "parent" not in item
        setup = _setup((manifest["situations"][0] if mark else item)["setup"])
        asset = entries[0]["asset"] if mark else uuid.uuid4().hex
        row = _row(lab, entries, item, asset, setup, manifest["full_replay"])
        key = _recording(archive, item, None if mark else stage / asset, stage / ("slots-" + row["id"]), setup)
        if not entries:
            source = key
            if "original.slp" in archive.namelist():
                with archive.open("original.slp") as stream, (stage / asset / "source.slp").open("wb") as dest:
                    shutil.copyfileobj(stream, dest)
        _require(mark or key == source)
        entries.append(row)
    _require(len({row["id"] for row in entries}) == len(entries))
    return entries, manifest["selected"]


def import_situation(lab, path):
    """Validate into a private staging area. Publish all rows in one catalog write."""
    path = Path(path)
    if path.stat().st_size > MAX_BYTES + 16 * 1024 * 1024:
        raise ValueError("This shared situation is too large.")
    with tempfile.TemporaryDirectory(dir=lab.data) as temp:
        stage = Path(temp)
        try:
            with zipfile.ZipFile(path) as archive:
                entries, selected = _decode(lab, archive, stage)
        except (zipfile.BadZipFile, KeyError, TypeError, IndexError, AttributeError, OverflowError,
                RuntimeError, struct.error, EOFError, zlib.error) as exc:
            raise ValueError("Could not read this Training Lab file. Download a fresh copy.") from exc
        published = []
        try:
            for row in entries:
                asset = row["asset"]
                for src, dest in ((stage / asset, lab.data / "authored" / asset),
                                  (stage / ("slots-" + row["id"]), lab.slots_dir(row))):
                    if src.exists():
                        dest.parent.mkdir(exist_ok=True)
                        src.rename(dest)
                        published.append(dest)
            personal = {**lab.personal, **{row["id"]: row for row in entries}}
            write_json(lab.data / "situations.json", personal)
        except BaseException:
            for dest in published:
                shutil.rmtree(dest, ignore_errors=True)
            raise
        lab.personal = personal
        return entries[selected]["id"]
