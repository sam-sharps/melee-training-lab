"""A frame-based replay timeline with separate playback and trim controls."""

from dataclasses import dataclass
import tkinter as tk
from tkinter import font, ttk
from preview_settings import elapsed_time


PAPER = "#f4f6f6"
INK = "#16283b"
TEAL = "#006f69"
MUTED = "#495e6e"
MARK = "#875516"
TRACK = "#b7c8cc"
UNLOCK = "#2062aa"
FORCE = "#7442a4"
FPS = 60


def _clamp(frame, first, last):
    return max(first, min(last, frame))


def _offset(frames):
    if not frames:
        return "0 s"
    seconds = f"{abs(frames) / FPS:.2f}".rstrip("0").rstrip(".")
    return f"{'−' if frames < 0 else '+'}{seconds} s"


@dataclass
class _Drag:
    part: str
    x: int
    original: int
    value: int
    axis: tuple[int, int]
    snapped: int | None = None
    active: bool = False


class ClipTimeline(tk.Canvas):
    """Notify on_scrub(frame, phase) or on_trim(edge, frame, phase).

    Drag phases are begin, drag, commit, cancel. Keys and menu items commit
    directly. Frame numbers are inclusive source frames. Updating the widget
    from the renderer never invokes the callbacks.
    """

    def __init__(self, parent, *, on_scrub, on_trim):
        super().__init__(parent, background=PAPER, borderwidth=0, highlightthickness=0,
                         width=160, takefocus=False)
        self.on_scrub, self.on_trim = on_scrub, on_trim
        self.enabled = self.full_game = False
        self.review = False
        self.moments = ()
        self.input_window = (None, None)
        self.first = self.last = self.marker = self.start = self.end = self.frame = 0
        self.preload_start = self.view_first = self.view_last = 0
        self.drag = None
        self.target = "playhead"
        self.menu_frame = 0
        self.label_font = font.Font(root=self, family="Segoe UI", size=9)
        line = self.label_font.metrics("linespace")
        self.grip = max(9, round(line * .7))
        self.scrub_y = line + 4
        self.trim_top = self.scrub_y + self.grip
        self.trim_bottom = self.trim_top + self.grip + 4
        self.label_y = self.trim_bottom + 2
        self.configure(height=self.label_y + line + 3)

        self.zoom_button = ttk.Button(self, text="Full game", width=12, command=self.toggle_zoom)
        self.zoom_button.place(relx=1, rely=.5, x=-1, anchor="e")
        self.zoom_button.state(["disabled"])
        self.menu = tk.Menu(self, tearoff=False)
        self.menu.add_command(label="Set start here", command=lambda: self._mark("start"))
        self.menu.add_command(label="Set end here", command=lambda: self._mark("end"))

        self.bind("<Configure>", lambda _: self._paint())
        self.bind("<ButtonPress-1>", self._press)
        self.bind("<B1-Motion>", self._motion)
        self.bind("<ButtonRelease-1>", self._release)
        self.bind("<Button-3>", self._context)
        if self.tk.call("tk", "windowingsystem") == "aqua":
            self.bind("<Button-2>", self._context)
            self.bind("<Control-Button-1>", self._context)
        self.bind("<Motion>", self._hover)
        self.bind("<Leave>", lambda _: self.configure(cursor=""))
        self.bind("<Escape>", self._escape)
        self.bind("<FocusIn>", lambda _: self._paint())
        self.bind("<FocusOut>", lambda _: self._paint())
        self.bind("<Tab>", lambda _: self._tab(1))
        self.bind("<Shift-Tab>", lambda _: self._tab(-1))
        if self.tk.call("tk", "windowingsystem") == "x11":
            self.bind("<ISO_Left_Tab>", lambda _: self._tab(-1))
        for key, sign in (("Left", -1), ("Right", 1)):
            self.bind(f"<{key}>", lambda _, n=sign: self._nudge(n))
            self.bind(f"<Shift-{key}>", lambda _, n=sign: self._nudge(n * FPS))
        for key in ("Home", "End"):
            self.bind(f"<{key}>", lambda _, k=key: self._jump(k))
            self.bind(f"<Control-{key}>", lambda _, k=key: self._jump(k, whole_game=True))
        self.bind("<MouseWheel>", self._wheel)
        if tk.TkVersion >= 9:
            self.bind("<TouchpadScroll>", self._touchpad)
        self.bind("<Shift-F10>", self._keyboard_menu)

    def set_range(self, first, last, marker, start, end, *, preload_start=None, review=False, moments=()):
        first, last = int(first), max(int(first), int(last))
        marker = _clamp(int(marker), first, last)
        start = _clamp(int(start), first, last)
        end = _clamp(int(end), start, last)
        preload = _clamp(start - 3 * FPS if preload_start is None else int(preload_start), first, start)
        moments = tuple(moments) if review else ()
        if (self.enabled and (first, last, marker, start, end, preload, review, moments) ==
                (self.first, self.last, self.marker, self.start, self.end, self.preload_start,
                 self.review, self.moments)):
            return
        self.review, self.moments = review, moments
        if not self.enabled or (first, last, marker) != (self.first, self.last, self.marker):
            self.drag = None
            self.full_game = False
            self.target = "playhead"
            self.frame = start
            self.menu.unpost()
        if not self.enabled:
            self.configure(takefocus=True)
        self.enabled = True
        self.first, self.last, self.marker = first, last, marker
        self.start, self.end, self.preload_start = start, end, preload
        self.frame = _clamp(self.frame, first, last)
        if self.drag is None:
            self._set_view()
        self._paint()

    def set_input_window(self, unlock, force):
        """Show the optional input and automatic takeover frames in match time."""
        if self.input_window != (unlock, force):
            self.input_window = unlock, force
            if self.enabled:
                self._paint()

    def set_position(self, frame):
        frame = _clamp(int(frame), self.first, self.last)
        if frame != self.frame:
            was_visible = self.view_first <= self.frame <= self.view_last
            self.frame = frame
            # Follow a cursor leaving the clip view. If the user deliberately
            # zooms back to the clip while playback is elsewhere, keep it there.
            if self.enabled and not self.drag and was_visible and not self.view_first <= frame <= self.view_last:
                self.full_game = True
                self._set_view()
                self._paint()
            else:
                self._playhead()

    def clear(self):
        self.drag = None
        self.input_window = (None, None)
        self.enabled = self.full_game = False
        self.configure(takefocus=False, cursor="")
        self.menu.unpost()
        self.zoom_button.configure(text="Full game")
        self.zoom_button.state(["disabled"])
        self.delete("all")

    def _set_view(self, *, keep_axis=False):
        mark_in_clip = _clamp(self.marker, self.start, self.end)
        focused_end = min(self.last, max(self.end + 3 * FPS, mark_in_clip + 12 * FPS))
        game = self.first, self.last
        clip = self.preload_start, focused_end
        if not keep_axis:
            self.view_first, self.view_last = game if self.full_game else clip
        # The first trim of a full replay can make zoom possible. Keep the
        # handle where it was released and offer the newly available view.
        showing_game = (self.view_first, self.view_last) == game
        self.full_game = showing_game and clip != game
        self.zoom_button.configure(text="Zoom to clip" if self.full_game else "Full game")
        self.zoom_button.state(["disabled" if showing_game and clip == game else "!disabled"])

    def toggle_zoom(self):
        if self.enabled and self.drag is None:
            self.full_game = not self.full_game
            self._set_view()
            self._paint()

    def _axis(self):
        left = self.grip + 5
        right = self.winfo_width() - self.zoom_button.winfo_reqwidth() - self.grip - 10
        return left, max(left + 1, right)

    def frame_x(self, frame):
        left, right = self._axis()
        span = self.view_last - self.view_first
        if not span:
            return (left + right) / 2
        return left + (right - left) * (_clamp(frame, self.view_first, self.view_last) - self.view_first) / span

    def frame_at(self, x, *, axis=None):
        left, right = axis or self._axis()
        fraction = (_clamp(x, left, right) - left) / (right - left)
        return self.view_first + round(fraction * (self.view_last - self.view_first))

    def _value(self, part):
        if self.drag and self.drag.active and (self.drag.part == part or part == "playhead"):
            return self.drag.value
        return self.frame if part == "playhead" else getattr(self, part)

    def handle_point(self, edge):
        x = self.frame_x(self._value(edge))
        offset = -self.grip / 2 if edge == "start" else self.grip / 2
        return round(x + offset), (self.trim_top + self.trim_bottom) // 2

    def _part_at(self, x, y):
        if self.trim_top - 3 <= y <= self.trim_bottom + 4:
            candidates = [(abs(x - self.handle_point(edge)[0]), edge) for edge in ("start", "end")]
            distance, edge = min(candidates)
            if distance <= self.grip / 2 + 4:
                return edge
        return "playhead"

    def _bounded(self, part, value):
        lower = self.start if part == "end" else self.first
        upper = self.end if part == "start" else self.last
        return _clamp(value, lower, upper)

    def _notify(self, part, value, phase):
        if part == "playhead":
            self.on_scrub(value, phase)
        else:
            self.on_trim(part, value, phase)

    def _snap(self, x, y):
        if y < self.scrub_y and self.review:
            nearby = [(abs(x - self.frame_x(frame)), frame) for frame in self.moments
                      if self.view_first <= frame <= self.view_last]
            if nearby and min(nearby)[0] <= 5:
                return min(nearby)[1]
        # One pixel can represent dozens of frames in Full game. Grabbing
        # the visible pin should preserve the exact frame under inspection.
        if self.view_first <= self.frame <= self.view_last:
            distance = abs(x - round(self.frame_x(self.frame)))
            if ((distance == 0 and self.scrub_y <= y <= self.trim_bottom)
                    or (distance <= 5 and self.scrub_y - 7 <= y < self.scrub_y)):
                return self.frame
        if y < self.scrub_y and not self.review:
            label = self.bbox("marker_label")
            if label and label[0] <= x <= label[2] and label[1] <= y <= label[3]:
                return self.marker
        return None

    def _press(self, event):
        if not self.enabled:
            return "break"
        self.focus_set()
        part = self.target = self._part_at(event.x, event.y)
        original = self._value(part)
        scrub = part == "playhead"
        snapped = self._snap(event.x, event.y) if scrub else None
        value = original
        if scrub:
            value = self.frame_at(event.x) if snapped is None else snapped
        self.drag = _Drag(part, event.x, original, value, self._axis(), snapped, active=scrub)
        self._paint()
        if scrub:
            self._notify(part, value, "begin")
        return "break"

    def _drag_value(self, x):
        drag = self.drag
        left, right = drag.axis
        if drag.part == "playhead" and (drag.snapped is None or (x != drag.x and not left < x < right)):
            return self.frame_at(x, axis=drag.axis)
        # Keep the frame under the tip. The mouse can grab anywhere on the
        # grip or playhead pin and the window can resize before release.
        delta = round((x - drag.x) * (self.view_last - self.view_first) / (right - left))
        anchor = drag.original if drag.snapped is None else drag.snapped
        visible_frame = _clamp(anchor + delta, self.view_first, self.view_last)
        return self._bounded(drag.part, visible_frame)

    def _motion(self, event):
        if self.drag:
            value = self._drag_value(event.x)
            if value != self.drag.value:
                if not self.drag.active:
                    # A click selects a trim handle for the arrow keys. Only
                    # moving the handle should pause and seek to that edge.
                    self.drag.active = True
                    self._notify(self.drag.part, self.drag.original, "begin")
                self.drag.value = value
                self._paint()
                self._notify(self.drag.part, value, "drag")
        return "break"

    def _release(self, event):
        self._motion(event)
        if self.drag:
            drag = self.drag
            try:
                # Keep this lens while the parent applies the new range, so
                # the handle stays at the pixel where the user released it.
                if drag.active:
                    self._notify(drag.part, drag.value, "commit")
            finally:
                if self.drag is drag:
                    self.drag = None
                    if drag.active and drag.part != "playhead":
                        self._set_view(keep_axis=True)
                    self._paint()
        return "break"

    def cancel_drag(self, *, notify=False):
        if self.drag:
            drag, self.drag = self.drag, None
            if notify and drag.active:
                self._notify(drag.part, drag.original, "cancel")
            self._paint()

    def _escape(self, _):
        self.cancel_drag(notify=True)
        return "break"

    def _hover(self, event):
        if self.enabled and not self.drag:
            cursor = "sb_h_double_arrow" if self._part_at(event.x, event.y) != "playhead" else "hand2"
            self.configure(cursor=cursor)

    def _menu_at(self, frame, root_x, root_y):
        if self.enabled and not self.drag:
            self.menu_frame = frame
            try:
                self.menu.tk_popup(root_x, root_y)
            finally:
                self.menu.grab_release()
        return "break"

    def _context(self, event):
        frame = self._snap(event.x, event.y)
        if frame is None:
            frame = self.frame_at(event.x)
        return self._menu_at(frame, event.x_root, event.y_root)

    def _keyboard_menu(self, _):
        return self._menu_at(self.frame, self.winfo_rootx() + round(self.frame_x(self.frame)),
                             self.winfo_rooty() + self.scrub_y)

    def _mark(self, part):
        self.target = part
        self._notify(part, self.menu_frame, "commit")
        self._paint()

    def _tab(self, step):
        if self.enabled:
            targets = ("playhead", "start", "end")
            idx = targets.index(self.target) + step
            self.target = targets[idx % len(targets)]
            self._paint()
            if 0 <= idx < len(targets):
                return "break"
        return None

    def _nudge(self, amount):
        if self.enabled and not self.drag:
            current = self._value(self.target)
            frame = self._bounded(self.target, current + amount)
            if frame != current:
                self._notify(self.target, frame, "commit")
        return "break"

    def _jump(self, key, *, whole_game=False):
        if self.enabled and not self.drag:
            first, last = self.first, self.last
            if self.target == "playhead" and not whole_game:
                first, last = self.start, self.end
            self._notify(self.target, self._bounded(self.target, first if key == "Home" else last), "commit")
        return "break"

    def _wheel(self, event):
        # A conventional wheel notch moves one second. Fine scrolling uses
        # frames so a stream of tiny events won't jump back to the beginning.
        delta = -event.delta
        if abs(delta) >= 120:
            delta = round(delta * FPS / 120)
        return self._scroll(delta)

    def _touchpad(self, event):
        dx, dy = self.tk.call("tk::PreciseScrollDeltas", event.delta)
        return self._scroll(-dx if abs(dx) > abs(dy) else -dy)

    def _scroll(self, delta):
        if self.enabled and not self.drag and delta:
            if self.target != "playhead":
                self.target = "playhead"
                self._paint()
            self._nudge(delta)
        return "break"

    def _draw_input_window(self):
        # Separate nearby icons, keeping the indicator lines on the exact
        # frames even when the two rules start on the same frame.
        marks = sorted((self.frame_x(frame), kind) for kind, frame in enumerate(self.input_window)
                       if frame is not None and self.view_first <= frame <= self.view_last)
        centers = [x for x, _ in marks]
        radius = max(4, self.grip // 2)
        gap = 2 * radius + 8
        if len(centers) == 2 and centers[1] - centers[0] < gap:
            center = sum(centers) / 2
            centers = [center - gap / 2, center + gap / 2]
        for (x, force), cx in zip(marks, centers):
            ink, tag = (FORCE, "force") if force else (UNLOCK, "unlock")
            self.create_line(cx, radius*2+1, x, self.scrub_y, x, self.trim_bottom,
                             fill=ink, tags=tag + "_line")
            # The icons fit in the existing row above the scrubber.
            y, r = radius + 1, radius
            if force:
                self.create_line(cx-r, y, cx+r-2, y, width=2, fill=ink, tags=tag)
                self.create_line(cx-1, y-r+2, cx+r-2, y, cx-1, y+r-2,
                                 width=2, fill=ink, tags=tag)
                self.create_line(cx+r+1, y-r, cx+r+1, y+r, width=2, fill=ink, tags=tag)
            else:
                self.create_arc(cx-r+2, y-r, cx+r+2, y+r, start=20, extent=160,
                                style="arc", outline=ink, width=2, tags=tag)
                self.create_rectangle(cx-r, y, cx+r, y+r+1, fill=ink, outline="", tags=tag)
                self.create_line(cx, y+1, cx, y+r-1, fill=PAPER, width=2, tags=tag)
        return centers

    def _paint(self):
        self.delete("all")
        if not self.enabled:
            return
        left, right = self._axis()
        y = self.scrub_y
        start, end = self._value("start"), self._value("end")
        a, b = self.frame_x(start), self.frame_x(end)
        self.create_line(left, y, right, y, fill=TRACK, width=3, capstyle="round")
        self.create_line(a, y, b, y, fill=TEAL, width=3)
        self.create_rectangle(left, self.trim_top, right, self.trim_bottom,
                              fill="#e5ecec", outline="#c5d2d3")
        self.create_rectangle(a, self.trim_top, b, self.trim_bottom,
                              fill="#91d4c9", outline=TEAL, tags="clip")
        centers = self._draw_input_window()
        for frame in self.moments:
            if self.view_first <= frame <= self.view_last:
                x = self.frame_x(frame)
                self.create_polygon(x-4, y-9, x+4, y-9, x, y-3, fill=MARK, outline=MARK)
        if not self.review and self.view_first <= self.marker <= self.view_last:
            x = self.frame_x(self.marker)
            pad = self.grip // 2 + 7
            top = y - 5 if any(abs(cx-x) < pad for cx in centers) else 1
            self.create_line(x, top, x, self.trim_bottom, fill=MARK, dash=(2, 2), tags="marker")
            width = self.label_font.measure("Mark") + 2
            before, after = x-3, x+3
            for cx in centers:
                if after - pad < cx < after + width + pad:
                    after = cx + pad
            for cx in reversed(centers):
                if before - width - pad < cx < before + pad:
                    before = cx - pad
            left_side = after + width > right or (before - width >= left and x - before < after - x)
            anchor = "ne" if left_side else "nw"
            self.create_text(before if left_side else after, 0, text="Mark",
                             anchor=anchor, fill=MARK, font=self.label_font, tags=("marker", "marker_label"))
        for edge, x, side in (("start", a, -1), ("end", b, 1)):
            top, bottom = self.trim_top - 2, self.trim_bottom + 2
            outer = x + side * self.grip
            focused = self.focus_get() == self and self.target == edge
            self.create_polygon(x, top, outer - side * 2, top, outer, top + 2,
                                outer, bottom - 2, outer - side * 2, bottom, x, bottom,
                                fill=INK if focused else TEAL, outline=INK,
                                tags=edge + "_handle")
            self.create_line(outer - side * self.grip / 2, top + 4,
                             outer - side * self.grip / 2, bottom - 4,
                             fill="white", tags=edge + "_handle")
        timing = elapsed_time if self.review else _offset
        start_label = f"Start {timing(start - self.marker)}"
        end_label = f"End {timing(end - self.marker)}"
        start_w, end_w = (self.label_font.measure(t) for t in (start_label, end_label))
        if right - left >= start_w + end_w + 4:
            a_label = _clamp(a - start_w / 2, left, right - start_w - end_w - 4)
            b_label = _clamp(b - end_w / 2, a_label + start_w + 4, right - end_w)
            for label, x in ((start_label, a_label), (end_label, b_label)):
                self.create_text(x, self.label_y, text=label, anchor="nw", font=self.label_font, fill=MUTED)
        self.create_line(0, 0, 0, 0, fill=INK, width=2, tags="playhead")
        self.create_polygon(0, 0, 1, 1, 2, 0, fill=INK, outline=PAPER, tags="playhead_pin")
        self._playhead()

    def _playhead(self):
        frame = self._value("playhead")
        visible = self.enabled and self.view_first <= frame <= self.view_last
        self.itemconfigure("playhead", state="normal" if visible else "hidden")
        self.itemconfigure("playhead_pin", state="normal" if self.enabled else "hidden")
        x, y = self.frame_x(frame), self.scrub_y
        if visible:
            self.coords("playhead", x, y - 5, x, self.trim_bottom)
            self.coords("playhead_pin", x - 5, y - 7, x + 5, y - 7, x + 5, y - 4,
                        x, y + 2, x - 5, y - 4)
        elif self.enabled:
            # Zooming back to the clip preserves an inspected frame elsewhere
            # in the game. An outward caret shows which side it is on.
            side = -1 if frame < self.view_first else 1
            self.coords("playhead_pin", x + side * 4, y, x - side * 4, y - 5, x - side * 4, y + 5)
        if self.target == "playhead" and self.focus_get() == self:
            self.itemconfigure("playhead_pin", outline="#2274aa", width=2)
