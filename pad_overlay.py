"""Controller pictures and a frame-accurate GameCube input editor for the training desk."""

import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import struct
import tkinter as tk
from tkinter import ttk
from tkinter import font as tkfont

from embedded_game import game_view_size
from engine_session import read_json, write_json
from fighter_states import TECH_NAMES, paused_fighters
from frame_inputs import BUTTONS, PAD_BUTTONS, patch_pad
from replay_store import PAD

NEUTRAL = (0, 0, 0, 0, 0, 0, 0)
DARK = "#11232f"
EDGE = "#6d8290"
TEXT = "#eef5f7"
PRESSED = "#ffffff"
HELD = "#ffd14d"
NEW_PRESS = "#60ffca"
ANALOG = "#a5d3e1"
PORT_COLORS = ("#ff8075", "#74adff", "#ffc94c", "#74dd9c")
SHORT_BUTTONS = {"Left": "←", "Right": "→", "Down": "↓", "Up": "↑"}


def fit_cards(width, height):
    """Two small controllers inside the visible game, clear of its clock and stock HUD."""
    w, h = game_view_size(width, height)
    card_w = min(139, (w - 22) // 2, int(h * 0.38))
    if card_w < 65:
        return ()
    card_h = min(round(card_w * ControllerArtwork.HEIGHT / ControllerArtwork.WIDTH) + 16, h // 3 - 1)
    x, y = (width - w) // 2 + 6, (height - h) // 2 + 5
    return ((x, y, card_w, card_h), (x + w - card_w - 12, y, card_w, card_h))


class ReplayPads:
    """Read the two exact input records belonging to the displayed replay picture."""

    def __init__(self):
        self.path = self.frame = self.sample = None
        self.header = struct.Struct("<8siI")

    def read(self, source, frame):
        path = source[0] / "timeline.bin"
        if (path, frame) == (self.path, self.frame):
            return self.sample
        try:
            with path.open("rb") as f:
                label, first, count = self.header.unpack(f.read(self.header.size))
                if label != b"MLABPAD1" or not first <= frame < first + count:
                    return None
                previous = max(0, frame - first - 1)
                f.seek(self.header.size + previous * 4 * PAD.size)
                data = f.read((1 if frame == first else 2) * 4 * PAD.size)
            pads = list(PAD.iter_unpack(data))
            if len(pads) != (4 if frame == first else 8):
                return None
        except (OSError, struct.error):
            return None
        self.path, self.frame = path, frame
        self.sample = dict(
            frame=frame, pads=pads[-4:], previous_pads=pads[:4] if frame > first else [NEUTRAL] * 4
        )
        return self.sample


class NativeCards:
    """Layered Tk child HWNDs stay clipped to the game and receive normal Tk clicks."""

    def __init__(self, surface):
        self.surface = surface
        self.win = ctypes.WinDLL("user32", use_last_error=True) if os.name == "nt" else None
        if self.win:
            for name, result, args in (
                ("GetWindowLongW", ctypes.c_long, [wintypes.HWND, ctypes.c_int]),
                ("SetWindowLongW", ctypes.c_long, [wintypes.HWND, ctypes.c_int, ctypes.c_long]),
                (
                    "SetLayeredWindowAttributes",
                    wintypes.BOOL,
                    [wintypes.HWND, wintypes.DWORD, ctypes.c_ubyte, wintypes.DWORD],
                ),
                ("GetTopWindow", wintypes.HWND, [wintypes.HWND]),
                ("GetWindow", wintypes.HWND, [wintypes.HWND, wintypes.UINT]),
                (
                    "SetWindowPos",
                    wintypes.BOOL,
                    [
                        wintypes.HWND,
                        wintypes.HWND,
                        ctypes.c_int,
                        ctypes.c_int,
                        ctypes.c_int,
                        ctypes.c_int,
                        wintypes.UINT,
                    ],
                ),
                ("SetPropW", wintypes.BOOL, [wintypes.HWND, wintypes.LPCWSTR, wintypes.HANDLE]),
                ("RemovePropW", wintypes.HANDLE, [wintypes.HWND, wintypes.LPCWSTR]),
            ):
                f = getattr(self.win, name)
                f.restype, f.argtypes = result, args

    def set_visible(self, active):
        if self.win:
            name = "MeleeTrainingLab.InputOverlay"
            if active:
                self.win.SetPropW(self.surface.winfo_id(), name, 1)
            else:
                self.win.RemovePropW(self.surface.winfo_id(), name)

    def raise_cards(self, cards):
        if not self.win:
            return
        handles = [card.winfo_id() for card in cards]
        for hwnd in handles:
            style = self.win.GetWindowLongW(hwnd, -20)
            if not style & 0x80000:
                self.win.SetWindowLongW(hwnd, -20, style | 0x80000)
                self.win.SetLayeredWindowAttributes(hwnd, 0, 224, 2)
        top = self.win.GetTopWindow(self.surface.winfo_id())
        for _ in handles:
            if top not in handles:
                for hwnd in handles:
                    self.win.SetWindowPos(hwnd, 0, 0, 0, 0, 0, 0x13)  # HWND_TOP, no activation or resize
                break
            top = self.win.GetWindow(top, 2)  # GW_HWNDNEXT


class FreezeBadge(tk.Canvas):
    """Pause status in the space above the match clock, between the two pads."""

    def __init__(self, surface):
        super().__init__(surface, bg=DARK, bd=0, highlightthickness=0, takefocus=False)
        self.heading = tkfont.Font(self, family="Segoe UI", size=-13, weight="bold")
        self.hint = tkfont.Font(self, family="Segoe UI", size=-12)
        self.mode = self.layout = None

    def show(self, mode, width, height):
        if not mode:
            if self.mode:
                self.place_forget()
            self.mode = self.layout = None
            return
        if self.layout == (mode, width, height):
            return
        self.layout = (mode, width, height)
        self.mode = mode
        w, h = game_view_size(width, height)
        cards = fit_cards(width, height)
        available = max(1, w - (2 * cards[0][2] + 20 if cards else 4))
        bar_h = min(26, max(12, int(h * .09)))
        size = min(13, max(8, bar_h - 6))
        self.heading.configure(size=-size)
        self.hint.configure(size=-max(8, size - 1))
        title = "Frame frozen" if mode == "frozen" else "Paused"
        hint = "← → step · Start resumes" if mode == "frozen" else "Start resumes"
        if mode == "literal":
            title, hint = "Editing shortcuts", "Hold ↓ to finish"
        pad = max(3, bar_h // 4)
        icon = max(6, bar_h // 3)
        fixed = pad * 3 + icon
        if fixed + self.heading.measure(title) > available and mode == "frozen":
            title = "Frozen"
        base = fixed + self.heading.measure(title)
        if base + pad * 2 + self.hint.measure(hint) > available:
            hint = "Start resumes" if mode != "literal" and base + pad * 2 + self.hint.measure("Start resumes") <= available else ""
        bar_w = min(available, base + (pad * 2 + self.hint.measure(hint) if hint else 0))
        x = (width - bar_w) // 2
        y = (height - h) // 2 + max(1, h // 100)
        self.place(x=x, y=y, width=bar_w, height=bar_h)
        self.delete("all")
        self.create_rectangle(0, 0, bar_w - 1, bar_h - 1, outline="#69818e")
        middle = bar_h // 2
        for dx in (0, icon * 2 // 3):
            self.create_rectangle(pad + dx, middle - size // 2, pad + dx + max(2, icon // 3),
                                  middle + size // 2, fill="#ffce70", outline="")
        if bar_w >= base:
            self.create_text(pad * 2 + icon, middle, text=title, font=self.heading, anchor="w", fill=TEXT)
        if hint:
            self.create_text(base + pad, middle, text=hint, font=self.hint, anchor="w", fill="#c4d7dd")


def fit_fighter_cards(width, height):
    """Pin each fighter's readout to the bottom edge of the centered game picture."""
    game_w, game_h = game_view_size(width, height)
    pads = fit_cards(width, height)
    if not pads:
        return ()
    # Use the exact same outside edges as the controller cards. A wide
    # letterbox must never pull either fighter's status into the gutter.
    left, right = pads
    side, edge = left[0], right[0] + right[2]
    strip = game_w < 1650
    card_w = min(390, (edge - side - 8) // 2) if strip else min(204, game_w // 9 - 6)
    bottom = (height - game_h) // 2 + game_h - 5
    return ((side, bottom, card_w, strip), (edge - card_w, bottom, card_w, strip))


class FighterCard(tk.Canvas):
    """The native post-frame action, animation clock and remaining combat timers."""

    def __init__(self, surface):
        super().__init__(surface, bg=DARK, bd=0, highlightthickness=0, takefocus=False)
        self.caption = tkfont.Font(self, family="Segoe UI", size=-11, weight="bold")
        self.action_font = tkfont.Font(self, family="Segoe UI", size=-17, weight="bold")
        self.value_font = tkfont.Font(self, family="Segoe UI", size=-13, weight="bold")
        self.sample = self.geometry = None

    def hide(self):
        if self.sample is not None:
            self.place_forget()
            self.sample = self.geometry = None

    @staticmethod
    def timers(sample):
        if timing := sample.motion_timer:
            label, count = timing
            yield label, count, "#193d40", "#85e1d4"
        if sample.hitlag and sample.hitlag > 0:
            yield "Hitlag", sample.hitlag, "#46382c", "#ffcd87"
        if sample.hitstun and sample.hitstun > 0:
            yield "Hitstun", sample.hitstun, "#352c49", "#e0bdff"

    def draw_strip(self, sample, width):
        small = width < 280
        self.action_font.configure(size=-11 if small else -12)
        self.caption.configure(size=-10 if small else -11)
        self.value_font.configure(size=-10 if small else -11)
        fields = [[("port", f"P{sample.port + 1}", self.caption, PORT_COLORS[sample.port]),
                   ("fighter", sample.character, self.caption, "#bed0da")],
                  [("action", sample.action, self.action_font, TEXT)]]
        animation = []
        if sample.animation_frame is not None:
            animation.append(("animation", f"Frame {sample.animation_frame:g}", self.caption, "#dce8ef"))
            fields.append(animation)
        if sample.action in TECH_NAMES:
            fields.append([("tech", TECH_NAMES[sample.action], self.caption, "#bed0da")])
        for key, count, _, color in self.timers(sample):
            tag = key.lower().replace(" ", "-")
            fields.append([(tag, key, self.caption, color),
                           (tag + "-remaining", f"{count:g}f", self.value_font, color)])

        def field_width(group):
            return sum(font.measure(text) + 2 for _, text, font, _ in group) - 2

        margin, gap = (5, 4) if small else (6, 6)
        available = width - 2 * margin
        required = sum(field_width(group) + gap for group in fields) - gap
        if required > available:
            required -= self.caption.measure(sample.character) + 2
            fields[0].pop()  # The port still identifies the fighter on narrow strips.
        if required > available and animation:
            animation[0] = ("animation", f"F{sample.animation_frame:g}", self.caption, "#dce8ef")
        x, y = margin, 1
        line_height = self.action_font.metrics("linespace")
        row_bottom = y + line_height
        for group in fields:
            if x > margin and x + field_width(group) > width - margin:
                x, y = margin, row_bottom + 2
            for tag, text, font, color in group:
                item = self.create_text(x, y, text=text, font=font, fill=color, anchor="nw",
                                        width=available, tags=tag)
                row_bottom = max(row_bottom, self.bbox(item)[3])
                x += font.measure(text) + 2
            x += gap - 2
        return row_bottom + 2

    def show(self, sample, geometry):
        if (self.sample, self.geometry) == (sample, geometry):
            return
        self.sample, self.geometry = sample, geometry
        x, bottom, width, strip = geometry
        compact = width < 160
        self.delete("all")
        accent = PORT_COLORS[sample.port]
        if strip:
            height = self.draw_strip(sample, width)
            self.create_rectangle(0, 0, 3, height, fill=accent, outline="")
            self.place(x=x, y=bottom - height, width=width, height=height)
            return
        margin = 7 if compact else 10
        right = width - margin
        self.caption.configure(size=-9 if compact else -11)
        self.value_font.configure(size=-10 if compact else -13)
        self.action_font.configure(size=-12 if compact else -17)
        header_h = self.caption.metrics("linespace") + (4 if compact else 7)
        header_y = header_h // 2 + 2
        frame = f"Frame {sample.animation_frame:g}" if sample.animation_frame is not None else ""
        frame_w = self.caption.measure(frame)
        if frame:
            self.create_text(right, header_y, text=frame, anchor="e", fill="#dce8ef", font=self.caption, tags="animation")
        player = f"P{sample.port + 1}"
        self.create_text(margin, header_y, text=player, anchor="w", fill=accent, font=self.caption, tags="port")
        name_x = margin + self.caption.measure(player + "  ")
        if name_x + self.caption.measure(sample.character) + 5 <= right - frame_w:
            self.create_text(name_x, header_y, text=sample.character, anchor="w", fill="#bed0da",
                             font=self.caption, tags="fighter")
        available = right - margin
        if self.action_font.measure(sample.action) > available:
            self.action_font.configure(size=-11 if compact else -14)
        action = self.create_text(margin, header_h, text=sample.action, anchor="nw", width=available,
                                  fill=TEXT, font=self.action_font, tags="action")
        y = self.bbox(action)[3] + 2
        if sample.action in TECH_NAMES:
            label = self.create_text(margin, y, text=TECH_NAMES[sample.action], anchor="nw", width=available,
                                     fill="#bed0da", font=self.caption, tags="tech")
            y = self.bbox(label)[3] + 2
        for key, count, bg, color in self.timers(sample):
            tag = key.lower().replace(" ", "-")
            row_h = self.value_font.metrics("linespace") + (2 if compact else 5)
            self.create_rectangle(margin - 2, y, right + 2, y + row_h, fill=bg, outline="")
            self.create_rectangle(margin - 2, y + 1, margin, y + row_h - 1, fill=color, outline="")
            mid = y + row_h // 2
            label_x = margin + 4
            if width >= 145 and key in ("Hitlag", "Hitstun"):
                if key == "Hitlag":
                    for dx in (1, 5):
                        self.create_rectangle(label_x + dx, mid - 4, label_x + dx + 2, mid + 4,
                                              fill=color, outline="")
                else:
                    self.create_polygon(label_x + 5, mid - 6, label_x, mid + 1, label_x + 3, mid + 1,
                                        label_x + 2, mid + 6, label_x + 9, mid - 2, label_x + 5, mid - 2,
                                        fill=color, outline="")
                label_x += 13
            self.create_text(label_x, mid, text=key, anchor="w", font=self.caption, fill=color, tags=tag)
            remaining = f"{count:g}f left"
            if self.value_font.measure(remaining) + self.caption.measure(key) + label_x + 4 > right:
                remaining = f"{count:g}f"
            self.create_text(right - 2, mid, text=remaining, anchor="e", fill=TEXT,
                             font=self.value_font, tags=tag + "-remaining")
            y += row_h + 2
        height = y + (2 if compact else 4)
        self.create_line(0, 0, width, 0, fill="#456071")
        self.create_rectangle(0, 0, 3, height, fill=accent, outline="")
        self.place(x=x, y=bottom - height, width=width, height=height)


class ControllerArtwork:
    """Pixel-registered shell, moving caps, and live button labels at display resolution."""

    WIDTHS = (48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208)
    WIDTH, HEIGHT = 482, 370
    # Non-overlapping crops of the SVG ink layers, in the shell's viewBox.
    # The letter shapes themselves have no dependency on system fonts or DPI.
    LABEL_AREAS = {
        "A": (402, 134, 441, 171), "B": (357, 164, 385, 193),
        "X": (456, 126, 485, 157), "Y": (392, 89, 424, 118),
        "Z": (425, 58, 454, 80), "L": (56, 36, 80, 60), "R": (400, 36, 428, 59),
    }

    def __init__(self, root):
        self.root = root
        file = "controller.png" if tk.TkVersion >= 8.6 else "controller-legacy.gif"
        self.sheet = tk.PhotoImage(master=root, file=str(Path(__file__).parent / "assets/gamecube" / file))
        self.sizes = {}

    def at(self, available):
        width = next((n for n in reversed(self.WIDTHS) if n <= available), self.WIDTHS[0])
        if width not in self.sizes:
            height = round(width * self.HEIGHT / self.WIDTH)
            top = sum(round(n * self.HEIGHT / self.WIDTH) + 2 for n in self.WIDTHS if n < width)
            cap_widths = [round(width * diameter / self.WIDTH) for diameter in (56, 42)]
            images = []
            left = 0
            for w, h in ((width, height), *((d, d) for d in cap_widths)):
                images.append(self.crop(left, top, w, h))
                left += w + 1
            labels = {}
            for name, (x1, y1, x2, y2) in self.LABEL_AREAS.items():
                # Use the raster's two actual dimensions. Rounding the shell height
                # at small sizes makes a uniform coordinate scale subtly inaccurate.
                x = (x1 - 40) * width // self.WIDTH
                y = (y1 - 36) * height // self.HEIGHT
                w = ((x2 - 40) * width + self.WIDTH - 1) // self.WIDTH - x
                h = ((y2 - 36) * height + self.HEIGHT - 1) // self.HEIGHT - y
                normal = self.crop(left + x, top + y, w, h)
                held = self.crop(left + width + 1 + x, top + y, w, h) if name in ("Z", "L", "R") else normal
                labels[name] = (x, y, normal, held)
            self.sizes[width] = (*images, labels)
        return self.sizes[width]

    def crop(self, x, y, width, height):
        image = tk.PhotoImage(master=self.root)
        image.tk.call(str(image), "copy", str(self.sheet), "-from", x, y, x + width, y + height)
        return image


class PadDiagram(tk.Canvas):
    """Interactive controls positioned in the coordinate system of controller.svg."""

    # The source SVG has viewBox="40 36 482 370".
    OVALS = {
        "A": (393, 123, 451, 180),
        "B": (351, 159, 389, 197),
        "Start": (268, 145, 293, 170),
    }
    PROFILES = {
        "X": (
            453,
            123,
            458,
            117,
            468,
            116,
            478,
            120,
            484,
            133,
            488,
            147,
            486,
            158,
            480,
            165,
            470,
            166,
            464,
            163,
            460,
            152,
            459,
            142,
            454,
            133,
        ),
        "Y": (
            382,
            105,
            388,
            96,
            400,
            90,
            414,
            87,
            425,
            88,
            432,
            94,
            433,
            102,
            430,
            109,
            423,
            112,
            413,
            112,
            404,
            115,
            393,
            119,
            387,
            117,
        ),
        "Z": (399, 61, 407, 56, 420, 54, 435, 57, 453, 63, 466, 72, 476, 83, 473, 92,
              459, 84, 439, 76, 417, 69, 398, 66),
        "Up": (192, 221, 213, 221, 213, 246, 192, 246),
        "Down": (192, 260, 213, 260, 213, 283, 192, 283),
        "Left": (172, 242, 196, 242, 196, 263, 172, 263),
        "Right": (211, 242, 235, 242, 235, 263, 211, 263),
    }
    STICKS = {"main": (138, 144, 39, 28), "c": (356, 251, 36, 21)}
    SHOULDERS = {
        "L": (83, 101, 82, 89, 88, 78, 99, 68, 113, 60, 127, 55, 139, 55, 150, 59,
              145, 64, 130, 66, 116, 71, 104, 78, 94, 87, 87, 101),
        "R": (456, 64, 458, 61, 465, 61, 475, 65, 484, 72, 491, 81, 496, 89, 499, 99,
              496, 107, 491, 108, 485, 97, 478, 86, 470, 78, 459, 69),
    }

    def __init__(self, parent, *, edit=None):
        super().__init__(
            parent, bg=DARK, highlightthickness=0, bd=0, width=150, height=125, cursor="hand2", takefocus=False
        )
        root = self.winfo_toplevel()
        if not hasattr(root, "_controller_artwork"):
            root._controller_artwork = ControllerArtwork(root)
        self.art = root._controller_artwork
        self.edit = edit
        self.pad = self.previous = NEUTRAL
        self.title, self.port = "", 0
        self.scale_factor = 1
        self.offset = (0, 0)
        self.drag = None
        self.shapes = {}
        self.layout_size = None
        self.bind("<Configure>", self.layout)
        if edit:
            self.bind("<Button-1>", self.press)
            self.bind("<B1-Motion>", self.motion)
            self.bind("<ButtonRelease-1>", self.finish_drag)

    def xy(self, *points):
        return tuple(self.offset[i % 2] + n * self.scale_factor for i, n in enumerate(points))

    def layout(self, event):
        if self.layout_size == (event.width, event.height):
            return
        self.layout_size = event.width, event.height
        header = max(11, min(16, event.height // 7))
        available = min(event.width - 4, (event.height - header - 2) * self.art.WIDTH / self.art.HEIGHT)
        body, main, c, self.glyphs = self.art.at(available)
        left = (event.width - body.width()) // 2
        self.scale_factor = s = body.width() / self.art.WIDTH
        self.offset = left - 40 * s, header - 36 * s
        self.delete("all")
        self.caption = self.create_text(4, 1, anchor="nw", font=("Segoe UI", -min(12, header), "bold"))
        if not self.edit:
            self.create_line(event.width - 13, 10, event.width - 7, 4, fill="#b4c5ce", width=2)
        self.create_image(left, header, image=body, anchor="nw", tags="gamecube-shell")
        self.shapes, self.rims, self.targets = {}, {}, {}
        # Widen the lit face and isolate its white rim from nearby buttons.
        # Register clicks against the molded button's original bounds.
        def button(name, draw, points):
            tag = "button-" + name
            x0, x1 = min(points[::2]), max(points[::2])
            y0, y1 = min(points[1::2]), max(points[1::2])
            self.targets[tag] = x0, y0, x1, y1
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            lit = self.xy(*(n + (n - (cx, cy)[i % 2]) * .25 for i, n in enumerate(points)))
            self.rims[name] = draw(*lit, fill="", outline="#152131", width=max(3, round(s * 23)), state="hidden")
            self.shapes[name] = draw(*lit, fill="", outline="", width=max(1, round(s * 9)), tags=tag)

        for name, box in self.OVALS.items():
            button(name, self.create_oval, box)
        for name, points in self.PROFILES.items():
            button(name, self.create_polygon, points)
        # The rear L/R switches and their analog meters can be edited separately.
        self.bars = []
        for name, x in (("L", 55), ("R", 400)):
            box = (x, 36, x + 27, 56)
            button(name, self.create_rectangle, box)
            start = x + 30
            track = (start, 39, start + 77, 55)
            analog = "trigger-" + name.lower()
            self.create_rectangle(*self.xy(*track), fill="#334853", outline="", tags=analog)
            bar = self.create_rectangle(*self.xy(start, 39, start, 55), fill=ANALOG, outline="", tags=analog)
            self.bars.append((start, bar))
            self.targets[analog] = (start, 35, start + 77, 57)
        self.shoulders = {}
        for name, points in self.SHOULDERS.items():
            self.shoulders[name] = self.create_polygon(*self.xy(*points), fill="", outline="",
                                                       width=max(1, round(s * 6)), joinstyle="round")
        self.labels = {
            name: self.create_image(left + x, header + y, image=normal, anchor="nw", tags="button-" + name)
            for name, (x, y, normal, _) in self.glyphs.items()
        }
        self.sticks = {}
        for (name, (x, y, r, cap)), image in zip(self.STICKS.items(), (main, c)):
            tag = "stick-" + name
            knob = self.create_image(*self.xy(x, y), image=image, tags=tag)
            ring = self.create_oval(0, 0, 0, 0, outline="", tags=tag)
            self.sticks[name] = (knob, ring)
            self.targets[tag] = x - r - 3, y - r - 3, x + r + 3, y + r + 3
        self.painted_buttons = None
        self.paint()

    def show(self, port, name, pad, previous):
        value = (port, name, tuple(pad), tuple(previous))
        if value != (self.port, self.title, self.pad, self.previous):
            self.port, self.title, self.pad, self.previous = value
            self.paint()

    def paint(self):
        if not self.shapes:
            return
        color = PORT_COLORS[self.port]
        self.itemconfigure(self.caption, text=f"P{self.port + 1}   {self.title}", fill=color)
        pad, last = self.pad, self.previous
        pressed = pad[0] & ~last[0]
        if self.painted_buttons != (pad[0], pressed):
            self.painted_buttons = pad[0], pressed
            for name, shape in self.shapes.items():
                bit = BUTTONS[name]
                held = pad[0] & bit
                fill = NEW_PRESS if pressed & bit else HELD if held else ""
                outline = PRESSED if held else ""
                self.itemconfigure(self.rims[name], state="normal" if held else "hidden")
                self.itemconfigure(shape, fill=fill, outline=outline)
                if name in self.shoulders:
                    self.itemconfigure(self.shoulders[name], fill=fill, outline=outline)
                if name in self.labels:
                    self.itemconfigure(self.labels[name], image=self.glyphs[name][3 if held else 2])
        for i, (name, (x, y, r, cap)) in enumerate(self.STICKS.items()):
            axis = 1 + 2 * i
            knob, ring = self.sticks[name]

            def tip(sample):
                return x + sample[axis] * r / 192, y - sample[axis + 1] * r / 192

            px, py = tip(pad)
            self.coords(knob, *self.xy(px, py))
            self.coords(ring, *self.xy(px - cap, py - cap, px + cap, py + cap))
            self.itemconfigure(ring, outline=ANALOG if any(pad[axis:axis + 2]) else "", width=2)
        for i, (x, bar) in enumerate(self.bars):
            self.coords(bar, *self.xy(x, 39, x + 77 * pad[5 + i] / 255, 55))
            self.itemconfigure(bar, state="normal" if pad[5 + i] else "hidden")

    def point(self, event):
        return ((event.x - self.offset[0]) / self.scale_factor, (event.y - self.offset[1]) / self.scale_factor)

    def press(self, event):
        x, y = self.point(event)
        # R's molded cap sits beside Z. Use its actual silhouette where their
        # bounding boxes intersect, leaving the purple Z strip independently clickable.
        touched = self.find_overlapping(event.x, event.y, event.x, event.y)
        self.drag = next(("button-" + name for name, cap in self.shoulders.items() if cap in touched), None)
        if not self.drag and 102 <= x <= 151 and 59 <= y <= 80:
            self.drag = "button-L"  # The left shoulder also accepts clicks just below its exposed lip.
        if not self.drag:
            self.drag = next((tag for tag, (l, t, r, b) in self.targets.items() if l <= x <= r and t <= y <= b), None)
        if self.drag:
            self.motion(event)
            if self.drag.startswith("button-"):
                self.drag = None
        return "break"

    def motion(self, event):
        if not self.drag:
            return
        x, y = self.point(event)
        pad = list(self.pad)
        kind, name = self.drag.split("-", 1)
        buttons = axes = 0
        if kind == "button":
            buttons = BUTTONS[name]
            pad[0] ^= BUTTONS[name]
        elif kind == "stick":
            cx, cy, r, _ = self.STICKS[name]
            i = 1 if name == "main" else 3
            axes = 3 << (i - 1)
            pad[i] = max(-128, min(127, round((x - cx) * 128 / r)))
            pad[i + 1] = max(-128, min(127, round((cy - y) * 128 / r)))
        elif kind == "trigger":
            i = 0 if name == "l" else 1
            axes = 1 << (4 + i)
            pad[5 + i] = max(0, min(255, round((x - self.bars[i][0]) * 255 / 77)))
        self.edit(tuple(pad), buttons, axes)
        return "break"

    def finish_drag(self, event):
        if self.drag:
            self.motion(event)
            self.drag = None
            self.event_generate("<<PadDragFinished>>")
        return "break"


class PadEditor(ttk.Frame):
    """Edit named channels on the effective report for exactly one fighter and frame."""

    def __init__(self, parent, overlay):
        super().__init__(parent, style="Card.TFrame", padding=(8, 5))
        self.overlay = overlay
        self.key = None
        self.name = ""
        self.effective = self.previous = NEUTRAL
        self.editable = self.filling = False
        self.rendered_buttons = self.controls_enabled = None
        self.pending = {}
        self.queued = self.timer = None
        self.invalid_axes = set()
        self.serial = 0
        self.columnconfigure(0, weight=1)
        self.title = tk.StringVar(self, "Frame inputs")
        ttk.Label(self, textvariable=self.title, style="Card.TLabel", font=("Segoe UI", 10, "bold"),
                  width=1, anchor="w").grid(row=0, column=0, sticky="ew")
        self.done_button = ttk.Button(self, text="Done", width=5, command=overlay.close_editor)
        self.done_button.grid(row=0, column=1, sticky="e")
        self.diagram = PadDiagram(self, edit=self.edit)
        self.diagram.configure(width=192, height=156)
        self.diagram.grid(row=1, column=0, columnspan=2, pady=(5, 6))
        self.diagram.bind("<<PadDragFinished>>", lambda _: self.flush())
        grid = ttk.Frame(self, style="Card.TFrame")
        grid.grid(row=2, column=0, columnspan=2, sticky="ew")
        self.button_widgets, self.button_states = {}, {}
        for index, name in enumerate(("A", "B", "X", "Y", "L", "R", "Z", "Start", "Left", "Up", "Down", "Right")):
            grid.columnconfigure(index % 4, weight=1, uniform="buttons")
            state = self.button_states[name] = tk.BooleanVar(self)
            widget = self.button_widgets[name] = tk.Checkbutton(
                grid, text=self.button_label(name, False), variable=state, indicatoron=False,
                selectcolor=HELD, foreground=DARK, background="#eaf0f3", activebackground="#cfdee5",
                relief="flat", overrelief="ridge", borderwidth=1, takefocus=True, padx=1, pady=3,
                command=lambda n=name: self.toggle(n))
            widget.grid(row=index // 4, column=index % 4, sticky="ew", padx=2, pady=2)
        options = ttk.Frame(self, style="Card.TFrame")
        options.grid(row=3, column=0, columnspan=2, sticky="ew", pady=(7, 4))
        self.axes, self.axis_fields = [], []
        for column, (group, labels) in enumerate(
            (("Main stick", ("X", "Y")), ("C-stick", ("X", "Y")), ("Triggers", ("L", "R")))
        ):
            options.columnconfigure(column, weight=1, uniform="axes")
            holder = ttk.Frame(options, style="Card.TFrame")
            holder.grid(row=0, column=column, sticky="w")
            ttk.Label(holder, text=group, style="CardDim.TLabel").grid(row=0, column=0, columnspan=2, sticky="w")
            for row, label in enumerate(labels, 1):
                index = len(self.axes)
                ttk.Label(holder, text=label, style="Card.TLabel").grid(row=row, column=0, sticky="w", padx=(0, 3))
                var = tk.StringVar(self, value="0")
                field = ttk.Spinbox(holder, textvariable=var, width=4, from_=0 if index >= 4 else -128,
                                    to=255 if index >= 4 else 127, increment=1, command=self.flush)
                field.grid(row=row, column=1, sticky="w", pady=1)
                field.bind("<Return>", lambda _, i=index: self.finish_axis(i))
                field.bind("<FocusOut>", lambda _, i=index: self.finish_axis(i))
                var.trace_add("write", lambda *_, i=index: self.axis_changed(i))
                self.axes.append(var)
                self.axis_fields.append(field)
        actions = ttk.Frame(self, style="Card.TFrame")
        actions.grid(row=4, column=0, columnspan=2, sticky="ew", pady=(3, 0))
        self.clear_button = ttk.Button(actions, text="Clear frame", command=lambda: self.edit(NEUTRAL, PAD_BUTTONS, 63))
        self.clear_button.pack(side="left")
        self.literal = tk.BooleanVar(self)
        self.literal_button = ttk.Checkbutton(actions, text="Edit shortcuts", variable=self.literal,
                                               command=self.toggle_literal)
        self.literal_button.pack(side="left", padx=(8, 0))
        self.help = tk.StringVar(self)
        hint = ttk.Label(self, textvariable=self.help, style="CardDim.TLabel", wraplength=230)
        hint.grid(row=5, column=0, columnspan=2, sticky="ew", pady=(5, 0))
        self.bind("<Configure>", lambda e: hint.configure(wraplength=max(1, e.width - 18)))
        self.clear_target()

    @staticmethod
    def button_label(name, held):
        label = "D " + SHORT_BUTTONS[name] if name in ("Left", "Up", "Down", "Right") else name
        return ("✓ " if held else "") + label

    def cancel_queue(self):
        if self.timer is not None:
            self.after_cancel(self.timer)
        self.timer = self.queued = None
        self.invalid_axes.clear()

    def clear_target(self):
        self.cancel_queue()
        self.pending.clear()
        self.key = None
        self.literal.set(False)
        self.editable = False
        self.effective = self.previous = NEUTRAL
        self.diagram.drag = None
        self.title.set("Frame inputs")
        self.refresh()

    def observe(self, key, name, pad, previous, *, editable=True, literal=False):
        if key != self.key or (self.editable and not editable):
            self.cancel_queue()
            self.pending.clear()
            self.diagram.drag = None
        self.key, self.name = key, name
        self.effective, self.previous = tuple(pad), tuple(previous)
        self.editable = editable
        if self.literal.get() != literal:
            self.literal.set(literal)
        self.title.set(f"P{key[3] + 1} {name}  ·  Frame {key[2]:,}")
        self.refresh()

    def current(self):
        pad = self.effective
        for values, buttons, axes in self.pending.values():
            pad = patch_pad(pad, values, buttons, axes)
        if self.queued:
            pad = patch_pad(pad, *self.queued)
        return pad

    def refresh(self):
        pad = self.current()
        self.filling = True
        try:
            for i, var in enumerate(self.axes):
                if i not in self.invalid_axes and var.get() != str(pad[i + 1]):
                    var.set(str(pad[i + 1]))
            if self.rendered_buttons != pad[0]:
                for name, mask in BUTTONS.items():
                    if self.rendered_buttons is not None and not ((pad[0] ^ self.rendered_buttons) & mask):
                        continue
                    held = bool(pad[0] & mask)
                    self.button_states[name].set(held)
                    self.button_widgets[name].configure(text=self.button_label(name, held))
                self.rendered_buttons = pad[0]
        finally:
            self.filling = False
        if self.controls_enabled != self.editable:
            self.controls_enabled = self.editable
            for button in self.button_widgets.values():
                button.configure(state="normal" if self.editable else "disabled")
            for w in (*self.axis_fields, self.literal_button, self.clear_button):
                w.state(["!disabled" if self.editable else "disabled"])
        if self.key:
            self.diagram.show(self.key[3], self.name, pad, self.previous)
            self.overlay.paint_editor_pad(self.key, self.name, pad, self.previous)
        if self.invalid_axes:
            msg = "Sticks accept −128 to 127. Triggers accept 0 to 255."
        elif not self.editable:
            msg = "Pause to edit this frame."
        elif self.literal.get():
            msg = "Tap ←, →, ↓ or Start to set its input. Hold ↓ to restore shortcuts."
        else:
            msg = "Click a lit button to release it. Drag either stick or enter its values below the controller."
        self.help.set(msg)

    def toggle(self, name):
        mask = BUTTONS[name]
        value = mask if self.button_states[name].get() else 0
        self.edit((value, *self.current()[1:]), mask, 0)

    def release(self, name):
        mask = BUTTONS[name]
        if self.current()[0] & mask:
            self.edit(NEUTRAL, mask, 0)

    def toggle_literal(self):
        if self.key and self.editable:
            owner, pid, frame, _ = self.key
            self.overlay.desk.send("literal_pad", owner=owner, pid=pid, frame=frame, enabled=self.literal.get())

    def axis_changed(self, i):
        if self.filling or not self.editable:
            return
        try:
            value = int(self.axes[i].get())
        except ValueError:
            value = None
        low, high = (0, 255) if i >= 4 else (-128, 127)
        if value is None or not low <= value <= high:
            self.invalid_axes.add(i)
            if self.queued:
                values, buttons, axes = self.queued
                axes &= ~(1 << i)
                self.queued = (values, buttons, axes) if buttons or axes else None
            self.refresh()
            return
        self.invalid_axes.discard(i)
        pad = list(self.current())
        pad[i + 1] = value
        self.edit(tuple(pad), 0, 1 << i, delay=170)

    def finish_axis(self, i):
        self.invalid_axes.discard(i)
        self.flush()
        self.refresh()
        return "break"

    def edit(self, pad, buttons, axes, *, delay=None):
        if not self.key or not self.editable:
            return
        self.invalid_axes.difference_update(i for i in range(6) if axes & (1 << i))
        if self.queued:
            values, prior_buttons, prior_axes = self.queued
            pad = patch_pad(values, pad, buttons, axes)
            buttons |= prior_buttons
            axes |= prior_axes
        self.queued = tuple(pad), buttons, axes
        if self.timer is not None:
            self.after_cancel(self.timer)
            self.timer = None
        # A drag only needs its newest position. Button edges always enter the queue immediately.
        if delay is None and not buttons:
            delay = 40
        if delay:
            self.timer = self.after(delay, self.flush)
            self.refresh()
        else:
            self.flush()

    def flush(self):
        if self.timer is not None:
            self.after_cancel(self.timer)
            self.timer = None
        if self.queued and self.key and self.editable:
            values, buttons, axes = self.queued
            self.queued = None
            self.serial += 1
            self.pending[self.serial] = values, buttons, axes
            self.refresh()
            owner, pid, frame, port = self.key
            self.overlay.desk.send("patch_inputs", owner=owner, pid=pid, frame=frame, port=port,
                                   pad=list(values), buttons=buttons, axes=axes, serial=self.serial)

    def result(self, error, params, engine):
        target = tuple(params.get(k) for k in ("owner", "pid", "frame", "port"))
        serial = params.get("serial")
        if self.key != target or serial not in self.pending:
            return
        del self.pending[serial]
        self.overlay.editor_state = None
        if (not error and engine.get("pads") and
                (engine.get("situation_id"), engine.get("pid"), engine.get("frame")) == target[:3]):
            self.effective = tuple(engine["pads"][target[3]])
            self.previous = tuple((engine.get("previous_pads") or engine["pads"])[target[3]])
        self.refresh()


class InputOverlay:
    def __init__(self, desk, surface):
        from frame_inputs import PadTelemetry

        self.desk, self.surface = desk, surface
        self.path = desk.session.data / "desk-inputs.json"
        saved = read_json(self.path, {})
        self.enabled = tk.BooleanVar(desk.root, value=saved.get("visible", True))
        self.states_enabled = tk.BooleanVar(desk.root, value=saved.get("states", True))
        self.native = NativeCards(surface)
        self.reader = PadTelemetry()
        self.cards = [PadDiagram(surface), PadDiagram(surface)]
        self.freeze_badge = FreezeBadge(surface)
        self.fighter_cards = [FighterCard(surface), FighterCard(surface)]
        for card in self.cards:
            card.bind("<Button-1>", lambda _, c=card: self.open_editor(c.port))
        self.editor = desk.mount_frame_editor(self)
        self.return_panel = "library"
        self.port = self.owner = self.geometry = self.last = None
        self.edit_route = None
        self.editor_state = None
        self.visible = False
        self.closed = False
        self.timer = desk.root.after(30, self.tick)

    def toggle(self):
        self.enabled.set(not self.enabled.get())
        self.set_enabled()

    def set_enabled(self):
        write_json(self.path, {"visible": self.enabled.get(), "states": self.states_enabled.get()})
        if not self.enabled.get():
            self.hide()
            if self.port is None:
                self.reader.close()
        self.sync_badge()

    def hide(self):
        if self.visible:
            for card in self.cards:
                card.place_forget()
            self.native.set_visible(bool(self.freeze_badge.mode))
            self.visible = False
            self.geometry = self.last = None

    def sync_badge(self):
        desk, surface = self.desk, self.surface
        engine = desk.state.get("engine") or {}
        mode = None
        if (desk.mode == "practice" and not desk.transition and not desk.pending_selection
                and desk.form is None and not desk.masked_actions and surface.visible and surface.current
                and engine.get("pid") == surface.current.pid and engine.get("situation_id") == desk.selected.get("id")
                and engine.get("ready") and (not engine.get("seeking") or engine.get("frame_transport"))):
            if engine.get("literal_pad"):
                mode = "literal"
            elif engine.get("frame_mode"):
                mode = "frozen"
            elif engine.get("paused") and not engine.get("play_on_show"):
                mode = "paused"
        badge = self.freeze_badge
        changed = mode != badge.mode
        width, height = surface.winfo_width(), surface.winfo_height()
        badge.show(mode, width, height)
        states = paused_fighters(engine) if mode and self.states_enabled.get() else ()
        geometry = fit_fighter_cards(width, height) if states else ()
        had_stats = self.fighter_cards[0].sample is not None
        for index, card in enumerate(self.fighter_cards):
            if geometry:
                card.show(states[index], geometry[index])
            else:
                card.hide()
        if changed:
            self.native.set_visible(bool(self.visible or mode))
        if mode and (changed or bool(geometry) != had_stats or not self.visible):
            self.raise_overlays()

    def raise_overlays(self):
        widgets = list(self.cards) if self.visible else []
        if self.freeze_badge.mode:
            widgets.append(self.freeze_badge)
        widgets.extend(card for card in self.fighter_cards if card.sample is not None)
        self.native.raise_cards(widgets)

    def paint_editor_pad(self, key, name, pad, previous):
        if self.visible and self.desk.panel.get() == "inputs" and self.owner == key[0] and self.port == key[3]:
            for card in self.cards:
                if card.port == self.port:
                    card.show(self.port, name, pad, previous)

    def sync_edit_port(self):
        desk = self.desk
        engine = desk.state.get("engine") or {}
        if not engine.get("ready") or engine.get("situation_id") != desk.selected.get("id"):
            return
        target = self.port if desk.panel.get() == "inputs" and self.owner == desk.selected.get("id") else None
        route = desk.selected.get("id"), engine.get("pid"), target
        if route == self.edit_route:
            return
        old, self.edit_route = self.edit_route, route
        # Parking clears the native editor override. Send a reset only when
        # closing this game's editor, so switching never waits for a no-op.
        if target is not None or (old and old[:2] == route[:2] and old[2] is not None):
            desk.send("edit_port", owner=route[0], pid=route[1], port=-1 if target is None else target)

    def close_editor(self):
        self.editor.flush()
        self.port = self.owner = None
        self.editor.clear_target()
        self.editor_state = None
        self.desk.hide_frame_editor(self.return_panel)

    def open_editor(self, port):
        desk = self.desk
        if desk.transition or desk.pending_selection or desk.form is not None:
            return
        active = self.source()
        if not active or port not in dict(active[1]):
            return
        if desk.panel.get() != "inputs":
            self.return_panel = desk.panel.get()
        same = (self.owner, self.port) == (desk.selected.get("id"), port)
        self.port, self.owner = port, desk.selected.get("id")
        if not same:
            self.editor.flush()
            self.editor.clear_target()
        state = desk.state.get("engine", {})
        if not state.get("paused"):
            desk.send("pause")
        elif active[4] and active[0].get("pads"):
            sample, players, _, pid, _ = active
            previous = sample.get("previous_pads") or sample["pads"]
            self.editor.observe((self.owner, pid, sample["frame"], port), dict(players)[port],
                                sample["pads"][port], previous[port], literal=bool(state.get("literal_pad")))
        desk.show_frame_editor()

    def source(self):
        desk = self.desk
        status = desk.state.get("engine") or {}
        engine = desk.session.engine
        if (
            not status.get("ready")
            or status.get("situation_id") != desk.selected.get("id")
            or not engine.proc
            or engine.proc.pid != status.get("pid")
            or not engine.directory
        ):
            return None
        state = self.reader.read(engine.directory) or status
        players = [
            (p["port"], p["character"])
            for p in sorted(status.get("participants", ()), key=lambda v: v["port"])
        ]
        live_port = status.get("armed_port", -1)
        if live_port < 0:
            live_port = status.get("takeover", -1)
        if live_port < 0:
            live_port = desk.state.get("settings", {}).get("port")
        if status.get("recording") and status.get("recording_port") is not None:
            live_port = status["recording_port"]
        if self.port is not None and desk.panel.get() == "inputs":
            live_port = self.port
        rebuilding = status.get("frame_edit_target")
        paused = bool(status.get("paused") and not status.get("seeking"))
        if rebuilding is not None and state.get("frame") == rebuilding:
            paused = True
        return state, players, live_port, status["pid"], paused

    def tick(self):
        self.timer = None
        if self.closed:
            return
        desk = self.desk
        try:
            self.sync_badge()
            self.sync_edit_port()
            if self.port is not None and self.owner != desk.selected.get("id"):
                self.close_editor()
            if (
                (not self.enabled.get() and self.port is None)
                or not self.surface.winfo_ismapped()
                or not self.surface.visible
                or desk.form is not None
                or desk.transition
                or desk.pending_selection
                or not desk.selected
            ):
                self.hide()
                return
            source = self.source()
            if source is None or not source[0].get("pads") or len(source[1]) < 2:
                self.hide()
                return
            state, players, live_port, pid, paused = source
            if pid is not None and paused and self.surface.visible:
                desk.practice.show_sampled_frame(pid, state["frame"])
            key = desk.selected["id"], pid, state["frame"], self.port
            previous = state.get("previous_pads") or state["pads"]
            literal = bool(desk.state.get("engine", {}).get("literal_pad"))
            if self.port in dict(players) and desk.panel.get() == "inputs":
                name = dict(players)[self.port]
                editor_state = (key, name, tuple(state["pads"][self.port]), tuple(previous[self.port]), paused, literal)
                if editor_state != self.editor_state:
                    self.editor_state = editor_state
                    self.editor.observe(key, name, editor_state[2], editor_state[3], editable=paused, literal=literal)
            else:
                self.editor_state = None
            if not self.enabled.get():
                self.hide()
                return
            geometry = fit_cards(self.surface.winfo_width(), self.surface.winfo_height())
            if not geometry:
                self.hide()
                return
            if geometry != self.geometry or not self.visible:
                for card, (x, y, w, h) in zip(self.cards, geometry):
                    card.place(x=x, y=y, width=w, height=h)
                self.geometry = geometry
                self.native.set_visible(True)
                self.visible = True
            self.raise_overlays()
            frame = state["frame"]
            current = (
                desk.selected["id"],
                frame,
                players,
                state["pads"],
                state.get("previous_pads"),
                live_port,
                pid,
                paused,
                self.port,
            )
            if self.last == current:
                return
            self.last = current
            previous = state.get("previous_pads") or state["pads"]
            for card, (port, name) in zip(self.cards, players):
                edited = self.port == port and desk.panel.get() == "inputs" and self.editor.key == key
                card.show(port, name, self.editor.current() if edited else state["pads"][port], previous[port])
        finally:
            if not self.closed:
                self.timer = desk.root.after(16 if self.visible or self.port is not None else 80, self.tick)

    def close(self):
        self.closed = True
        if self.timer is not None:
            self.desk.root.after_cancel(self.timer)
        self.hide()
        self.freeze_badge.show(None, 0, 0)
        for card in self.fighter_cards:
            card.hide()
        self.native.set_visible(False)
        self.reader.close()
