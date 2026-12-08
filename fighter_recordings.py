"""Frame-aligned fighter recordings from immutable native training tapes."""

from dataclasses import dataclass
import hashlib
import math
import shutil
import struct

from situation_workspace import PAD_HEADER, SETUP_FILES


RAW_SIZE = 8
PROCESSED = struct.Struct("<5fI")
RAW_ONLY = PROCESSED.pack(math.nan, 0, 0, 0, 0, 0)
NEUTRAL = bytes(RAW_SIZE)
MAX_FRAMES = 1_000_000


def _channel(stream, port, width):
    """Deinterleave one physical port without allocating one object per tick."""
    result = bytearray(len(stream) // 4)
    for byte in range(width):
        result[byte::width] = stream[port * width + byte::4 * width]
    return bytes(result)


def _write_channel(stream, source, port, width):
    for byte in range(width):
        stream[port * width + byte::4 * width] = source[byte::width]


def _stream(directory, name, size):
    path = directory / name
    if not path.exists():
        return None
    if path.stat().st_size != size:
        raise ValueError(f"Incomplete recording file {name}.")
    return path.read_bytes()


@dataclass
class FighterRecording:
    first: int
    raw: bytes
    processed: bytes

    def __post_init__(self):
        self.count = len(self.raw) // RAW_SIZE
        # Native Melee reads the six processed fields only when x is finite.
        # All other reports request the game's own processing of the raw pad.
        canonical = None
        for i, (x, *_) in enumerate(PROCESSED.iter_unpack(self.processed)):
            if not math.isfinite(x):
                at = i * PROCESSED.size
                if self.processed[at:at + PROCESSED.size] != RAW_ONLY:
                    if canonical is None:
                        canonical = bytearray(self.processed)
                    canonical[at:at + PROCESSED.size] = RAW_ONLY
        self.effective = bytes(canonical) if canonical is not None else self.processed
        # Reading past a tape supplies the neutral hardware pad. Remove only
        # that implicit tail so pairing with a longer opponent preserves identity.
        end = self.count
        while (end and self.raw[(end-1)*RAW_SIZE:end*RAW_SIZE] == NEUTRAL
               and self.effective[(end-1)*PROCESSED.size:end*PROCESSED.size] == RAW_ONLY):
            end -= 1
        digest = hashlib.sha256(b"Melee fighter input v1\0" + struct.pack("<iI", self.first, end))
        digest.update(memoryview(self.raw)[:end*RAW_SIZE])
        digest.update(memoryview(self.effective)[:end*PROCESSED.size])
        self.identity = digest.hexdigest()

    def differing_frame(self, other, *, last=False):
        if self.first != other.first:
            raise ValueError("These recordings start on different game frames.")
        if self.identity == other.identity:
            return None
        frames = range(max(self.count, other.count))
        for i in reversed(frames) if last else frames:
            r, n = i * RAW_SIZE, i * PROCESSED.size
            if ((self.raw[r:r+RAW_SIZE] or NEUTRAL) != (other.raw[r:r+RAW_SIZE] or NEUTRAL)
                    or (self.effective[n:n+PROCESSED.size] or RAW_ONLY)
                    != (other.effective[n:n+PROCESSED.size] or RAW_ONLY)):
                return self.first + i
        return None


class RecordingTape:
    def __init__(self, directory, setup):
        self.directory = directory
        self.setup = setup
        timeline = directory / "timeline.bin"
        if not timeline.is_file():
            raise ValueError("This situation has no saved fighter inputs yet.")
        with timeline.open("rb") as src:
            head = src.read(PAD_HEADER.size)
            if len(head) != PAD_HEADER.size:
                raise ValueError("Incomplete input timeline.")
            magic, self.first, self.count = PAD_HEADER.unpack(head)
            if (magic != b"MLABPAD1" or not 0 < self.count <= MAX_FRAMES
                    or self.first != setup["first_frame"] or not -123 <= self.first <= 0
                    or timeline.stat().st_size != PAD_HEADER.size + self.count * 4 * RAW_SIZE):
                raise ValueError("This recording has an invalid frame range.")
            raw = src.read()
        self.last = self.first + self.count - 1
        processed = _stream(directory, "processed.bin", self.count * 4 * PROCESSED.size)
        self.tracks = {}
        for player in setup["players"]:
            port = player["port"]
            if type(port) is not int or port not in range(4) or port in self.tracks:
                raise ValueError("Invalid fighter ports in the recording.")
            normalized = _channel(processed, port, PROCESSED.size) if processed is not None else RAW_ONLY * self.count
            self.tracks[port] = FighterRecording(self.first, _channel(raw, port, RAW_SIZE), normalized)
        if len(self.tracks) != 2:
            raise ValueError("Pairing requires two occupied fighter ports.")
        bounds = _stream(directory, "limits.bin", 8)
        self.limits = struct.unpack("<ii", bounds) if bounds is not None else (self.last, self.last)

    def setup_key(self):
        lineup = sorted((p["port"], p["character_id"], p.get("costume", 0), p.get("stocks", 4),
                         p.get("ucf_cardinals", True)) for p in self.setup["players"])
        return (self.first, self.setup["stage_id"], self.setup.get("seed", 0),
                self.setup.get("slippi_online", False), self.setup.get("frozen_stadium"),
                self.setup.get("spawns", []), lineup)

    def difference(self, tracks):
        changed = []
        for port, track in tracks.items():
            frame = self.tracks[port].differing_frame(track)
            if frame is not None:
                changed.append((frame, port))
        return min(changed) if changed else (None, -1)


def write_pair(dest, tracks, reference, *, original_available):
    """Write a new native tape. Only a common prefix can supply shared world state."""
    first = next(iter(tracks.values())).first
    count = max(t.count for t in tracks.values())
    last = first + count - 1
    raw = bytearray(count * 4 * RAW_SIZE)
    processed = bytearray(RAW_ONLY * (count * 4))
    # Preserve the source representation on unused sockets. Input from an
    # occupied port is always replaced in full from the selected recording.
    overlap = min(count, reference.count)
    with (reference.directory / "timeline.bin").open("rb") as src:
        src.seek(PAD_HEADER.size)
        raw[:overlap * 4 * RAW_SIZE] = src.read(overlap * 4 * RAW_SIZE)
    source_processed = reference.directory / "processed.bin"
    if source_processed.is_file():
        with source_processed.open("rb") as src:
            processed[:overlap * 4 * PROCESSED.size] = src.read(overlap * 4 * PROCESSED.size)
    for port, track in tracks.items():
        _write_channel(raw, track.raw + NEUTRAL * (count-track.count), port, RAW_SIZE)
        _write_channel(processed, track.processed + RAW_ONLY * (count-track.count), port, PROCESSED.size)
    (dest / "timeline.bin").write_bytes(PAD_HEADER.pack(b"MLABPAD1", first, count) + raw)
    (dest / "processed.bin").write_bytes(processed)

    # Original owns the starting world state. Even a donor with identical
    # inputs might have changed damage manually during its recorded attempt.
    difference, _ = reference.difference(tracks)
    through = min(reference.last, last, difference-1 if difference is not None else last)
    if not original_available:
        through = first-1
    authority, stage = (min(limit, through) for limit in reference.limits)
    for name, width in (("seeds.bin", 4), ("prestate.bin", 64)):
        data = _stream(reference.directory, name, reference.count * width)
        if data is not None:
            with (dest / name).open("wb") as stream:
                stream.write(data[:count * width])
                stream.truncate(count * width)
    (dest / "limits.bin").write_bytes(struct.pack("<ii", authority, stage))
    for name in SETUP_FILES:
        src = reference.directory / name
        if src.is_file():
            shutil.copyfile(src, dest / name)
    # A Slippi post-frame comparison is independent evidence only while *both*
    # input tracks agree with that game. A mismatched suffix must be simulated.
    path = reference.directory / "reference.csv"
    if original_available and path.is_file():
        with path.open("rb") as src, (dest / "reference.csv").open("wb") as out:
            out.write(src.readline())
            for line in src:
                if int(line.split(b",", 1)[0]) > through:
                    break
                out.write(line)
    return first, last
