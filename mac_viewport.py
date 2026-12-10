"""Display a native engine's shared RGB frame in a Tk Aqua canvas."""

import mmap
import struct

from engine_session import Engine

HEADER = struct.Struct("<8sQIIIi")
SEQUENCE = struct.Struct("<Q")


class SharedFrame:
    """A read-only view of the renderer's seqlock-protected frame buffer."""

    def __init__(self, path):
        with path.open("rb") as file:
            self.mapping = mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ)

    def read(self, previous):
        mapping = self.mapping
        if len(mapping) < HEADER.size:
            return None
        magic, seq, width, height, stride, source_frame = HEADER.unpack_from(mapping)
        if magic != b"MLABRGB1" or not seq or seq & 1 or seq == previous:
            return None
        if not (0 < width <= 640 and 0 < height <= 640 and width * 3 <= stride <= 640 * 3):
            return None
        end = HEADER.size + height * stride
        if end > len(mapping):
            return None
        pixels = mapping[HEADER.size:end]
        if SEQUENCE.unpack_from(mapping, 8)[0] != seq:
            return None  # The renderer published another frame during our copy.
        return seq, source_frame, width, height, stride, pixels

    def close(self):
        self.mapping.close()


class MacViewport:
    def __init__(self, pid, canvas):
        self.pid = pid
        self.canvas = canvas
        self.handle = self.renderer = None
        self.fitted = self.buffer = self.source = None
        self.sequence = 0
        self.image = self.photo = self.item = self.gutters = None
        self.source_frame = self.expected_frame = self.visible_frame = None
        self.drawn = self.timer = None
        self.shown = False

    def attach(self):
        # May run on a background worker. Tk calls are confined to show/hide and draw.
        path = Engine.surface_files.get(self.pid)
        if path is None:
            return False
        if self.buffer is None or path != self.source:
            if self.buffer is not None:
                self.buffer.close()
            try:
                self.buffer = SharedFrame(path)
            except (ValueError, OSError):
                self.buffer = None
                return False
            self.source = path
            self.sequence = 0
            self.image = self.drawn = None
        self.handle = self.renderer = self.pid
        return True

    def fit(self, width, height):
        self.fitted = (max(1, width), max(1, height))

    def show(self, frame=None):
        self.shown = True
        self.expected_frame = frame
        if self.timer is None:
            self._refresh()

    def _refresh(self):
        from PIL import Image, ImageTk
        from embedded_game import game_view_size

        self.timer = None
        if not self.shown or not self.buffer or not self.canvas.winfo_exists():
            return
        if Engine.surface_files.get(self.pid) != self.source:
            self.detach()
            return
        frame = self.buffer.read(self.sequence)
        if frame:
            self.sequence, self.source_frame, width, height, stride, pixels = frame
            self.image = Image.frombytes("RGB", (width, height), pixels, "raw", "RGB", stride)
        arrived = self.expected_frame is None or self.expected_frame == self.source_frame
        if arrived and self.image is not None and self.fitted and self.drawn != (self.sequence, self.fitted):
            w, h = self.fitted
            vw, vh = game_view_size(w, h)
            image = self.image
            size = (max(1, min(vw, round(vh * image.width / image.height))),
                    max(1, min(vh, round(vw * image.height / image.width))))
            if image.size != size:
                image = image.resize(size, Image.Resampling.BILINEAR)
            if self.photo and (self.photo.width(), self.photo.height()) == size:
                self.photo.paste(image)
            else:
                self.photo = ImageTk.PhotoImage(image, master=self.canvas)
            left, top = (w - vw) // 2, (h - vh) // 2
            if self.item is None or not self.canvas.type(self.item):
                self.gutters = self.canvas.create_rectangle(left, top, left + vw, top + vh, fill="black", outline="")
                self.item = self.canvas.create_image(w // 2, h // 2, image=self.photo)
            else:
                self.canvas.coords(self.gutters, left, top, left + vw, top + vh)
                self.canvas.itemconfigure(self.item, image=self.photo)
                self.canvas.coords(self.item, w // 2, h // 2)
            self.drawn = self.sequence, self.fitted
            self.visible_frame = self.source_frame
        self.timer = self.canvas.after(12, self._refresh)

    def hide(self, *, wait=True):
        self.shown = False
        if self.timer is not None:
            self.canvas.after_cancel(self.timer)
            self.timer = None
        if self.item is not None:
            self.canvas.delete(self.item, self.gutters)
            self.item = self.gutters = None
        self.drawn = self.photo = None

    def visible(self):
        return (self.shown and self.item is not None and
                (self.expected_frame is None or self.expected_frame == self.visible_frame))

    def still(self):
        image = self.image
        if not self.visible() or image is None or self.source_frame != self.visible_frame:
            return None
        return f"P6\n{image.width} {image.height}\n255\n".encode("ascii") + image.tobytes()

    def detach(self):
        self.hide()
        if self.buffer:
            self.buffer.close()
        self.buffer = self.source = self.image = self.fitted = None
        self.handle = self.renderer = None
