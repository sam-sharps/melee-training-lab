"""Display the embedded native game and cached replay frames in the situation library."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import time
import tkinter as tk
from tkinter import ttk

from clip_timeline import ClipTimeline
from embedded_game import NativeViewport, game_view_size
from engine_session import Engine, native_display_supported
from preview_posters import PosterCache, PosterImages, _write_png
from preview_worker import PreparedPreview, PreviewWorker
from preview_settings import DEFAULT_PREVIEW, PREVIEW_SPEEDS, preview_frames


class SituationPlayer(ttk.Frame):
    """The foreground game owns playback. Cached native frames cover selection and scrubbing."""

    def __init__(self, parent, session, canvas_factory):
        super().__init__(parent)
        self.session = session
        self.columnconfigure(0, weight=1)
        self.rowconfigure(0, weight=1)
        self.canvas = canvas_factory(self, background="#182b36", highlightthickness=0,
                                     width=320, height=210, takefocus=False)
        self.canvas.grid(row=0, column=0, sticky="nsew")
        self.posters = PosterCache(session, reserve_game=True)
        self.images = PosterImages(self.canvas)
        self.key = self.source = self.cue_file = self.still = self.scaled = None
        self.target = None
        self.source_picture = False
        self.canvas.bind("<Configure>", lambda _: self.draw(), add="+")

    def select(self, row, settings):
        low, cue, end = preview_frames(row, dict(lookback_seconds=settings.get("lookback_seconds", 30),
                                                cue_seconds=settings.get("lead_seconds", 6)),
                                       settings.get("end_offset", 3))
        key = (row["id"], row.get("asset"), row.get("path"), low, cue, end, settings.get("resync"))
        if key == self.key:
            return
        if self.key and self.key[0] == key[0] and self.key[1] != key[1]:
            # Saving changes keeps the library row and replaces its recording.
            self.reset_picture()
        self.key = key
        self.cue = cue
        self.cue_file = self.posters.path_for(row, cue, settings)
        self.source = self.posters.scrub_frames(row, settings)
        if self.source:
            self.source.cover(low, cue, end, first=row["first_frame"], last=row["last_frame"])

    def picture(self, target, *, original, conceal=True):
        """Only draw a source thumbnail for a pristine attempt of that exact source."""
        if not original and self.source_picture:
            self.reset_picture()
        self.target = target
        if original:
            candidates = []
            if self.source:
                near = self.source.nearest(target)
                if near:
                    candidates.append(near)
            if self.cue_file:
                candidates.append((self.cue, self.cue_file))
            for frame, path in sorted(candidates, key=lambda pair: abs(pair[0]-target)):
                # A distant clip-start poster looks like a spontaneous retry.
                # Hold the last displayed position until a nearby image arrives.
                if abs(frame - target) > 15:
                    break
                image = self.images.load(path)
                if image is not None:
                    self.source_picture = True
                    self.still = (frame, path, image)
                    break
        if self.still:
            if conceal:
                self.canvas.conceal()
            self.draw()
            return self.still[0]
        return None

    def hold_native(self, frame):
        """Retain the actual displayed frame for a branch with no matching cached photos."""
        surface = self.canvas
        if surface.visible and surface.current:
            data = surface.current.still()
            if data:
                image = tk.PhotoImage(master=surface, data=data, format="ppm")
                self.source_picture = False
                self.still = frame, image.name, image

    def draw(self):
        if self.still is None or self.target is None or self.canvas.visible:
            return
        c = self.canvas
        size = c.winfo_width(), c.winfo_height()
        if min(size) <= 1:
            return
        _, path, image = self.still
        self.scaled = self.images.fit(path, image, size)
        c.delete("message")
        width, height = game_view_size(*size)
        left, top = (size[0]-width)//2, (size[1]-height)//2
        if c.find_withtag("preview-picture"):
            c.coords("preview-gutters", left, top, left+width, top+height)
            c.coords("preview-picture", size[0]//2, size[1]//2)
            c.itemconfigure("preview-picture", image=self.scaled)
        else:
            c.create_rectangle(left, top, left+width, top+height, fill="black",
                               outline="", tags="preview-gutters")
            c.create_image(size[0]//2, size[1]//2, image=self.scaled, tags="preview-picture")

    def reset_picture(self):
        self.source_picture = False
        self.still = self.target = self.scaled = None
        self.canvas.delete("preview-gutters", "preview-picture")

    def forget_situation(self, identity):
        if self.key and self.key[0] == identity:
            self.reset_picture()
            self.key = self.source = self.cue_file = None

    def close(self):
        self.posters.close()
        self.images.clear()


@dataclass
class ParkedPreview:
    key: tuple
    engine: Engine
    viewport: NativeViewport
    source: tuple
    drag_readback: tuple[int, int, float] | None = None


class ReplayPreview(ttk.Frame):
    def __init__(self, parent, session, canvas_factory=tk.Canvas):
        super().__init__(parent)
        self.session = session
        self.item = None
        self.active = True
        self.interaction = 0
        # A fresh visit starts at the cue. Keep explicit playback and scrub
        # positions when moving among situations within this open library.
        self.used_sources = {}
        self.key = None
        self.previous = self.leaving = None
        self.settings = {}
        self.preferences = dict(DEFAULT_PREVIEW, end_offset=3)
        self.start = self.cue = self.end = self.frame = 0
        self.drag_frame = self.drag_origin = 0
        self.trimmed = False
        self.preload_target = None
        self.preload_ack = 0
        self.engine = None
        self.viewport = None
        self.surface_ready = False
        self.input_state = {}
        self.stepping_frame = False
        self.first_readback = None
        self.loading = self.playing = self.closed = self.dragging = False
        self.loaded = self.resumed_playing = self.presented = False
        self.awaiting_play = False
        self.prewarming = False
        self.warm_job = None
        self.selection_time = None
        self.auto_delay = 150
        self.drag_job = None
        self.posters = PosterCache(session)
        self.worker = PreviewWorker()
        self.source = None
        self.poster_image = self.poster_scaled = None
        self.poster_size = self.poster_frame = None
        self.poster_retry_at = 0.0
        self.scrub_frames = None
        self.scrub_still = None
        self.canvas_frame = None
        self.last_motion = 0.0
        self.drag_readback = None
        self.poster_file = None
        self.job = None
        self.intent_frame = None
        self.intent_ack = 0
        self.seek_target = None
        self.seek_ack = 0
        self.seek_retry = 0.0
        self.seek_until = 0.0
        self.error = ""
        self.columnconfigure(0, weight=1)
        self.rowconfigure(0, weight=1)
        self.canvas = canvas_factory(self, background="#182b36", highlightthickness=0, height=210,
                                     width=320, takefocus=False)
        self.images = PosterImages(self.canvas)
        self.neighbor_job = None
        self.canvas.grid(row=0, column=0, sticky="nsew")
        self.canvas.bind("<Configure>", self._layout, add="+")
        self.canvas.bind("<Button-1>", lambda _: self.toggle() if self.active else None)
        controls = self.controls = ttk.Frame(self, padding=(0, 4, 0, 0))
        controls.grid(row=1, column=0, sticky="ew")
        controls.columnconfigure(0, weight=1)
        self.scale = ClipTimeline(controls, on_scrub=self._scrub, on_trim=self._trim)
        self.scale.grid(row=0, column=0, sticky="ew")
        bar = ttk.Frame(controls)
        bar.grid(row=1, column=0, sticky="ew", pady=(3, 0))
        bar.columnconfigure(3, weight=1)
        self.button = ttk.Button(bar, text="Play clip", command=self.toggle, width=10)
        self.button.grid(row=0, column=0)
        self.cue_button = ttk.Button(bar, text="Go to start", command=self.restart)
        self.cue_button.grid(row=0, column=1, padx=(4, 0))
        self.speed_button = ttk.Menubutton(bar, direction="above", width=4)
        self.speed_button.grid(row=0, column=2, padx=(4, 0))
        self.start_button = ttk.Button(bar, text="Set start here",
                                       command=lambda: self._trim("start", self.frame, "commit"))
        self.start_button.grid(row=0, column=4)
        self.end_button = ttk.Button(bar, text="Set end here",
                                     command=lambda: self._trim("end", self.frame, "commit"))
        self.end_button.grid(row=0, column=5, padx=(4, 0))
        speeds = tk.Menu(self.speed_button, tearoff=False)
        self.speed_button.configure(menu=speeds)
        self.speed_choice = tk.IntVar(self)
        for rate in PREVIEW_SPEEDS:
            speeds.add_radiobutton(label=f"{rate / 100:g}×", variable=self.speed_choice,
                                   value=rate, command=lambda n=rate: self.set_speed(n))
        self._draw_preferences()
        self._draw()
        self.job = self.after(60, self._tick)

    def _draw_preferences(self):
        speed = self.preferences["speed"]
        self.speed_choice.set(speed)
        self.speed_button.configure(text=f"{speed / 100:g}×")

    def cue_for(self, row):
        if not row.get("path") and not row.get("asset"):
            return -1
        return self.session.preview_range(row)[1]

    def restart(self):
        self.seek(self.cue)
        return "break"

    def set_speed(self, speed):
        if not self._available():
            return
        self.preferences = self.session.set_timing(self.item, speed=speed)
        self._draw_preferences()
        if self.engine:
            self.engine.command("speed", speed)

    def set_timing(self, lookback, cue, end_offset=None):
        if not self._available():
            return
        self.preferences = self.session.set_timing(
            self.item, lookback_seconds=lookback, cue_seconds=cue, end_offset=end_offset)
        self._apply_range(self.session.preview_range(self.item)[1])

    def _apply_range(self, show_frame):
        start, cue, end = self.session.preview_range(self.item)
        changed = (start, cue, end) != (self.start, self.cue, self.end)
        rebuild = (start, end) != (self.start, self.end)
        self.start, self.cue, self.end = start, cue, end
        self._cover_range()
        self.key = (*self.key[:2], start, end, self.key[-1])
        self._set_timeline()
        if changed:
            if self.loading and not self.engine:
                self.worker.cancel()
                self.loading = False
            if self.engine:
                state = self.engine.poll()
                covered = (self.preload_target is None and state.get("loaded_from", start + 1) <= start
                           and state.get("loaded_through", end - 1) >= end)
                if rebuild and not covered:
                    self._rebuild_preload()
                elif rebuild:
                    self.intent_ack = self.engine.command_batch([
                        ("cue", cue), ("anchor", end), ("end", end)])
                else:
                    self.preload_ack = self.engine.command("cue", cue)
        self.seek(show_frame)

    def _set_timeline(self):
        if self._available():
            self.scale.set_range(self.item["first_frame"], self.item["last_frame"], self.item["marker"],
                                 self.cue, self.end, preload_start=self.start)
        else:
            self.scale.clear()

    def _source_files(self, row):
        if row.get("asset"):
            directory = Path(self.session.data) / "authored" / row["asset"]
            paths = tuple(directory.glob("*.bin")) + (directory / "setup.json",)
        elif row.get("path"):
            paths = (Path(row["path"]),)
        else:
            paths = ()
        files = []
        for path in sorted(paths):
            try:
                stat = path.stat()
                files.append((str(path), stat.st_size, stat.st_mtime_ns))
            except OSError:
                files.append((str(path), None, None))
        return tuple(files)

    def _source_key(self, row, bounds, settings):
        return (row.get("id"), self._source_files(row), bounds[0], bounds[2], settings.get("resync", True))

    def resume_for(self, row):
        identity = row.get("id")
        if identity not in self.used_sources or self.used_sources[identity] != self._source_files(row):
            return {}
        return self.session.workspace.get(row, "preview")

    def select(self, item, settings, resume=None, *, activate=False):
        item = item or {}
        preferences = self.session.timing_for(item) if item.get("id") else dict(DEFAULT_PREVIEW, end_offset=3)
        bounds = preview_frames(item, preferences, preferences["end_offset"]) if item.get("id") else (0, 0, 0)
        key = self._source_key(item, bounds, settings)
        if (key == self.key and preferences == self.preferences
                and self.leaving is None and (self.engine or self.loading)):
            return
        self.scale.cancel_drag()
        self.preferences = preferences
        self._draw_preferences()

        now = time.monotonic()
        self.auto_delay = 450 if self.selection_time is not None and now - self.selection_time < 0.5 else 150
        self.selection_time = now
        self.posters.defer()
        # On a quick A→B→A switch, take A out of the cache before replacing it
        # with B. The source file identity also invalidates corrected replays.
        leaving = self.leaving or self._park()
        self.leaving = None
        self.stop()
        warm = None
        if self.previous and self.previous.key == key:
            warm, self.previous = self.previous, None
        if leaving:
            if leaving.key == key:
                if warm:
                    self.worker.retire(warm.engine)
                warm = leaving
            else:
                self._replace_previous(leaving)
        if self.previous and self.previous.key[0] == item.get("id"):
            self._replace_previous(None)
        elif (not leaving and self.previous and self.key
              and self.previous.key[0] != self.key[0] and self.key[0] != key[0]):
            # Discard A on A→B→C even if B had no playable recording to park.
            self._replace_previous(None)
        if warm and not warm.engine.running():
            self.worker.retire(warm.engine)
            warm = None

        self.source = warm.source if warm else None
        self.item, self.key = item, key
        self.scrub_still = None
        self.poster_image = self.poster_scaled = self.poster_size = self.poster_frame = None
        self.scrub_frames = self.posters.scrub_frames(item, settings) if self._available() else None
        if self._available():
            self.controls.grid()
            self.canvas.configure(cursor="hand2")
        else:
            self.controls.grid_remove()
            self.canvas.configure(cursor="")
        self.settings = dict(settings)
        self.start, self.cue, self.end = bounds
        self._cover_range()
        self.frame = self.cue
        self.trimmed = False
        self.loaded = self.resumed_playing = False
        self._set_timeline()
        if warm:
            self._restore(resume, False)
            self.engine, self.viewport = warm.engine, warm.viewport
            self.drag_readback = warm.drag_readback
            self.surface_ready = True
            self.prewarming = not (activate and self.loaded)
            self.playing = not self.prewarming and self.resumed_playing
            state = self.engine.poll()
            commands = [("park", 0)]
            if state.get("anchor") != self.end:
                commands.append(("anchor", self.end))
            if state.get("cue") != self.cue:
                commands.append(("cue", self.cue))
            if state.get("speed") != self.preferences["speed"]:
                commands.append(("speed", self.preferences["speed"]))
            self.intent_ack = self.engine.command_batch(commands)
            self.deadline = time.monotonic() + 8
            if not self.viewport.attach():
                self.stop()
                self._restore(resume, activate)
                self.prewarm()
            elif self.frame == state.get("frame") and state.get("paused") and not state.get("seeking"):
                self.seek_target, self.seek_ack = self.frame, self.intent_ack
            else:
                self._send_position()
        else:
            self._restore(resume, activate)
        self._select_poster()
        if self.poster_image is None and self.scrub_frames and self.scrub_frames.nearest(self.frame, max_distance=0):
            self._choose_still(self.frame)
        self._draw()

    def _cover_range(self):
        if self.scrub_frames:
            self.scrub_frames.cover(self.start, self.cue, self.end, first=self.item["first_frame"],
                                    last=self.item["last_frame"])

    def _replace_previous(self, entry):
        if self.previous:
            self.worker.retire(self.previous.engine)
        self.previous = entry

    def _park(self):
        if (not self.surface_ready or not self.engine or not self.engine.running() or not self.viewport
                or not self.viewport.handle or self.preload_target is not None
                or self.seek_target is not None):
            return None
        state = self.engine.poll()
        if (not state.get("ready") or state.get("seeking") or state.get("error")
                or state.get("loaded_from", self.start + 1) > self.start
                or state.get("loaded_through", self.end - 1) < self.end):
            return None
        self._conceal()
        # The preview canvas lives for the entire desk session. Keeping one
        # hidden parked child avoids cross-process SetParent on both clicks.
        try:
            self.engine.command("park", 1)
        except (OSError, ValueError):
            return None
        # A just-committed drag may have superseded an asynchronous GPU copy.
        # It still belongs to this process and must be drained on reuse before
        # another request for the same numerical frame can be published.
        parked = ParkedPreview(self.key, self.engine, self.viewport, self.source, self.drag_readback)
        self.engine = self.viewport = None
        return parked

    def _select_poster(self):
        if not self._available():
            self.poster_file = None
            return
        path = self.posters.path_for(self.item, self.frame, self.settings)
        if self.poster_image is None or (path and path.is_file()):
            self.poster_file = path
            self._read_poster()

    def _bounded(self, frame):
        return min(self.item["last_frame"], max(self.item["first_frame"], int(frame)))

    def _position(self, frame):
        self.frame = self._bounded(frame)

    def _restore(self, record, activate):
        if not record or not self._available():
            return
        try:
            self._position(record["frame"])
        except (KeyError, TypeError, ValueError, OverflowError):
            return
        self.loaded = bool(record.get("loaded", False))
        self.resumed_playing = bool(record.get("playing", False))
        self.trimmed = bool(record.get("trimmed", False))
        if self.loaded and activate:
            self.playing = self.resumed_playing
            self.intent_frame = self.frame
            self.warm_job = self.after(self.auto_delay, self._start)
        self._draw()

    def position(self):
        """Return the displayed (or requested) position without changing playback."""
        live = (self.engine or self.loading) and not self.prewarming
        position = {"frame": self.frame, "playing": self.playing if live else self.resumed_playing,
                    "loaded": self.loaded}
        if self.trimmed:
            position["trimmed"] = True
        return position

    def checkpoint(self):
        """Save the last displayed or requested frame, even while the game is busy."""
        record = self.position()
        self.playing = False
        self._draw()
        return record

    def suspend(self, *, switching=False):
        self.scale.cancel_drag()
        record = self.checkpoint()
        if self._available():
            if record["loaded"]:
                self.used_sources[self.item["id"]] = self.key[1]
            else:
                self.used_sources.pop(self.item["id"], None)
        parked = self.leaving or self._park()
        self.leaving = None
        self.stop()
        if switching:
            # The incoming row is resolved by the library worker asynchronously.
            self.leaving = parked
        elif parked:
            self._replace_previous(parked)
        self.resumed_playing = record["playing"]
        return record

    def take_for_practice(self):
        """Give the practice worker a settled game. Its HWND stays on this canvas."""
        if (not self.surface_ready or not self.engine or not self.engine.running()
                or not self.viewport or not self.viewport.renderer or self.source is None
                or self.seek_target is not None or self.preload_target is not None or self.dragging):
            return None
        state = self.engine.poll()
        # Pending Play, Pause and speed commands precede promotion in this
        # engine's FIFO. They don't invalidate its already-presented position.
        if (not state.get("promotable") or not state.get("ready") or state.get("seeking")
                or state.get("error")):
            return None
        self.frame = self._bounded(state["frame"])
        record = self.position()
        if record["loaded"]:
            self.used_sources[self.item["id"]] = self.key[1]
        entry = ParkedPreview(self.key, self.engine, self.viewport, self.source)
        self.posters.set_busy(True)
        self.engine = self.viewport = None
        self.active = False
        self.stop()
        self.resumed_playing = record["playing"]
        return entry, record

    def _read_poster(self):
        self.poster_image = self.images.load(self.poster_file)
        if self.poster_image is not None:
            self.poster_frame = self.frame
            if self.scrub_frames:
                self.scrub_frames.remember(self.frame, self.poster_file)
        self.poster_scaled = self.poster_size = None

    def warm_neighbors(self, rows):
        if self.neighbor_job is not None:
            self.after_cancel(self.neighbor_job)
            self.neighbor_job = None
        self.neighbors = iter(rows)
        if rows and not self.closed:
            self.neighbor_job = self.after(275, self._warm_neighbor)

    def _warm_neighbor(self):
        self.neighbor_job = None
        if self.closed or not self.winfo_ismapped() or self.session.engine.running():
            return
        waiting = self.loading or self.seek_target is not None
        if self.dragging or self.playing or (waiting and not self.prewarming):
            self.neighbor_job = self.after(300, self._warm_neighbor)
            return
        row = next(self.neighbors, None)
        if row is None:
            return
        if row.get("path") or row.get("asset"):
            cue = self.cue_for(row)
            resume = self.resume_for(row)
            try:
                frame = max(row["first_frame"], min(row["last_frame"], int(resume.get("frame", cue))))
            except (TypeError, ValueError, OverflowError):
                frame = cue
            path = self.posters.path_for(row, frame, self.session.settings_for(row))
            image = self.images.load(path)
            if image is not None:
                self.images.fit(path, image, (self.canvas.winfo_width(), self.canvas.winfo_height()))
        # Yield to controls and paints between individual image decodes.
        self.neighbor_job = self.after(100, self._warm_neighbor)

    def _save_poster(self):
        """Only the exact paused native frame can become this sequence's thumbnail."""
        if not self.viewport or not self.viewport.visible() or not self.poster_file:
            return False
        if self.poster_image is not None and self.poster_frame == self.frame:
            return True
        state = self.engine.poll() if self.engine else {}
        if (not state.get("ready") or state.get("seeking") or not state.get("paused")
                or state.get("frame") != self.frame):
            return False
        pixels = self.viewport.still()
        if not pixels:
            return False
        try:
            frame = tk.PhotoImage(master=self.canvas, data=pixels, format="ppm")
        except tk.TclError:
            return False
        self.poster_image = frame
        self.poster_frame = self.frame
        self.poster_scaled = self.poster_size = None
        poster_file = self.posters.path_for(self.item, self.frame, self.settings)
        self.poster_file = poster_file
        if poster_file is not None and not poster_file.exists():
            try:
                poster_file.parent.mkdir(exist_ok=True, parents=True)
                temp = poster_file.with_suffix(".desk.tmp.png")
                frame.write(str(temp), format="png")
                temp.replace(poster_file)
            except (OSError, tk.TclError):
                pass
        return True

    def _available(self):
        return bool(self.item and (self.item.get("path") or self.item.get("asset")))

    def _layout(self, _event=None):
        if not self.active:
            return
        if self.viewport and self.viewport.handle:
            self.viewport.fit(self.canvas.winfo_width(), self.canvas.winfo_height())
        if not self.presented:
            self._poster()

    def _conceal(self):
        # Paint the backing canvas first. The SDL child may disappear on its
        # own as soon as it receives the seek; its old pixels cannot back Tk.
        self.presented = False
        self._poster()
        if self.viewport and self.viewport.handle:
            self.viewport.hide(wait=False)

    def _reveal(self):
        if self.surface_ready and not self.presented and self.viewport and self.viewport.handle:
            self.viewport.fit(self.canvas.winfo_width(), self.canvas.winfo_height())
            self.viewport.show()
            self.presented = True
            # Give the embedded window a paint after a covered restore before reading pixels.
            self.poster_retry_at = time.monotonic() + 0.08

    def _nearest_image(self, target):
        best = self.scrub_still
        if self.poster_image is not None and (best is None or
                abs(self.poster_frame - target) <= abs(best[0] - target)):
            best = (self.poster_frame, self.poster_file, self.poster_image)
        return best

    def _choose_still(self, target):
        """Keep a valid source image even when the closest cached file is missing."""
        best = self._nearest_image(target)
        found = self.scrub_frames.nearest(target) if self.scrub_frames else None
        if found and (best is None or abs(found[0] - target) < abs(best[0] - target)):
            frame, path = found
            image = self.images.load(path)
            if image is not None:
                best = self.scrub_still = (frame, path, image)
        return best

    def _poster(self):
        if not self.active:
            return
        c = self.canvas
        size = (c.winfo_width(), c.winfo_height())
        still = self._nearest_image(self.frame) if self._available() and not self.error else None
        if still is not None:
            frame, path, image = still
            scaled = self.images.fit(path, image, size)
            width, height = game_view_size(*size)
            left, top = (size[0] - width) // 2, (size[1] - height) // 2
            x = left + (width - scaled.width()) // 2
            y = top + (height - scaled.height()) // 2
            if c.find_withtag("preview-picture"):
                c.coords("preview-gutters", left, top, left + width, top + height)
                c.coords("preview-picture", x, y)
                c.itemconfigure("preview-picture", image=scaled)
            else:
                c.delete("all")
                c.create_rectangle(left, top, left + width, top + height, fill="black",
                                   outline="", tags="preview-gutters")
                c.create_image(x, y, image=scaled, anchor="nw", tags="preview-picture")
            # Tk does not retain Python references to images assigned via itemconfigure.
            self.poster_scaled, self.poster_size = scaled, size
            self.canvas_frame = frame
            return
        if self.error:
            message = self.error
        elif self._available():
            message = "Loading preview…"
        elif self.item:
            message = ("Start practice to play this drill." if self.item.get("kind") == "drill"
                       else "Start practice to play this setup.")
        else:
            message = "Choose a situation"
        self.canvas_frame = None
        c.delete("all")
        c.create_text(size[0] / 2, size[1] / 2, text=message, width=max(100, size[0]-40),
                      fill="white", font=("Segoe UI", 10))

    def _draw(self):
        available = self._available()
        play_label = "Resume" if self.loaded and self.cue < self.frame < self.end else "Play clip"
        self.button.configure(text="Pause" if self.playing else play_label,
                              state="normal" if available else "disabled")
        for button in (self.cue_button, self.start_button, self.end_button, self.speed_button):
            button.state(["!disabled" if available else "disabled"])
        if available and not self.dragging:
            self.scale.set_position(self.frame)
        if not self.presented:
            self._poster()

    def prewarm(self):
        """Show a paused native thumbnail after a deliberate library selection."""
        if self.warm_job is None and not self.engine and not self.loading and self._available():
            self.warm_job = self.after(self.auto_delay, self._prewarm_selected)

    def _prewarm_selected(self):
        self.warm_job = None
        if not self.closed and not self.engine and not self.loading:
            self._start(background=True)

    def _start(self, background=False):
        if self.warm_job is not None:
            self.after_cancel(self.warm_job)
            self.warm_job = None
        if not background:
            self.prewarming = False
            self.loaded = True
        if self.engine or self.loading or not self._available():
            return
        if not native_display_supported():
            if not background:
                self.error = "Native preview requires macOS or Windows."
            self.playing = False
            return
        self.loading = True
        self.prewarming = background
        self.error = ""
        # Capture only ordinary Python values. The worker never calls Tk.
        row = dict(self.item)
        start, cue, end = self.start, self.cue, self.end
        speed = self.preferences["speed"]
        assist = self.settings.get("resync", True)
        session = self.session
        def build(cancelled):
            source = session.prepare(row)
            if cancelled.is_set():
                return None
            folder, setup = source
            if cancelled.is_set():
                return None
            root = Path(session.data) / "preview"
            root.mkdir(parents=True, exist_ok=True)
            engine = Engine(root)
            try:
                setup = dict(setup, adapter=False, audit=True, embedded=True, preview=True,
                             poster_job=True, promotable=True)
                engine.launch(row["id"], folder, root / "empty-slots", setup,
                              row["port"], end, end, assist)
                # Equal native loop endpoints play once and pause exactly at
                # the end. The desktop restarts from its own cue only after
                # that destination is ready to present.
                ack = engine.command_batch([
                    ("preload", start, end), ("cue", cue), ("handoff", 2147483646), ("loop", 1),
                    ("anchor", end), ("end", end), ("speed", speed),
                ])
                return PreparedPreview(engine, source, speed, ack)
            except Exception:
                engine.stop()
                raise

        self.worker.submit(build)

    def _adopt(self, result):
        if isinstance(result, Exception):
            raise result
        self.engine, self.source = result.engine, result.source
        self.preload_ack = result.ack
        if result.speed != self.preferences["speed"]:
            self.engine.command("speed", self.preferences["speed"])
        self.preload_target = self.end
        self.viewport = NativeViewport(self.engine.proc.pid, self.canvas)
        self.deadline = time.monotonic() + 60
        self.loading = False

    def _rebuild_preload(self):
        self._conceal()
        self.seek_target = None
        self.awaiting_play = False
        # A wider window may begin before all the current checkpoints.
        self.preload_target = self.start
        self.preload_ack = self.engine.command_batch([
            ("preload", self.start, self.end), ("cue", self.cue),
            ("anchor", self.end), ("end", self.end), ("seek", self.start),
        ])
        self.seek_until = time.monotonic() + 8
        self.seek_retry = 0.0

    def _finish_preload(self, state):
        if state.get("ack", 0) < self.preload_ack:
            return
        error = state.get("error") or ""
        if "retry the seek" in error and time.monotonic() < self.seek_until:
            if time.monotonic() >= self.seek_retry:
                self.preload_ack = self.engine.command("seek", self.preload_target)
                self.seek_retry = time.monotonic() + 0.12
            return
        if error:
            raise ValueError(error)
        if not state.get("ready") or state.get("seeking") or not state.get("paused"):
            return
        if self.preload_target != self.end:
            if state["frame"] != self.preload_target:
                return
            self.preload_target = self.end
            self.preload_ack = self.engine.command("seek", self.end)
            self.seek_until = time.monotonic() + 8
            return
        # A timing edit can change the cue just after native preload has
        # finished. In that case _send_position lands at the updated cue.
        if state.get("loaded_from") != self.start or state.get("loaded_through") != self.end:
            return
        self.preload_target = None
        self._send_position()

    def _send_position(self):
        if not self.engine or self.preload_target is not None:
            return
        pos = self.intent_frame if self.intent_frame is not None else self.frame
        self.intent_frame = None
        if self.seek_target == pos:
            return
        self.stepping_frame = False
        state = self.engine.poll()
        if (self.seek_target is None and state.get("ack", 0) >= self.intent_ack
                and state.get("ready") and state.get("paused") and not state.get("seeking")
                and not state.get("error") and state.get("frame") == pos):
            self.frame = pos
            if self.viewport and self.viewport.renderer and self.surface_ready:
                if self.dragging and not self._pointer_settled():
                    self.seek_target, self.seek_ack = pos, state["ack"]
                elif not self.prewarming:
                    self._reveal()
                self.awaiting_play = self.playing and not self.dragging
            else:
                # Attach and present the frame the preload already landed on.
                self.seek_target, self.seek_ack = pos, state["ack"]
            return
        self.seek_target = pos
        self.awaiting_play = False
        self._conceal()
        self.seek_ack = self.engine.command("seek", pos)
        self.seek_until = time.monotonic() + 8
        self.seek_retry = 0.0

    def _first_frame_ready(self, frame):
        """Hold the first reveal until the GPU finishes drawing this paused target."""
        if self.surface_ready:
            return True
        directory = self.engine.directory
        if self.first_readback is not None:
            requested, ack, until = self.first_readback
            pixels = directory / f"poster-{requested}.ppm"
            if pixels.is_file():
                try:
                    if (requested, ack) == (frame, self.seek_ack):
                        poster = self.posters.path_for(self.item, frame, self.settings)
                        if poster and not poster.is_file():
                            _write_png(pixels, poster)
                        if self.frame == frame and self.poster_frame != frame:
                            self.poster_file = poster
                            self._read_poster()
                            self._poster()
                        elif self.poster_image is None and self.scrub_still is None:
                            # The pointer can move during a cold startup. Keep
                            # its first finished frame even if the target moved.
                            image = self.images.load(poster or pixels)
                            if image is not None:
                                self.scrub_still = (frame, poster, image)
                                self._poster()
                        self.surface_ready = True
                finally:
                    pixels.unlink(missing_ok=True)
                    self.first_readback = None
                if self.surface_ready:
                    return True
            elif time.monotonic() < until:
                return False
            else:
                raise ValueError("The game did not finish drawing the preview. Click Play to retry.")
        # The renderer waits for completed pipelines and several clean draws
        # before publishing this image. Serialize requests: a scrub can leave
        # an old frame in flight, even when a later seek returns to that frame.
        temp = directory / "first-frame.new"
        temp.write_text(str(frame), encoding="ascii")
        temp.replace(directory / "poster.request")
        self.first_readback = frame, self.seek_ack, time.monotonic() + 45
        return False

    def _sample_drag_frame(self, frame):
        """Read a completed GPU frame for a stretch the sampling cache hasn't reached."""
        directory = self.engine.directory
        now = time.monotonic()
        if self.drag_readback:
            requested, ack, until = self.drag_readback
            path = directory / f"poster-{-1000 - ack}.ppm"
            current = (requested, ack) == (frame, self.seek_ack)
            if path.is_file():
                valid = True
                try:
                    if current:
                        best = self._nearest_image(self.drag_frame)
                        if best is None or abs(frame - self.drag_frame) <= abs(best[0] - self.drag_frame):
                            image = tk.PhotoImage(master=self.canvas, file=str(path), format="ppm")
                            self.scrub_still = (frame, None, image)
                            self._poster()
                except (tk.TclError, OSError):
                    valid = False
                finally:
                    path.unlink(missing_ok=True)
                self.drag_readback = None
                if current and valid:
                    return True
            elif now < until:
                return False
            else:
                # Retry the paused target after a lost file or a failed GPU
                # copy. Motion alone never abandons a render half way through.
                self.drag_readback = None
        # The renderer treats this number only as its output-file label. Use
        # the seek acknowledgement, outside the legal range of replay frames,
        # so a late copy cannot be reused after a reversal or source restore.
        label = -1000 - self.seek_ack
        (directory / f"poster-{label}.ppm").unlink(missing_ok=True)
        request = directory / "scrub-frame.new"
        request.write_text(str(label), encoding="ascii")
        request.replace(directory / "poster.request")
        self.drag_readback = (frame, self.seek_ack, now + 30)
        return False

    def _finish_seek(self, state):
        if self.seek_target is None or state.get("ack", 0) < self.seek_ack:
            return
        error = state.get("error") or ""
        if "retry the seek" in error and time.monotonic() < self.seek_until:
            if time.monotonic() >= self.seek_retry:
                self.seek_ack = self.engine.command("seek", self.seek_target)
                self.seek_retry = time.monotonic() + 0.12
            return
        if error:
            raise ValueError(error)
        if (self.viewport.renderer and state.get("ready") and not state.get("seeking")
                and state["frame"] == self.seek_target):
            if not state.get("paused") or not self._first_frame_ready(self.seek_target):
                return
            if self.dragging:
                # Keep the HWND covered as the pointer moves. If the sampled
                # strip is incomplete, use this renderer's actual paused game.
                best = self._nearest_image(self.drag_frame)
                needs_image = not best or abs(best[0] - self.drag_frame) > 8
                if (self.drag_readback or needs_image) and not self._sample_drag_frame(self.seek_target):
                    return
                if self.seek_target != self.drag_frame or not self._pointer_settled():
                    completed = self.seek_target
                    self.seek_target = None
                    self.intent_ack = self.seek_ack
                    if self.drag_frame != completed and self.drag_job is None:
                        self.drag_job = self.after_idle(self._drag_seek)
                    return
            if not self.dragging:
                self.frame = self.seek_target
            self.seek_target = None
            if not self.prewarming:
                self._reveal()
            # Seeking leaves the engine paused. Let the actual target reach the
            # screen before starting the next frame, even on a slow GPU.
            self.intent_ack = self.seek_ack
            self.awaiting_play = self.playing and not self.dragging

    def _thumbnail(self, *, cover=True):
        if self.poster_image is not None and self.poster_frame == self.frame:
            if cover and self.presented:
                self._conceal()
            elif not cover:
                self._reveal()
            return
        # The native presentation gate keeps startup and seek traversal hidden.
        # A cached still returns mouse clicks to the library's preview canvas.
        self._reveal()
        now = time.monotonic()
        if now >= self.poster_retry_at and self.viewport.visible():
            self.poster_retry_at = now + 0.3
            if self._save_poster() and cover:
                self._conceal()

    def _repeat_at_end(self, state):
        # Only a completed Play command can arrive here paused. A manual
        # Pause, a covered seek and a pending Play each have their own intent.
        if not self.playing or self.awaiting_play or not state.get("paused"):
            return False
        if self.cue >= min(self.end, state["frame"]):
            self.playing = self.resumed_playing = False
            self.frame = self._bounded(state["frame"])
            self._draw()
        else:
            self.seek(self.cue, user=False)
        return True

    def _tick(self):
        if self.closed:
            return
        try:
            result = self.worker.take()
            if result is not None:
                self._adopt(result)
            if self.engine:
                if not self.engine.running():
                    raise ValueError("The native preview stopped before playback finished.")
                state = self.engine.poll()
                self.input_state = state
                if not state.get("ready") and time.monotonic() > self.deadline:
                    raise ValueError("The native preview did not become ready.")
                if self.preload_target is not None:
                    self._finish_preload(state)
                    if self.preload_target is not None:
                        return
                # Reparenting an initializing SDL window can block the Tk thread
                # until the other Windows message pump resumes. Keep it parked
                # through startup and the whole traversal to the requested frame.
                if (not self.viewport.renderer and self.preload_target is None
                        and state.get("ready") and not state.get("seeking")
                        and (self.seek_target is None or (
                            state.get("ack", 0) >= self.seek_ack
                            and state.get("frame") == self.seek_target))):
                    if self.viewport.attach():
                        self.viewport.hide()
                        self._layout()
                    else:
                        if time.monotonic() > self.deadline:
                            raise ValueError("The native preview window did not open.")
                        return
                if state.get("seeking") and self.presented and not (
                        self.stepping_frame or state.get("frame_transport")):
                    self._conceal()
                if self.seek_target is not None:
                    self._finish_seek(state)
                    if self.seek_target is None:
                        self.stepping_frame = False
                elif state.get("error") and state.get("ack", 0) >= self.intent_ack:
                    if self.playing and "retry the seek" in state["error"]:
                        # A stage asset can briefly hold the loop checkpoint.
                        # Reissue the rewind through the normal covered seek.
                        self.seek(self.cue, user=False)
                    else:
                        raise ValueError(state["error"])
                if (self.dragging and self._pointer_settled() and self.drag_job is None
                        and self.seek_target is None and self.surface_ready and not self.presented):
                    # Holding a handle or the playhead still inspects the exact
                    # paused frame, even if a neighboring cached sample was shown.
                    self.seek(self.drag_frame, user=False)
                if self.awaiting_play and self.viewport.visible():
                    self.awaiting_play = False
                    if self.playing and not self.dragging:
                        self.intent_ack = self.engine.command("play")
                if (state.get("ready") and not state.get("seeking") and not self.dragging
                        and self.seek_target is None and state.get("ack", 0) >= self.intent_ack):
                    if self._repeat_at_end(state):
                        return
                    frame = self._bounded(state["frame"])
                    changed = self.frame != frame
                    self.frame = frame
                    if self.prewarming or (not self.playing and state.get("paused") and frame == self.cue):
                        self._thumbnail(cover=self.prewarming)
                    else:
                        self._reveal()
                    if changed:
                        self._draw()
        except (ValueError, OSError, KeyError) as exc:
            quiet = self.prewarming
            self.stop()
            self.error = "" if quiet else str(exc)
            self._draw()
        finally:
            if not self.closed:
                self.posters.set_busy(bool(not self.active or not self._available() or self.dragging
                                           or self.loading or self.playing or self.preload_target is not None
                                           or self.seek_target is not None))
                self.job = self.after(15 if self.dragging or self.seek_target is not None else 45, self._tick)

    def toggle(self):
        if not self._available():
            return
        self.interaction += 1
        self.playing = not self.playing
        self.resumed_playing = self.playing
        self.trimmed = False
        if self.playing and not self.cue <= self.frame < self.end:
            self.seek(self.cue, user=False)
            return
        self._start()
        if self.engine and self.surface_ready and self.seek_target is None and self.preload_target is None:
            self.awaiting_play = self.playing and not self.viewport.visible()
            if self.awaiting_play:
                self._reveal()
            else:
                self.intent_ack = self.engine.command("play" if self.playing else "pause")
        self._draw()

    def seek(self, frame, *, user=True):
        if not self._available():
            return
        if user:
            self.trimmed = False
            self.interaction += 1
        self._position(round(frame))
        if self.frame == self.cue and self.poster_frame != self.frame:
            self._select_poster()
        self._choose_still(self.frame)
        self.intent_frame = self.frame
        self._start()
        self._send_position()
        self._draw()

    def _step_picture(self, target):
        """Keep the attached renderer visible during an adjacent playhead nudge."""
        if not (self.surface_ready and self.engine and self.viewport and self.viewport.renderer
                and self.preload_target is None and not self.playing):
            return False
        state = self.engine.poll()
        pending = self.stepping_frame and self.seek_target == self.frame
        if not pending and (self.seek_target is not None or not state.get("paused") or
                            state.get("seeking") or state.get("frame") != self.frame):
            return False
        self._start()
        self.interaction += 1
        self.trimmed = self.awaiting_play = False
        self._reveal()
        self.seek_ack = self.engine.command("step" if target > self.frame else "backstep")
        self.stepping_frame = True
        self.seek_target = self.frame = target
        self.seek_until = time.monotonic() + 8
        self.seek_retry = 0.0
        self._draw()
        return True

    def _pause_for_edit(self):
        if self.playing and self.engine:
            self.intent_ack = self.engine.command("pause")
        self.playing = self.resumed_playing = self.awaiting_play = False

    def _drag_seek(self):
        self.drag_job = None
        if not self.dragging:
            return
        self._start()
        frame = self.drag_frame
        best = self._choose_still(frame)
        if best is not None:
            if self.presented:
                self._conceal()
            else:
                self._poster()
        # Coalesce an uncached stretch to one in-flight native target. Cached
        # motion needs no native seek until release or a deliberate hover.
        if self.seek_target is None and (not best or abs(best[0] - frame) > 8):
            self.seek(frame, user=False)

    def _pointer_settled(self):
        return time.monotonic() - self.last_motion >= 0.12

    def _gesture(self, frame, phase):
        if phase == "begin":
            self.drag_origin = self.frame
            self.dragging = True
            self._pause_for_edit()
            self.posters.set_busy(True)
        if phase in ("begin", "drag"):
            self.drag_frame = frame
            self.last_motion = time.monotonic()
            self._position(frame)
            if self.drag_job is None:
                self.drag_job = self.after(12, self._drag_seek)
            return False
        if self.drag_job is not None:
            self.after_cancel(self.drag_job)
            self.drag_job = None
        self.dragging = False
        if phase == "cancel":
            self.seek(self.drag_origin, user=False)
            return False
        self._pause_for_edit()
        return True

    def _scrub(self, frame, phase):
        if (phase == "commit" and not self.dragging and self._available()
                and abs(frame - self.frame) == 1 and self._step_picture(frame)):
            return
        if self._available() and self._gesture(frame, phase):
            self.seek(frame)

    def _trim(self, edge, frame, phase):
        if not self._available() or not self._gesture(frame, phase):
            return
        frame = self._bounded(frame)
        # Marking at the playhead can place a new clip completely outside the old one.
        start, end = ((frame, max(frame, self.end)) if edge == "start"
                      else (min(frame, self.cue), frame))
        if (start, end) == (self.cue, self.end):
            self.seek(frame)
        else:
            try:
                self.preferences = self.session.set_clip_range(self.item, start, end)
            except (ValueError, OSError) as exc:
                self.error = f"Could not save clip. {exc}"
                self._conceal()
                return
            self._apply_range(frame)
        self.trimmed = True

    def stop(self):
        if self.warm_job is not None:
            self.after_cancel(self.warm_job)
            self.warm_job = None
        if self.drag_job is not None:
            self.after_cancel(self.drag_job)
            self.drag_job = None
        self.worker.cancel()
        if self.engine:
            try:
                if self.viewport and self.viewport.handle:
                    # This surface will be destroyed with its read-only game.
                    # SetParent/ShowWindow can wait on a busy foreign UI thread.
                    self.viewport.hide(wait=False)
            finally:
                self.worker.retire(self.engine)
        self.engine = self.viewport = None
        self.surface_ready = False
        self.input_state = {}
        self.stepping_frame = False
        self.first_readback = None
        self.drag_readback = None
        self.preload_target = None
        self.seek_target = None
        self.intent_frame = None
        self.intent_ack = 0
        self.error = ""
        self.loading = self.playing = self.dragging = False
        self.scrub_still = None
        self.presented = False
        self.awaiting_play = False
        self.prewarming = False
        if not self.closed:
            self._draw()

    def forget_situation(self, identity):
        """Retire preview resources for a recording being removed from the library."""
        self.used_sources.pop(identity, None)
        if self.key and self.key[0] == identity:
            self.warm_neighbors(())
            self.stop()
        if self.previous and self.previous.key[0] == identity:
            self._replace_previous(None)
        if self.leaving and self.leaving.key[0] == identity:
            self.worker.retire(self.leaving.engine)
            self.leaving = None

    def close(self):
        if self.closed:
            return
        self.closed = True
        self.warm_neighbors(())
        self.images.clear()
        if self.job:
            self.after_cancel(self.job)
        self.stop()
        self._replace_previous(None)
        if self.leaving:
            self.worker.retire(self.leaving.engine)
            self.leaving = None
        self.worker.close()
