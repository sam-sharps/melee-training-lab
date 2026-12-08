"""Exact GameCube reports for the native frame viewer, editor and saved variations."""

from contextlib import ExitStack
import math
import os
from pathlib import Path
import struct

PAD = struct.Struct("<HbbbbBB")
PACKET_HEAD = struct.Struct("<Iii")
PACKET_SIZE = 88
FUTURE_HEAD = struct.Struct("<8si")
FUTURE_PAD = struct.Struct("<ii8s24s")
PAD_BUTTONS = 0x1F7F
BUTTONS = {
    "A": 0x100, "B": 0x200, "X": 0x400, "Y": 0x800,
    "Z": 0x10, "L": 0x40, "R": 0x20, "Start": 0x1000,
    "Left": 1, "Right": 2, "Down": 4, "Up": 8,
}


def patch_pad(before, values, buttons, axes):
    """Replace only the selected digital bits and analog channels."""
    return ((before[0] & ~buttons) | (values[0] & buttons),
            *(values[i + 1] if axes & (1 << i) else before[i + 1] for i in range(6)))


def validated_pad(report):
    if (not isinstance(report, (tuple, list)) or len(report) != 7
            or any(type(v) is not int for v in report)):
        raise ValueError("A controller report needs buttons, four stick axes and two triggers.")
    buttons, x, y, cx, cy, left, right = report
    if (buttons < 0 or buttons & ~PAD_BUTTONS
            or any(not -128 <= v <= 127 for v in (x, y, cx, cy))
            or any(not 0 <= v <= 255 for v in (left, right))):
        raise ValueError("A button, stick or trigger value is outside the GameCube range.")
    return tuple(report)


class PadTelemetry:
    """Read the latest complete native controller sample without waiting for a UI snapshot."""

    def __init__(self):
        self.directory = self.stream = self.sequence = self.sample = None

    def close(self):
        if self.stream:
            self.stream.close()
        self.directory = self.stream = self.sequence = self.sample = None

    def read(self, directory):
        if directory is None:
            self.close()
            return None
        directory = Path(directory)
        try:
            if self.directory != directory:
                self.close()
                self.stream = (directory / "pads.bin").open("rb", buffering=0)
                self.directory = directory
            self.stream.seek(0)
            blob = self.stream.read(PACKET_SIZE * 2)
        except OSError:
            self.close()
            return None
        chosen = None
        for offset in range(0, len(blob) - PACKET_SIZE + 1, PACKET_SIZE):
            sequence, frame, socket = PACKET_HEAD.unpack_from(blob, offset)
            end, = struct.unpack_from("<I", blob, offset + PACKET_SIZE - 4)
            if sequence and sequence == end and (
                chosen is None or 0 < (sequence - chosen[0]) % (1 << 32) < (1 << 31)
            ):
                chosen = sequence, frame, socket, offset
        if chosen and chosen[0] != self.sequence:
            self.sequence, frame, socket, offset = chosen
            pads = list(PAD.iter_unpack(blob[offset + PACKET_HEAD.size:offset + PACKET_SIZE - 4]))
            self.sample = dict(frame=frame, pads=pads[:4], previous_pads=pads[4:8],
                               physical_port=socket, physical_pad=pads[8] if socket >= 0 else None)
        return self.sample


def future_input_end(run, cursor, first):
    path = run / "attempt-future.bin"
    if not path.exists():
        return cursor
    with path.open("rb") as stream:
        header = stream.read(FUTURE_HEAD.size)
        if len(header) == FUTURE_HEAD.size:
            magic, end = FUTURE_HEAD.unpack(header)
            length = os.fstat(stream.fileno()).st_size - FUTURE_HEAD.size
            if (magic == b"MLABFUT1" and cursor <= end < first + 1_000_000
                    and length % FUTURE_PAD.size == 0 and length <= 4_000_000 * FUTURE_PAD.size):
                return end
    raise ValueError("The native recording has an incomplete future input track.")


def write_future_inputs(run, dest, source, first, cursor, end):
    """Overlay only retained or explicitly edited pads on a newly captured source copy."""
    if end == cursor:
        return None
    first_change = None
    with ExitStack() as files:
        src = files.enter_context((run / "attempt-future.bin").open("rb"))
        timeline = files.enter_context((dest / "timeline.bin").open("r+b"))
        original = source / "timeline.bin"
        parent = files.enter_context(original.open("rb")) if original.is_file() else None
        processed_file = dest / "processed.bin"
        processed = files.enter_context(processed_file.open("r+b")) if processed_file.is_file() else None
        src.seek(FUTURE_HEAD.size)
        while block := src.read(FUTURE_PAD.size * 1024):
            if len(block) % FUTURE_PAD.size:
                raise ValueError("The native recording is missing controller input bytes.")
            for frame, port, pad, normalized in FUTURE_PAD.iter_unpack(block):
                if not cursor < frame <= end or port not in range(4):
                    raise ValueError("A recorded controller input is outside the saved timeline.")
                index = (frame - first) * 4 + port
                address = 16 + index * PAD.size
                if first_change is None or frame < first_change:
                    # A rewind may put the captured prefix before the first changed
                    # input. Recorded stage events must stop at that future fork.
                    if parent:
                        parent.seek(address)
                    prior = parent.read(PAD.size) if parent else b""
                    if math.isnan(struct.unpack_from("<f", normalized)[0]) or pad != (prior or bytes(PAD.size)):
                        first_change = frame
                timeline.seek(address)
                timeline.write(pad)
                if processed:
                    processed.seek(index * 24)
                    processed.write(normalized)
    return first_change
