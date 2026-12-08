"""Source-scoped native thumbnails used while a replay timeline is moving."""

from bisect import bisect_left, insort
from math import ceil
from pathlib import Path
import threading

from engine_session import read_json, write_json

MATCH_ENDED = "Native match ended before the selected frame"


def sample_ranges(start, cue, end, *, first, last):
    """Prioritize the warm interval; keep long custom ranges and whole games bounded."""
    start = max(first, min(start, last))
    end = max(start, min(end, last))
    cue = max(start, min(cue, end))
    # Align to source frames so nearby bookmarks in the same match share images.
    def grid(a, b, stride):
        return set(range(-(-a // stride) * stride, b + 1, stride))

    fine_stride = max(8, ceil((end - start) / (300 * 8)) * 8)
    whole_stride = max(120, ceil((last - first) / (32 * 120)) * 120)
    coarse = {start, cue, end} | grid(start, end, fine_stride * 10)
    whole = {first, last} | grid(first, last, whole_stride)
    fine = grid(start, end, fine_stride)
    return tuple(sorted(coarse)), tuple(sorted(fine - coarse)), tuple(sorted(whole - coarse - fine))


class ScrubFrames:
    def __init__(self, owner, folder, row, settings):
        self.owner = owner
        self.folder = Path(folder)
        self.row, self.settings = dict(row), dict(settings)
        self.lock = threading.Lock()
        self.files = {}
        self.ordered = []
        self.terminal_frame = None
        self.directory_stamp = object()
        self.refresh()

    def refresh(self):
        try:
            stamp = self.folder.stat().st_mtime_ns
        except FileNotFoundError:
            stamp = None
        with self.lock:
            if self.directory_stamp == stamp:
                return
            existing = {
                n: path for n, path in self.files.items() if path.parent != self.folder
            }
            for path in self.folder.glob("*.png"):
                try:
                    frame = int(path.stem)
                except ValueError:
                    continue
                # Keep any higher-resolution cue already known for this frame.
                existing.setdefault(frame, path)
            self.files = existing
            self.ordered = sorted(existing)
            if self.row.get("asset"):
                marker = read_json(self.folder / "terminal.json", {})
                self.terminal_frame = self._terminal_from(marker)
            self.directory_stamp = stamp

    def _terminal_from(self, marker):
        if not isinstance(marker, dict) or marker.get("reason") != MATCH_ENDED:
            return None
        last, request = marker.get("last_frame"), marker.get("first_unreachable_request")
        if (type(last) is int and type(request) is int and
                self.row["first_frame"] <= last < request <= self.row["last_frame"]):
            return last
        return None

    def record_terminal(self, state, requested):
        """Remember only the game's explicit end while seeking this authored timeline."""
        if (not self.row.get("asset") or state.get("ready") is not True or state.get("paused") is not True
                or state.get("seeking") is not False or state.get("preview") is not True
                or state.get("first") != self.row["first_frame"] or state.get("last") != self.row["last_frame"]):
            return False
        marker = dict(last_frame=state.get("frame"), first_unreachable_request=requested, reason=state.get("error"))
        last = self._terminal_from(marker)
        if last is None:
            return False
        with self.lock:
            self.folder.mkdir(parents=True, exist_ok=True)
            write_json(self.folder / "terminal.json", marker)
            self.terminal_frame = last
        return True

    def reachable(self, frames):
        with self.lock:
            last = self.terminal_frame
        return tuple(frames) if last is None else tuple(frame for frame in frames if frame <= last)

    def remember(self, frame, path):
        if path is None:
            return
        with self.lock:
            if frame not in self.files:
                insort(self.ordered, frame)
            self.files[frame] = Path(path)

    def frames(self):
        with self.lock:
            return tuple(self.ordered)

    def nearest(self, frame, max_distance=None):
        with self.lock:
            index = bisect_left(self.ordered, frame)
            candidates = self.ordered[max(0, index - 1):index + 1]
            if candidates:
                closest = min(candidates, key=lambda f: abs(f - frame))
                if max_distance is None or abs(closest - frame) <= max_distance:
                    return closest, self.files[closest]
        return None

    def cover(self, start, cue, end, *, first, last):
        batches = sample_ranges(start, cue, end, first=first, last=last)
        self.owner.request_scrub(self, tuple(self.reachable(batch) for batch in batches))
