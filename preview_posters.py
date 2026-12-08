"""Prepare exact native stills for library bookmarks without showing a game window."""

import argparse
from collections import OrderedDict
import hashlib
import json
import os
from operator import itemgetter
from pathlib import Path
import struct
import threading
import time
import uuid
import zlib

from embedded_game import game_view_size
from engine_session import Engine, read_json
from scrub_frames import MATCH_ENDED, ScrubFrames, sample_ranges
from session import TIMELINE_CACHE_VERSION


class _Interrupted(Exception):
    pass


class _NativeFrameError(RuntimeError):
    def __init__(self, state):
        super().__init__(state["error"])
        self.state = state


def _resize_photo(master, image, width, height):
    """Resize opaque game pixels to the exact surface geometry using bundled Tk."""
    import tkinter as tk

    source_width, source_height = image.width(), image.height()
    ppm = image.tk.call(str(image), "data", "-format", "ppm")
    pixels = memoryview(ppm)[len(ppm) - source_width * source_height * 3:]
    # Precompute horizontal samples once. itemgetter collects each complete
    # row in C so changing situations doesn't run a Python loop per pixel.
    columns = (3 * ((2 * x + 1) * source_width // (2 * width)) for x in range(width))
    sample = itemgetter(*(offset + channel for offset in columns for channel in range(3)))
    rows = [f"P6\n{width} {height}\n255\n".encode("ascii")]
    last_y = -1
    for y in range(height):
        source_y = (2 * y + 1) * source_height // (2 * height)
        if source_y != last_y:
            offset = source_y * source_width * 3
            row = bytes(sample(pixels[offset:offset + source_width * 3]))
            last_y = source_y
        rows.append(row)
    return tk.PhotoImage(master=master, data=b"".join(rows), format="ppm")


class PosterImages:
    """Keep recently displayed Tk photos and display sizes within a shared pixel budget."""

    def __init__(self, widget, budget=64 * 1024 * 1024):
        self.widget = widget
        self.budget = budget
        self.bytes = 0
        self.images = OrderedDict()

    def _get(self, key):
        if key in self.images:
            self.images.move_to_end(key)
            return self.images[key][0]

    def _remember(self, key, image):
        # Allow four bytes each for Tk's pixels and the native display surface.
        count = image.width() * image.height() * 8
        if count <= self.budget:
            while self.images and self.bytes + count > self.budget:
                _, (_, cost) = self.images.popitem(last=False)
                self.bytes -= cost
            self.images[key] = (image, count)
            self.bytes += count
        return image

    def load(self, path):
        if not path:
            return None
        key = (path, 1)
        existing = self._get(key)
        if existing is not None:
            return existing
        if not path.is_file():
            return None
        import tkinter as tk

        try:
            return self._remember(key, tk.PhotoImage(master=self.widget, file=str(path)))
        except (OSError, tk.TclError):
            return None

    def fit(self, path, image, size):
        view_width, view_height = game_view_size(*size)
        source_width, source_height = image.width(), image.height()
        # Native Melee fits the console framebuffer inside its 4:3 window.
        # GPU posters contain only the framebuffer; desktop captures already
        # include the renderer's black side gutters.
        width = max(1, min(view_width, (view_height * source_width + source_height // 2) // source_height))
        height = max(1, min(view_height, (view_width * source_height + source_width // 2) // source_width))
        if (width, height) == (source_width, source_height):
            return image
        key = (path or str(image), width, height)
        existing = self._get(key)
        if existing is not None:
            return existing
        return self._remember(key, _resize_photo(self.widget, image, width, height))

    def clear(self):
        self.images.clear()
        self.bytes = 0


def _fingerprint(path):
    try:
        st = path.stat()
        return (str(path), st.st_size, st.st_mtime_ns)
    except OSError:
        return (str(path), None, None)


def _write_png(ppm, destination):
    """Convert the native readback to a PNG with only Python's standard library."""
    with ppm.open("rb") as f:
        if f.readline() != b"P6\n":
            raise ValueError("Invalid native frame header")
        w, h = map(int, f.readline().split())
        if not (1 <= w <= 640 and 1 <= h <= 8192) or f.readline() != b"255\n":
            raise ValueError("Invalid native frame size")
        raw = f.read(w * h * 3 + 1)
    if len(raw) != w * h * 3:
        raise ValueError("Incomplete native frame")

    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data))
        )

    stride = w * 3
    rows = b"".join(b"\0" + raw[i : i + stride] for i in range(0, len(raw), stride))
    data = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows, 2))
        + chunk(b"IEND", b"")
    )
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_suffix("." + uuid.uuid4().hex + ".tmp")
    try:
        temporary.write_bytes(data)
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)


class PosterCache:
    def __init__(self, session, *, reserve_game=False):
        self.session = session
        self.root = Path(session.data) / "preview"
        self.build = None
        exe = Path(
            os.environ.get(
                "MELEE_LAB_ENGINE", Path(__file__).parent / "runtime/melee.exe"
            )
        )
        manifest = read_json(exe.parent / "training-build.json", {})
        if manifest and manifest.get("engine_sha256") and manifest.get("disc_sha256"):
            self.build = (manifest["engine_sha256"], manifest["disc_sha256"])
        else:
            disc = Path(
                os.environ.get("MELEE_LAB_DISC", exe.parent / "resources/game.iso")
            )
            self.build = (_fingerprint(exe), _fingerprint(disc))
        self.busy = reserve_game
        self.after = 0.0
        self.single_job = threading.Lock()
        self.closed = threading.Event()
        self.launch_lock = threading.Lock()
        self.engine = None
        self.scrub_sources = {}
        self.scrub_lock = threading.Lock()
        self.scrub_pending = None
        self.scrub_thread = None
        session.attach_poster_cache(self)

    def defer(self):
        self.after = time.monotonic() + 3

    def set_busy(self, value):
        if self.busy and not value:
            self.defer()
        self.busy = bool(value)

    def yield_to_game(self):
        self.set_busy(True)
        with self.launch_lock:
            if self.engine:
                self.engine.stop()
                self.engine = None

    def _source(self, row):
        if row.get("asset"):
            folder = self.session.data / "authored" / row["asset"]
            return tuple(
                _fingerprint(folder / name)
                for name in (
                    "timeline.bin",
                    "limits.bin",
                    "settings.bin",
                    "setup.json",
                    "processed.bin",
                    "prestate.bin",
                    "seeds.bin",
                    "stage-events.bin",
                    "spawn.bin",
                    "ucf.bin",
                    "game-info.bin",
                )
            )
        if row.get("path"):
            return _fingerprint(Path(row["path"]))
        return None

    def path_for(self, row, frame, settings):
        source = self._source(row)
        if source is None:
            return None
        # Identical moments in the same game share a texture even across bookmarks.
        token = json.dumps(
            (1, TIMELINE_CACHE_VERSION, self.build, source, bool(settings.get("resync", True)), int(frame))
        )
        return (
            self.root
            / "posters"
            / (hashlib.sha256(token.encode()).hexdigest() + ".png")
        )

    def scrub_frames(self, row, settings):
        source = self._source(row)
        if source is None:
            return None
        token = json.dumps((1, TIMELINE_CACHE_VERSION, self.build, source, bool(settings.get("resync", True))))
        key = hashlib.sha256(token.encode()).hexdigest()
        with self.scrub_lock:
            if key not in self.scrub_sources:
                self.scrub_sources[key] = ScrubFrames(self, self.root / "scrub-frames" / key, row, settings)
            frames = self.scrub_sources[key]
        frames.refresh()
        return frames

    def request_scrub(self, source, batches):
        if os.name != "nt" or self.closed.is_set():
            return
        with self.scrub_lock:
            if self.scrub_pending and self.scrub_pending[:2] == (source, batches):
                return
            if self.scrub_pending:
                self.scrub_pending[2].set()
            self.scrub_pending = (source, batches, threading.Event())
            if self.scrub_thread is None:
                self.scrub_thread = threading.Thread(target=self._selected_scrub, daemon=True)
                self.scrub_thread.start()

    def _selected_scrub(self):
        while True:
            with self.scrub_lock:
                job = self.scrub_pending
                if job is None or self.closed.is_set():
                    self.scrub_thread = None
                    return
            source, batches, cancel = job
            try:
                self._fill_scrub_source(source, batches, cancel, foreground=True)
            except (OSError, RuntimeError, TimeoutError, ValueError):
                # The foreground engine still serves exact interactive seeks.
                pass
            with self.scrub_lock:
                if self.scrub_pending is job:
                    self.scrub_pending = None

    def _groups(self, rows):
        groups = {}
        for row in rows:
            source = self._source(row)
            if source is None:
                continue
            settings = self.session.settings_for(row)
            cue = self.session.preview_range(row)[1]
            resume = self.session.workspace.get(row, "preview")
            targets = {cue}
            if "frame" in resume:
                try:
                    targets.add(max(row["first_frame"], min(row["last_frame"], int(resume["frame"]))))
                except (TypeError, ValueError, OverflowError):
                    pass
            if row.get("asset"):
                targets = self.scrub_frames(row, settings).reachable(targets)
            for frame in targets:
                group = groups.setdefault((source, bool(settings.get("resync", True))), {})
                output = self.path_for(row, frame, settings)
                group[frame] = (row, settings, output)
        return list(groups.values())

    def _idle(self):
        return (
            not self.closed.is_set()
            and not self.busy
            and not self.session.engine.running()
            and time.monotonic() >= self.after
        )

    def _available_worker(self, foreground=False):
        return self._idle() and (foreground or self.scrub_pending is None)

    def _wait(self, engine, cancel, ready, timeout, *, foreground=False):
        until = time.monotonic() + timeout
        while not cancel.wait(0.04):
            if not self._available_worker(foreground):
                raise _Interrupted
            if not engine.running():
                raise RuntimeError("Poster renderer exited")
            status = engine.poll()
            if status.get("error"):
                raise _NativeFrameError(status)
            if ready(status):
                return
            if time.monotonic() >= until:
                raise TimeoutError("Timed out preparing a native preview frame")
        raise _Interrupted

    def _render(self, targets, cancel):
        targets = [(f, *v) for f, v in sorted(targets.items()) if not v[2].is_file()]
        if not targets:
            return
        frame, row, settings, _ = targets[0]
        source = self.scrub_frames(row, settings) if row.get("asset") else None
        directory, setup = self.session.prepare(row)
        setup = dict(setup, adapter=False, audit=True, embedded=True, poster_job=True)
        data = self.root / "poster-worker"
        data.mkdir(parents=True, exist_ok=True)
        engine = Engine(data)
        try:
            with self.launch_lock:
                if cancel.is_set() or not self._idle():
                    raise _Interrupted
                self.engine = engine
                engine.launch(
                    row["id"],
                    directory,
                    data / "empty-slots",
                    setup,
                    row["port"],
                    frame,
                    setup["last_frame"],
                    settings.get("resync", True),
                )
            ack = engine.command("disarm")
            for i, (frame, row, settings, destination) in enumerate(targets):
                if i:
                    ack = engine.command("seek", frame)
                self._wait(
                    engine,
                    cancel,
                    lambda s: (
                        s.get("ready")
                        and s.get("paused")
                        and not s.get("seeking")
                        and s.get("ack", -1) >= ack
                        and s.get("frame") == frame
                    ),
                    90,
                )
                request = engine.directory / "poster.new"
                request.write_text(str(frame), encoding="ascii")
                request.replace(engine.directory / "poster.request")
                ppm = engine.directory / f"poster-{frame}.ppm"
                self._wait(engine, cancel, lambda _: ppm.is_file(), 60)
                if self.path_for(row, frame, settings) == destination:
                    _write_png(ppm, destination)
                ppm.unlink(missing_ok=True)
        except _NativeFrameError as exc:
            if not source or not source.record_terminal(exc.state, frame):
                raise
        finally:
            with self.launch_lock:
                engine.stop()
                if self.engine is engine:
                    self.engine = None

    def _render_scrub(self, source, batches, cancel, foreground):
        row, settings = source.row, source.settings
        directory, setup = self.session.prepare(row)
        if self.scrub_frames(row, settings) is not source:
            raise ValueError("The replay changed while scrub frames were being prepared.")
        setup = dict(setup, adapter=False, audit=True, embedded=True, poster_job=True, scrub_worker=True)
        data = self.root / "poster-worker"
        data.mkdir(parents=True, exist_ok=True)
        engine = Engine(data)
        frame = next(batch[0] for batch in batches if batch)
        try:
            with self.launch_lock:
                if cancel.is_set() or not self._available_worker(foreground):
                    raise _Interrupted
                self.engine = engine
                engine.launch(row["id"], directory, data / "empty-slots", setup, row["port"],
                              frame, setup["last_frame"], settings.get("resync", True))
            ack = engine.command("disarm")
            self._wait(engine, cancel, lambda state: state.get("ready") and state.get("paused")
                       and not state.get("seeking") and state.get("ack", -1) >= ack, 90, foreground=foreground)
            if "filmstrip" not in engine.poll():
                raise RuntimeError("This native build does not support scrub-frame export.")
            for batch in batches:
                source.refresh()
                known = set(source.frames())
                batch = tuple(frame for frame in source.reachable(batch) if frame not in known)
                if batch and self._scrub_batch(engine, source, batch, cancel, foreground):
                    return True
        except _NativeFrameError as exc:
            # The launch cue itself can already be beyond the end. Subsequent
            # priority batches may still contain reachable earlier frames.
            if source.record_terminal(exc.state, frame):
                return True
            raise
        finally:
            with self.launch_lock:
                engine.stop()
                if self.engine is engine:
                    self.engine = None

    def _scrub_batch(self, engine, source, batch, cancel, foreground):
        manifest = engine.directory / "scrub-frames.new"
        manifest.write_text("".join(f"{frame}\n" for frame in batch), encoding="ascii")
        manifest.replace(engine.directory / "scrub-frames.txt")
        ack = engine.command("filmstrip")
        pending = iter(batch)
        frame = next(pending)
        deadline = time.monotonic() + 90
        while not cancel.is_set() and self._available_worker(foreground):
            if not engine.running():
                raise RuntimeError("Scrub-frame renderer exited")
            state = engine.poll()
            if state.get("error") and state["error"] != MATCH_ENDED:
                raise RuntimeError(state["error"])
            locked = False
            while frame is not None:
                ppm = engine.directory / f"scrub-{frame}.ppm"
                if not ppm.is_file():
                    break
                destination = source.folder / f"{frame}.png"
                try:
                    _write_png(ppm, destination)
                except PermissionError:
                    # Windows can briefly deny access immediately after the
                    # GPU worker publishes a file. Keep this batch in flight.
                    locked = True
                    break
                source.remember(frame, destination)
                try:
                    ppm.unlink(missing_ok=True)
                except PermissionError:
                    # The PNG is complete. Session pruning cleans any leftover readbacks.
                    pass
                deadline = time.monotonic() + 90
                frame = next(pending, None)
                if cancel.is_set() or not self._available_worker(foreground):
                    raise _Interrupted
            if state.get("error") and not locked:
                # A poll can see the terminal outcome together with several
                # valid PPMs. Commit those first, then verify the pending seek.
                if state.get("ack", -1) >= ack and source.record_terminal(state, frame):
                    return True
                raise RuntimeError(state["error"])
            if frame is None and state.get("ack", -1) >= ack and not state.get("filmstrip", True):
                return
            if time.monotonic() >= deadline:
                raise TimeoutError(f"Native scrub-frame export stalled at frame {frame}")
            cancel.wait(0.025)
        raise _Interrupted

    def _fill_scrub_source(self, source, batches, cancel, *, foreground):
        source.refresh()
        while not cancel.is_set() and not self.closed.is_set():
            known = set(source.frames())
            if all(known.issuperset(source.reachable(batch)) for batch in batches):
                return
            if not self._available_worker(foreground) or not self.single_job.acquire(timeout=0.1):
                cancel.wait(0.1)
                continue
            try:
                # Another app or a deployment worker may have completed the
                # replay while this request was waiting for the renderer.
                source.refresh()
                known = set(source.frames())
                missing = [tuple(f for f in source.reachable(batch) if f not in known) for batch in batches]
                if any(missing) and self._render_scrub(source, missing, cancel, foreground):
                    continue
                return
            except _Interrupted:
                continue
            finally:
                self.single_job.release()

    def fill_scrub(self, rows, cancel, *, progress=None):
        """Group overlapping bookmarks by source and build all three sample densities."""
        groups = {}
        for row in rows:
            source = self.scrub_frames(row, self.session.settings_for(row))
            if source is None:
                continue
            phases = groups.setdefault(source, [set(), set(), set()])
            batches = sample_ranges(*self.session.preview_range(row),
                                    first=row["first_frame"], last=row["last_frame"])
            for phase, batch in zip(phases, batches):
                phase.update(batch)
        expected = total = 0
        for index, (source, phases) in enumerate(groups.items(), 1):
            if cancel.is_set() or self.closed.is_set():
                break
            coarse, dense, broad = phases
            batches = [sorted(coarse), sorted(dense - coarse), sorted(broad - dense - coarse)]
            error = None
            try:
                self._fill_scrub_source(source, batches, cancel, foreground=False)
            except (OSError, ValueError, RuntimeError, TimeoutError) as exc:
                error = str(exc)
            targets = set(source.reachable(coarse | dense | broad))
            expected += len(targets)
            total += len(targets.intersection(source.frames()))
            if progress:
                progress(index, len(groups), error)
        return total, expected

    def close(self):
        self.closed.set()
        # A rescan can replace the importer thread while the previous generation
        # owns this child. Wait for that specific child even on interpreter exit.
        with self.launch_lock:
            if self.engine:
                self.engine.stop()
                self.engine = None

    def fill(self, rows, cancel, *, progress=None):
        """Use at most one hidden process, serving all missing frames of its source in order."""
        groups = self._groups(rows)
        for i, targets in enumerate(groups):
            while any(not dest.is_file() for _, _, dest in targets.values()):
                if cancel.is_set() or self.closed.is_set():
                    return
                if not self._available_worker() or not self.single_job.acquire(timeout=0.1):
                    cancel.wait(0.1)
                    continue
                try:
                    self._render(targets, cancel)
                except _Interrupted:
                    continue
                except (TimeoutError, RuntimeError, OSError, ValueError) as exc:
                    if progress:
                        progress(i, len(groups), str(exc))
                finally:
                    self.single_job.release()
                break
            if progress:
                progress(i + 1, len(groups), None)


def main():
    from replay_sources import configured_folders, load_library
    from session import LabSession

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, help="Training Lab data directory")
    parser.add_argument("--first", type=int, help="Limit to the first N bookmarks")
    parser.add_argument("--scrub", action="store_true", help="Prepare native scrub frames across the selected replays")
    args = parser.parse_args()
    session = LabSession(args.data, scan=False)
    session.accept_scan(
        load_library(
            session.db, configured_folders(session.settings), session.settings["connect_code"], session.settings["bookmark_sequence"]
        )
    )
    cache = PosterCache(session)
    rows = [r for r in session.all_rows().values() if r.get("path") or r.get("asset")]
    if args.first:
        rows = rows[: args.first]
    cache.fill(
        rows,
        threading.Event(),
        progress=lambda i, n, e: print(f"{i}/{n}" + (f" {e}" if e else ""), flush=True),
    )
    groups = cache._groups(rows)
    outputs = {dest for group in groups for _, _, dest in group.values()}
    complete = sum(p.is_file() for p in outputs)
    print(
        json.dumps(dict(rows=len(rows), frames=len(outputs), cached=complete)),
        flush=True,
    )
    missing = len(outputs) - complete
    if args.scrub:
        ready, required = cache.fill_scrub(
            rows, threading.Event(),
            progress=lambda i, n, e: print(f"Scrub {i}/{n}" + (f" {e}" if e else ""), flush=True),
        )
        print(json.dumps(dict(scrub_frames=required, cached=ready)), flush=True)
        missing += required - ready
    session.close()
    return int(missing != 0)


if __name__ == "__main__":
    raise SystemExit(main())
