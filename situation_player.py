"""Display the embedded native game and cached replay frames in the situation library."""

import tkinter as tk
from tkinter import ttk

from embedded_game import game_view_size
from preview_posters import PosterCache, PosterImages
from preview_settings import preview_frames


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
