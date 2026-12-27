"""Timing shared by the library preview and the first entry into practice."""

import math
import operator
from pathlib import Path

from engine_session import read_json, write_json


FPS = 60
DEFAULT_PREVIEW = {"lookback_seconds": 30.0, "cue_seconds": 6.0, "speed": 100}
PREVIEW_SPEEDS = (50, 100, 200, 400)


def input_window(settings, cue, end):
    """Active input boundaries. The displayed cue has already been simulated."""
    def limit(frame):
        return None if frame is None else min(end, max(cue + 1, frame))

    unlock = limit(settings.get("input_unlock"))
    force = limit(settings.get("force_at"))
    if unlock is not None and force is not None:
        force = max(unlock, force)
    return unlock, force


def clip_bounds(item, settings):
    """First and last source frames, the mark, and the clip start, takeover and end frames."""
    marker = int(item.get("marker", item.get("frame", 0)))
    first = int(item.get("first_frame", min(0, marker - 600)))
    last = max(first, int(item.get("last_frame", marker + 600)))

    def limit(offset):
        return max(first, min(last, marker + round(float(offset) * FPS)))

    return (first, last, marker, limit(-settings.get("lead_seconds", 6)),
            limit(settings.get("takeover_offset", -3)), limit(settings.get("end_offset", 3)))


def offset_time(frames):
    """Seconds from the mark, with the same minus sign as the timeline."""
    seconds = frames / FPS
    if abs(seconds) < 0.0001:
        return "0 s"
    return f"{seconds:+.2f}".rstrip("0").rstrip(".").replace("-", "−") + " s"


def frame_clock(item, frame):
    """Where a frame falls: match time in a full replay, otherwise seconds from the mark."""
    if item.get("kind") == "replay":
        return elapsed_time(frame - item["first_frame"], precise=True)
    return offset_time(frame - item.get("marker", 0))


def elapsed_time(frames, *, precise=False):
    seconds, remainder = divmod(max(0, int(frames)), 60)
    clock = f"{seconds // 60}:{seconds % 60:02}"
    return f"{clock}.{remainder * 100 // 60:02}" if precise else clock


def timing_preferences(lookback_seconds, cue_seconds, speed):
    lookback, cue = float(lookback_seconds), float(cue_seconds)
    if not (math.isfinite(lookback) and math.isfinite(cue) and 0 <= cue <= lookback):
        raise ValueError("Enter a start time between zero and the preload duration.")
    if speed not in PREVIEW_SPEEDS:
        raise ValueError("Choose a playback speed from the menu.")
    return {"lookback_seconds": lookback, "cue_seconds": cue, "speed": speed}


def clip_timing(lookback_seconds, cue_seconds, end_offset, speed):
    lookback, cue, end = map(float, (lookback_seconds, cue_seconds, end_offset))
    if not all(map(math.isfinite, (lookback, cue, end))) or lookback < 0:
        raise ValueError("Enter valid clip times and a nonnegative preload duration.")
    if end < -cue:
        raise ValueError("Enter an end time at or after the clip start.")
    if speed not in PREVIEW_SPEEDS:
        raise ValueError("Choose a playback speed from the menu.")
    return dict(lookback_seconds=lookback, cue_seconds=cue, end_offset=end, speed=speed)


def clip_offsets(row, start, end):
    """Convert inclusive raw source frames into the two stored marker offsets."""
    try:
        start, end = operator.index(start), operator.index(end)
    except TypeError as exc:
        raise ValueError("Choose whole replay frames for the clip.") from exc
    first, last = row["first_frame"], row["last_frame"]
    if not first <= start <= end <= last:
        raise ValueError("Choose a clip start and end inside the replay.")
    marker = min(last, max(first, row["marker"]))
    return {"lead_seconds": (marker - start) / 60, "end_offset": (end - marker) / 60}


def load_preview_preferences(data_root):
    saved = read_json(Path(data_root) / "preview" / "preferences.json", {})
    if not isinstance(saved, dict):
        return DEFAULT_PREVIEW.copy()
    values = {k: saved.get(k, default) for k, default in DEFAULT_PREVIEW.items()}
    try:
        return timing_preferences(**values)
    except (TypeError, ValueError, OverflowError):
        return DEFAULT_PREVIEW.copy()


def save_preview_preferences(data_root, values):
    path = Path(data_root) / "preview" / "preferences.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    write_json(path, timing_preferences(**values))


def preview_frames(row, prefs, end_offset=3.0):
    """Return (earliest prepared frame, playback cue, end), all inclusive."""
    first, last = int(row["first_frame"]), int(row["last_frame"])
    marker = min(last, max(first, int(row["marker"])))

    def point(offset):
        bounded = min((last - marker) / 60, max((first - marker) / 60, float(offset)))
        return marker + round(bounded * 60)

    end = point(end_offset)
    cue = min(end, point(-prefs["cue_seconds"]))
    # Keep the usual mark-centered warm window when the clip contains the
    # bookmark. A selection elsewhere needs its extra warm-up near that clip.
    anchor = min(end, max(cue, marker))
    lookback = min(float(prefs["lookback_seconds"]), (anchor - first) / 60)
    warm = min(cue, anchor - round(lookback * 60))
    return warm, cue, end
