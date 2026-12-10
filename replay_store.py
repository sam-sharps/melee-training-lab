"""Slippi replay library, native input export, and independent post-frame checks.

Frame numbers throughout are the signed numbers in the .slp file. Ports are
zero-based. Source replay files are always opened read-only.
"""
from __future__ import annotations

import base64
from collections import deque
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import sqlite3
import struct
import tempfile
import unicodedata
import zlib
from datetime import datetime

from frame_inputs import BUTTONS, PAD_BUTTONS

DEFAULT_CODE = ""
DEFAULT_SEQUENCE = ("Down",)
SEQUENCE_WINDOW = 60
EDGE = struct.Struct(">iH")
RAW_HEADER = b"{U\x03raw[$U#l"
FRAME = struct.Struct(">i").unpack_from
WORD = struct.Struct(">H").unpack_from
DWORD = struct.Struct(">I").unpack_from
FLOAT = struct.Struct(">f").unpack_from
PAD = struct.Struct("<HbbbbBB")
STAGES = {2: "Fountain of Dreams", 3: "Pokémon Stadium", 8: "Yoshi’s Story",
          28: "Dream Land", 31: "Battlefield", 32: "Final Destination"}
CHARACTERS = ("Captain Falcon", "Donkey Kong", "Fox", "Mr. Game & Watch", "Kirby",
              "Bowser", "Link", "Luigi", "Mario", "Marth", "Mewtwo", "Ness", "Peach",
              "Pikachu", "Ice Climbers", "Jigglypuff", "Samus", "Yoshi", "Zelda",
              "Sheik", "Falco", "Young Link", "Dr. Mario", "Roy", "Pichu", "Ganondorf")
REFERENCE_FIELDS = ("frame", "port", "character", "state", "x", "y", "facing", "percent",
                    "stocks", "action_frame", "airborne", "jumps", "shield", "hitlag")
CACHE_VERSION = 2


class ReplayError(ValueError):
    pass


def replay_runtime_sha256():
    """Identify the exact replay importer and native launch settings used to measure a game."""
    digest = hashlib.sha256()
    directory = Path(__file__).resolve().parent
    for name in ("replay_store.py", "engine_session.py"):
        digest.update(name.encode("ascii") + b"\0")
        digest.update(hashlib.sha256((directory / name).read_bytes()).digest())
    return digest.hexdigest()


def _text(raw):
    return unicodedata.normalize("NFKC", raw.split(b"\0")[0].decode("cp932", "replace")).strip()


def _code(value):
    return unicodedata.normalize("NFKC", value).strip().upper()


class _Metadata:
    """Decode the small ordinary UBJSON metadata object following the raw array."""
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, count):
        if count < 0 or self.pos + count > len(self.data):
            raise ReplayError("Truncated metadata")
        result = self.data[self.pos:self.pos + count]
        self.pos += count
        return result

    def value(self):
        kind = self.take(1)
        formats = {b"U": ">B", b"i": ">b", b"I": ">h", b"l": ">i", b"L": ">q",
                   b"d": ">f", b"D": ">d"}
        if kind in formats:
            fmt = formats[kind]
            return struct.unpack(fmt, self.take(struct.calcsize(fmt)))[0]
        if kind in (b"S", b"H"):
            return self.take(self.value()).decode("utf-8", "replace")
        if kind == b"C":
            return self.take(1).decode("utf-8", "replace")
        if kind in (b"T", b"F", b"Z"):
            return {b"T": True, b"F": False, b"Z": None}[kind]
        if kind == b"{":
            obj = {}
            while self.data[self.pos:self.pos + 1] != b"}":
                name = self.take(self.value()).decode("utf-8")
                obj[name] = self.value()
            self.pos += 1
            return obj
        if kind == b"[":
            arr = []
            while self.data[self.pos:self.pos + 1] != b"]":
                arr.append(self.value())
            self.pos += 1
            return arr
        raise ReplayError("Unknown metadata type")


def _layout(data):
    raw = 0
    end = len(data)
    meta = {}
    partial = False
    if data.startswith(RAW_HEADER):
        raw = len(RAW_HEADER) + 4
        raw_size = DWORD(data, len(RAW_HEADER))[0]
        partial = raw_size == 0 or raw + raw_size > len(data)
        end = len(data) if partial else raw + raw_size
        key = b"U\x08metadata"
        if data.startswith(key, end):
            try:
                meta = _Metadata(data[end + len(key):]).value()
            except (ValueError, TypeError, UnicodeError, struct.error, IndexError, RecursionError):
                # Modern files carry player identities in Game Start as well.
                meta = {}
    if end < raw + 2 or data[raw] != 0x35:
        raise ReplayError("Unsupported Slippi payload table")
    table_len = data[raw + 1]
    pos = raw + table_len + 1
    if table_len % 3 != 1 or pos > end:
        raise ReplayError("Invalid event-size table")
    sizes = [0] * 256
    for i in range(raw + 2, pos, 3):
        sizes[data[i]] = WORD(data, i + 1)[0] + 1
    if not sizes[0x36] or data[pos:pos + 1] != b"6":
        raise ReplayError("Missing game setup")
    if sizes[0x37] < 0x3b or sizes[0x38] < 0x22:
        raise ReplayError("Replay is missing its controller or player-state data")
    return pos, end, sizes, meta, partial


def _setup(data, start, size, meta, path):
    event = data[start:start + size]
    if len(event) < 0x141:
        raise ReplayError("Incomplete game setup")
    stage_id = WORD(event, 0x13)[0]
    players = []
    for port in range(4):
        i = 0x65 + 0x24 * port
        character, kind, stocks, costume = event[i:i + 4]
        if kind == 3:
            continue
        names = meta.get("players", {}).get(str(port), {}).get("names", {})
        code_pos = 0x221 + port * 0x0a
        name_pos = 0x1a5 + port * 0x1f
        code = _text(event[code_pos:code_pos + 10]) if len(event) >= code_pos + 10 else ""
        name = _text(event[name_pos:name_pos + 31]) if len(event) >= name_pos + 31 else ""
        flags_pos = 0x141 + 8 * port
        ucf_flags = struct.unpack_from(">II", event, flags_pos) if len(event) >= flags_pos + 8 else (0, 0)
        players.append(dict(port=port, character_id=character, type=kind, stocks=stocks,
                            ucf_cardinals=tuple(event[1:4]) >= (3, 17, 0) and 1 in ucf_flags,
                            costume=costume, character=CHARACTERS[character] if character < len(CHARACTERS) else f"Fighter {character}",
                            code=_code(code or names.get("code", "")), name=name or names.get("netplay", "")))
    date = meta.get("startAt", "")
    if not date:
        try:
            date = datetime.strptime(path.stem[-15:], "%Y%m%dT%H%M%S").isoformat()
        except ValueError:
            pass
    return dict(stage_id=stage_id, stage=STAGES.get(stage_id, f"Stage {stage_id}"),
                players=players, date=date, version=".".join(map(str, event[1:4])),
                slippi_online=(event[0x1a4] == 8) if len(event) > 0x1a4 else any(p["code"] for p in players),
                seed=DWORD(event, 0x13d)[0], teams=bool(event[0xd]),
                pal=bool(event[0x1a1]) if len(event) > 0x1a1 else None,
                frozen_stadium=bool(event[0x1a2]) if len(event) > 0x1a2 else None)


def _inspect(path, export=False):
    data = path.read_bytes()
    pos, end, sizes, meta, partial = _layout(data)
    setup = _setup(data, pos, sizes[0x36], meta, path)
    info_block = data[pos + 5:pos + 0x13d]
    pre = [{} for _ in range(4)]
    post = [{} for _ in range(4)]
    seeds = {}
    stage_events = {}
    previous_start = None
    first = last_complete = latest_final = None
    last_pre = None
    ended = False
    while pos < end:
        kind = data[pos]
        step = sizes[kind]
        if not step or pos + step > end:
            if partial:
                break
            raise ReplayError(f"Invalid or truncated event at byte {pos}")
        if kind == 0x37 and data[pos + 6] == 0:
            frame = FRAME(data, pos + 1)[0]
            port = data[pos + 5]
            if port > 3:
                raise ReplayError("Invalid controller port")
            if first is None:
                first = frame
            last_pre = frame
            pre[port][frame] = pos
        elif kind == 0x3c:
            last_complete = FRAME(data, pos + 1)[0]
            if step >= 9:
                latest_final = FRAME(data, pos + 5)[0]
        elif kind == 0x39:
            ended = True
        elif export and kind == 0x38 and data[pos + 6] == 0:
            port = data[pos + 5]
            if port > 3:
                raise ReplayError("Invalid state port")
            post[port][FRAME(data, pos + 1)[0]] = pos
        elif kind == 0x3a:
            frame = FRAME(data, pos + 1)[0]
            if previous_start is not None and frame <= previous_start:
                # A rollback invalidates even events that do not recur on the new branch.
                for dropped in range(frame, previous_start + 1):
                    stage_events.pop(dropped, None)
                    for port in range(4):
                        pre[port].pop(dropped, None)
                        post[port].pop(dropped, None)
            previous_start = frame
            if export:
                seeds[frame] = DWORD(data, pos + 5)[0]
        elif export and kind in (0x3f, 0x40, 0x41):
            frame = FRAME(data, pos + 1)[0]
            if kind == 0x3f:
                stage_event = (1, data[pos + 5], 0, FLOAT(data, pos + 6)[0])
            elif kind == 0x40:
                stage_event = (2, 0, 0, float(data[pos + 5]))
            else:
                stage_event = (3, 0, WORD(data, pos + 5)[0], float(WORD(data, pos + 7)[0]))
            stage_events.setdefault(frame, []).append(stage_event)
        pos += step
    if first is None or last_pre is None:
        raise ReplayError("Replay has no controller frames")
    last = last_complete if last_complete is not None else last_pre
    if not ended and latest_final is not None:
        last = min(last, latest_final)
    elif partial and not ended:
        raise ReplayError("Incomplete replay has no authoritative finalized-frame boundary")
    elif not ended and "lastFrame" in meta:
        last = min(last, meta["lastFrame"])
    if last < first:
        raise ReplayError("Replay has no finalized frames")
    setup.update(first_frame=first, last_frame=last, partial=partial or not ended)
    setup["presses"] = []
    if not export:
        setup["button_edges"] = []
    for frames in pre:
        down = []
        edges = bytearray()
        previous = previous_frame = None
        for frame in sorted(frames):
            if frame > last:
                break
            held = WORD(data, frames[frame] + 0x31)[0] & PAD_BUTTONS
            # A held button on the first frame or after a gap has no witnessed press.
            if previous_frame == frame - 1:
                pressed = held & ~previous
                if pressed & BUTTONS["Down"]:
                    down.append(frame)
                if pressed and not export:
                    edges.extend(EDGE.pack(frame, pressed))
            previous, previous_frame = held, frame
        setup["presses"].append(down)
        if not export:
            # Compact the sparse edges so scans can change buttons without rereading SLPs.
            setup["button_edges"].append(base64.b64encode(zlib.compress(edges)).decode("ascii") if edges else "")
    return setup, (data, sizes, pre, post, seeds, info_block, stage_events) if export else None


def _db(path):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(path, timeout=30)
    db.execute("PRAGMA journal_mode=WAL")
    db.execute("""CREATE TABLE IF NOT EXISTS replay_index (
        path TEXT PRIMARY KEY, folder TEXT NOT NULL, modified INTEGER NOT NULL,
        size INTEGER NOT NULL, version INTEGER NOT NULL, summary TEXT, error TEXT)""")
    db.execute("CREATE INDEX IF NOT EXISTS replay_root ON replay_index(folder)")
    return db


def bookmark_sequence(value):
    if (not isinstance(value, (tuple, list)) or not 1 <= len(value) <= 3
            or any(not isinstance(button, str) or button not in BUTTONS for button in value)):
        raise ValueError("Choose one to three GameCube buttons for the bookmark.")
    return tuple(value)


def _mark_frames(summary, port, sequence):
    if sequence == DEFAULT_SEQUENCE:
        return summary["presses"][port]
    bits = tuple(BUTTONS[name] for name in sequence)
    if all(name == "Down" for name in sequence):
        events = ((frame, BUTTONS["Down"]) for frame in summary["presses"][port])
    else:
        # A version-one cache only knows D-pad Down until the next full scan.
        streams = summary.get("button_edges")
        if not streams or not streams[port]:
            return []
        events = EDGE.iter_unpack(zlib.decompress(base64.b64decode(streams[port])))
    mask = 0
    for bit in bits:
        mask |= bit
    frames = []
    recent = deque(maxlen=len(bits))
    for frame, pressed in events:
        if not pressed & mask:
            continue
        recent.append((frame, pressed))
        if (len(recent) == len(bits) and frame - recent[0][0] <= SEQUENCE_WINDOW
                and all(edge & bit for (_, edge), bit in zip(recent, bits))):
            frames.append(frame)
            recent.clear()  # A press belongs to at most one bookmark.
    return frames


def _results(rows, connect_code, sequence=DEFAULT_SEQUENCE):
    sequence = bookmark_sequence(sequence)
    markers, errors = [], []
    games = skipped = 0
    code = _code(connect_code)
    for path, packed, error in rows:
        if error:
            errors.append(dict(path=path, error=error))
            continue
        summary = json.loads(packed)
        games += 1
        if code:
            matches = [p for p in summary["players"] if p["code"] == code]
            if len(matches) != 1:
                skipped += 1
                continue
        else:
            matches = [p for p in summary["players"] if p["type"] == 0]
        for player in matches:
            rivals = [p for p in summary["players"] if p is not player]
            for frame in _mark_frames(summary, player["port"], sequence):
                if frame <= summary["first_frame"]:
                    continue
                identity = os.path.normcase(path) + f"\0{player['port']}\0{frame}"
                markers.append(dict(
                    id=hashlib.sha256(identity.encode("utf-8")).hexdigest()[:24],
                    path=path, frame=frame, first_frame=summary["first_frame"],
                    last_frame=summary["last_frame"], port=player["port"], connect_code=player["code"],
                    name=player["name"], character=player["character"], date=summary["date"],
                    occupied_ports=[p["port"] for p in summary["players"]],
                    opponent_port=rivals[0]["port"] if len(rivals) == 1 else None,
                    stage=summary["stage"], stage_id=summary["stage_id"],
                    opponent=", ".join(p["name"] or p["code"] or f"P{p['port'] + 1}" for p in rivals),
                    opponent_character=", ".join(p["character"] for p in rivals)))
    markers.sort(key=lambda m: (m["date"], m["path"], m["frame"]), reverse=True)
    return dict(games=games, markers=markers, skipped=skipped, errors=errors)


def _root(folder):
    return os.path.normcase(str(Path(folder).expanduser().resolve()))


def load_library(cache_path, folder, connect_code=DEFAULT_CODE, sequence=DEFAULT_SEQUENCE):
    """Return cached marker rows immediately while a background scan runs."""
    db = _db(cache_path)
    try:
        rows = list(db.execute("SELECT path,summary,error FROM replay_index WHERE folder=? AND version BETWEEN 1 AND ?",
                               (_root(folder), CACHE_VERSION)))
    finally:
        db.close()
    result = _results(rows, connect_code, sequence)
    return dict(result, cached=len(rows), parsed=0)


def scan_library(folder, cache_path, connect_code=DEFAULT_CODE, progress=None, sequence=DEFAULT_SEQUENCE):
    """Index all .slp under folder. Cache every player's rising edges once."""
    sequence = bookmark_sequence(sequence)
    minimum_version = 1 if all(button == "Down" for button in sequence) else CACHE_VERSION
    root = _root(folder)
    if not Path(root).is_dir():
        raise FileNotFoundError(f"Replay folder does not exist: {folder}")
    db = _db(cache_path)
    def directory_error(exc):
        raise exc

    try:
        old = {p: (m, n, v) for p, m, n, v in db.execute(
            "SELECT path,modified,size,version FROM replay_index WHERE folder=?", (root,))}
        files = sorted((Path(parent, f) for parent, _, names in os.walk(root, onerror=directory_error)
                        for f in names if f.lower().endswith(".slp")), reverse=True)
        cached = parsed = 0
        transient = []
        for number, file in enumerate(files, 1):
            path = str(file)
            previous = old.pop(path, None)
            try:
                stat = file.stat()
                if (previous and previous[:2] == (stat.st_mtime_ns, stat.st_size)
                        and minimum_version <= previous[2] <= CACHE_VERSION):
                    cached += 1
                else:
                    summary = error = None
                    try:
                        result, _ = _inspect(file)
                        summary = json.dumps(result, ensure_ascii=False, separators=(",", ":"))
                    except (ReplayError, struct.error) as e:
                        error = str(e)
                    db.execute("INSERT OR REPLACE INTO replay_index VALUES (?,?,?,?,?,?,?)",
                               (path, root, stat.st_mtime_ns, stat.st_size, CACHE_VERSION, summary, error))
                    parsed += 1
            except OSError as e:
                transient.append(dict(path=path, error=str(e)))
            if number % 32 == 0:
                db.commit()
            if progress and (number == len(files) or number % 16 == 0 or number == 1):
                progress(number, len(files))
        db.executemany("DELETE FROM replay_index WHERE path=? AND folder=?", ((p, root) for p in old))
        db.commit()
        rows = list(db.execute("SELECT path,summary,error FROM replay_index WHERE folder=? AND version BETWEEN 1 AND ?",
                               (root, CACHE_VERSION)))
        result = _results(rows, connect_code, sequence)
        result["errors"].extend(transient)
        return dict(result, cached=cached, parsed=parsed)
    finally:
        db.close()


def _axis(data, pos, size, raw_offset, processed):
    if raw_offset < size:
        byte = data[pos + raw_offset]
        return byte if byte < 128 else byte - 256
    return max(-128, min(127, round(80 * processed)))


def _trigger(value):
    return max(0, min(140, round(140 * value)))


def _post_values(data, pos, size):
    def optional(fmt, off):
        return fmt.unpack_from(data, pos + off)[0] if off + fmt.size <= size else None

    return (data[pos + 7], WORD(data, pos + 8)[0],
            *struct.unpack_from(">4f", data, pos + 0xa), data[pos + 0x21],
            optional(struct.Struct(">f"), 0x22), optional(struct.Struct("B"), 0x2f),
            optional(struct.Struct("B"), 0x32), FLOAT(data, pos + 0x1a)[0],
            optional(struct.Struct(">f"), 0x49))


def _atomic_write(path, content):
    from tempfile import NamedTemporaryFile
    with NamedTemporaryFile(dir=path.parent, prefix=path.name + ".", delete=False) as out:
        temp = Path(out.name)
        try:
            out.write(content)
        except BaseException:
            out.close()
            temp.unlink(missing_ok=True)
            raise
    try:
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


def export_timeline(path, directory, *, expected_digest=None):
    """Prepare full-match native inputs and post-frame evidence; never crop to a marker."""
    import io
    path, dest = Path(path), Path(directory)
    setup, payload = _inspect(path, export=True)
    data, sizes, pre, post, seeds, info_block, stage_events = payload
    if expected_digest is not None and hashlib.sha256(data).hexdigest() != expected_digest:
        raise ReplayError("The replay changed while opening. Try again once it has finished saving.")
    first, last = setup["first_frame"], setup["last_frame"]
    count = last - first + 1
    if count > sum(map(len, pre)):
        raise ReplayError("Input timeline contains a gap")
    raw = bytearray(struct.pack("<8siI", b"MLABPAD1", first, count))
    raw.extend(bytes(count * 4 * PAD.size))
    processed_pad = struct.Struct("<5fI")
    processed = bytearray(count * 4 * processed_pad.size)
    spawn = bytearray(4 * 12)
    prestate_row = struct.Struct("<4f")
    prestate = bytearray(prestate_row.pack(math.nan, math.nan, math.nan, math.nan) * (count * 4))
    reference = io.StringIO(newline="")
    writer = csv.writer(reference, lineterminator="\n")
    writer.writerow(REFERENCE_FIELDS)
    active = {p["port"] for p in setup["players"]}
    saw_frame = bytearray(count)
    for port in range(4):
        if first in pre[port]:
            xyz = struct.unpack_from(">3f", data, pre[port][first] + 0xd)
            struct.pack_into("<3f", spawn, port * 12, *xyz)
        for frame, pos in pre[port].items():
            if not first <= frame <= last:
                continue
            i = frame - first
            saw_frame[i] = 1
            out = 4 * i + port
            x, y, facing = struct.unpack_from(">3f", data, pos + 0xd)
            percent = FLOAT(data, pos + 0x3c)[0] if sizes[0x37] >= 0x40 else math.nan
            prestate_row.pack_into(prestate, out * prestate_row.size, x, y, facing, percent)
            axes = struct.unpack_from(">5fI", data, pos + 0x19)
            processed_pad.pack_into(processed, out * processed_pad.size, *axes)
            buttons, left, right = struct.unpack_from(">Hff", data, pos + 0x31)
            raw_axes = [_axis(data, pos, sizes[0x37], off, axes[j])
                        for j, off in enumerate((0x3b, 0x40, 0x41, 0x42))]
            PAD.pack_into(raw, 16 + out * PAD.size, buttons, *raw_axes, _trigger(left), _trigger(right))
    if 0 in saw_frame:
        raise ReplayError(f"Missing controller data at frame {first + saw_frame.index(0)}")
    for frame in range(first, last + 1):
        for port in sorted(active):
            pos = post[port].get(frame)
            if pos is not None:
                writer.writerow((frame, port, *_post_values(data, pos, sizes[0x38])))
    if not any(post):
        raise ReplayError("Replay contains no authoritative post-frame data")
    dest.mkdir(parents=True, exist_ok=True)
    _atomic_write(dest / "timeline.bin", raw)
    _atomic_write(dest / "processed.bin", processed)
    ucf = bytearray(4)
    for player in setup["players"]:
        ucf[player["port"]] = int(player["ucf_cardinals"])
    _atomic_write(dest / "ucf.bin", ucf)
    _atomic_write(dest / "spawn.bin", spawn)
    _atomic_write(dest / "prestate.bin", prestate)
    _atomic_write(dest / "game-info.bin", info_block)
    stage_bytes = bytearray()
    for frame in sorted(stage_events):
        if first <= frame <= last:
            for event in stage_events[frame]:
                stage_bytes.extend(struct.pack("<iBBHf", frame, *event))
    _atomic_write(dest / "stage-events.bin", stage_bytes)
    setup["stage_events"] = len(stage_bytes) // 12
    _atomic_write(dest / "reference.csv", reference.getvalue().encode("ascii"))
    seed_file = dest / "seeds.bin"
    setup["frame_seeds"] = all(i in seeds for i in range(first, last + 1))
    if setup["frame_seeds"]:
        seed_bytes = bytearray(4 * count)
        for i in range(count):
            struct.pack_into("<I", seed_bytes, i * 4, seeds[first + i])
        _atomic_write(seed_file, seed_bytes)
    else:
        seed_file.unlink(missing_ok=True)
    return setup


def require_two_fighters(setup):
    if len(setup["players"]) != 2 or setup.get("teams"):
        raise ReplayError("Native takeover currently supports two-fighter matches.")


def import_replay(path, asset_root):
    """Store one complete source tape for the replay, its moments and future visits."""
    path, asset_root = Path(path), Path(asset_root)
    if path.suffix.lower() != ".slp":
        raise ReplayError("Choose a Slippi replay (.slp).")
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    asset = digest[:32]
    dest = asset_root / asset
    setup_file = dest / "setup.json"
    if not setup_file.is_file():
        asset_root.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=asset_root) as staging:
            tape = Path(staging) / "tape"
            setup = export_timeline(path, tape, expected_digest=digest)
            require_two_fighters(setup)
            (tape / "setup.json").write_text(json.dumps(setup), encoding="utf-8")
            try:
                tape.rename(dest)
            except OSError:
                if not setup_file.is_file():
                    raise
    return asset, json.loads(setup_file.read_text(encoding="utf-8"))


def practice_start(marker, seconds):
    """Select any whole-frame lead-in from the original replay."""
    seconds = float(seconds)
    if not math.isfinite(seconds) or seconds < 0:
        raise ValueError("Lead-in must be a finite, non-negative number of seconds")
    return max(int(marker["first_frame"]), int(marker["frame"]) - round(seconds * 60))


# Absolute tolerances allow for CSV float formatting. Gameplay states, stock
# counts, directions and other discrete fields must match exactly.
TOLERANCES = {key: (0.001 if key in ("x", "y", "percent", "action_frame", "shield", "hitlag") else 0.0)
              for key in REFERENCE_FIELDS[2:]}


def compare_fidelity(reference, observed, start_frame=None, end_frame=None):
    """Compare native post-frame telemetry across a closed, source-frame interval."""
    def read_csv(path):
        out = {}
        duplicate = 0
        with Path(path).open(encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if not {"frame", "port"}.issubset(reader.fieldnames or ()):
                raise ValueError("Telemetry header is missing frame and port")
            for row in reader:
                frame = int(row["frame"])
                if (start_frame is not None and frame < start_frame) or (end_frame is not None and frame > end_frame):
                    continue
                key = (frame, int(row["port"]))
                duplicate += int(key in out)
                out[key] = row
        return out, duplicate

    expected, duplicate_reference = read_csv(reference)
    try:
        actual, duplicate_observed = read_csv(observed)
    except (FileNotFoundError, ValueError, csv.Error) as e:
        actual, duplicate_observed = {}, 0
        read_error = str(e)
    else:
        read_error = None
    matched = compared = missing_values = 0
    first_divergence = None
    first_missing = None
    max_error = {}
    comparisons = {}
    mismatches = {}
    for key in sorted(expected):
        ref = expected[key]
        row = actual.get(key)
        if row is None:
            if first_missing is None:
                first_missing = dict(frame=key[0], port=key[1], field="row")
            continue
        compared += 1
        clean = True
        for field, tolerance in TOLERANCES.items():
            if ref.get(field) in (None, ""):
                continue
            exp = float(ref[field])
            try:
                value = float(row[field])
                if not math.isfinite(value):
                    raise ValueError("Non-finite native telemetry")
            except (KeyError, ValueError, TypeError):
                missing_values += 1
                clean = False
                if first_missing is None:
                    first_missing = dict(frame=key[0], port=key[1], field=field)
                continue
            diff = abs(value - exp)
            comparisons[field] = comparisons.get(field, 0) + 1
            max_error[field] = max(max_error.get(field, 0.0), diff)
            if diff > tolerance or not math.isfinite(exp):
                clean = False
                mismatches[field] = mismatches.get(field, 0) + 1
                if first_divergence is None:
                    first_divergence = dict(frame=key[0], port=key[1], field=field, expected=exp, actual=value)
        matched += int(clean)
    frames = {f for f, _ in expected}
    interval_start = start_frame if start_frame is not None else min(frames, default=0)
    interval_end = end_frame if end_frame is not None else max(frames, default=-1)
    missing_frames = max(0, interval_end - interval_start + 1 - len(frames))
    missing = len(expected) - compared
    unexpected = len(actual.keys() - expected.keys())
    # An empty/broken reference or wholly absent game-state column cannot be certified.
    core = {"character", "state", "x", "y", "facing", "percent", "stocks"}
    complete = (bool(expected) and core.issubset(comparisons) and not missing and not missing_values
                and not missing_frames and not unexpected and not duplicate_reference and not duplicate_observed)
    status = "diverged" if first_divergence else ("match" if complete else "incomplete")
    return dict(status=status, expected_rows=len(expected), matched_rows=matched, compared_rows=compared,
                missing_rows=missing, missing_values=missing_values, unexpected_rows=unexpected,
                missing_reference_frames=missing_frames, complete_coverage=bool(complete),
                duplicate_rows=duplicate_reference + duplicate_observed, first_divergence=first_divergence,
                first_missing=first_missing, max_abs_error=max_error, fields_compared=comparisons,
                field_mismatches=mismatches, read_error=read_error)
