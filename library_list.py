"""A single-selection situation list with a title and up to two detail lines."""

import tkinter as tk


def _fit(text, font, width):
    if font.measure(text) <= width:
        return text
    if font.measure("…") > width:
        return ""
    low, high = 0, len(text)
    while low < high:
        middle = (low + high + 1) // 2
        if font.measure(text[:middle] + "…") <= width:
            low = middle
        else:
            high = middle - 1
    return text[:low].rstrip() + "…"


class LibraryList(tk.Canvas):
    """Keep the library's Treeview row IDs and paint just the visible rows."""

    def __init__(self, parent, *, font, heading_font):
        self.font, self.heading_font = font, heading_font
        self._line = font.metrics("linespace")
        self._title = heading_font.metrics("linespace")
        self.row_height = self._title + 2 * self._line + 12
        super().__init__(parent, width=240, height=10 * self.row_height, background="white",
                         borderwidth=0, highlightthickness=0, takefocus=True, yscrollincrement=1)
        self._rows = []
        self._labels = {}
        self._titled = set()
        self._selected = self._focus = ""
        self._count = 0
        self._height = 0
        self._paint_job = None
        self.bind("<Configure>", self._resize)
        self.bind("<FocusIn>", self._refresh)
        self.bind("<FocusOut>", self._refresh)
        self.bind("<Button-1>", self._click)
        for key in ("Up", "Down", "Home", "End", "Prior", "Next", "Return"):
            self.bind(f"<{key}>", self._navigate)
        self.bind("<MouseWheel>", self._wheel)
        if tk.TkVersion >= 9:
            self.bind("<TouchpadScroll>", self._touchpad)

    def destroy(self):
        if self._paint_job is not None:
            self.after_cancel(self._paint_job)
        super().destroy()

    def insert(self, parent, index, *, iid, values, tags=()):
        """Rows tagged `titled` stand out from the ones named after their fighters."""
        self._rows.append(iid)
        self._labels[iid] = values[0]
        if "titled" in tags:
            self._titled.add(iid)
        self._refresh()
        return iid

    def delete(self, *items):
        removed = set(items)
        self._rows = [row for row in self._rows if row not in removed]
        self._titled -= removed
        for key in removed:
            self._labels.pop(key, None)
        self.selection_remove(*items)
        self._refresh()

    def exists(self, iid):
        return iid in self._labels

    def get_children(self):
        return tuple(self._rows)

    def set(self, iid, column, value=None):
        if value is None:
            return self._labels[iid]
        if self._labels[iid] != value:
            self._labels[iid] = value
            self._refresh()

    def focus(self, item=None):
        if item is None:
            return self._focus
        self._focus = item
        self._refresh()

    def selection(self):
        return (self._selected,) if self._selected else ()

    def selection_set(self, iid):
        self._selected = self._focus = iid
        self._refresh()

    def selection_remove(self, *items):
        if self._selected in items:
            self._selected = ""
        if self._focus in items:
            self._focus = ""
        self._refresh()

    def identify_row(self, y):
        i = int(self.canvasy(y) // self.row_height)
        return self._rows[i] if 0 <= i < len(self._rows) else ""

    def bbox(self, iid, column=None):
        if not self.exists(iid):
            return ()
        y = self._rows.index(iid) * self.row_height - int(self.canvasy(0))
        if y >= self.winfo_height() or y <= -self.row_height:
            return ()
        return 0, y, self.winfo_width(), self.row_height

    def view_anchor(self):
        """The row to hold still while others are added or removed: the selection if it's on screen, or the top row."""
        top, height = int(self.canvasy(0)), self.winfo_height()
        index = self._rows.index(self._selected) if self._selected in self._labels else -1
        y = index * self.row_height - top
        if index < 0 or y <= -self.row_height or y >= height:
            index = min(top // self.row_height, len(self._rows) - 1)
            y = index * self.row_height - top
        return (self._rows[index], y) if index >= 0 else None

    def restore_view(self, anchor):
        self._sync_region()
        if anchor and anchor[0] in self._labels:
            y = self._rows.index(anchor[0]) * self.row_height - int(self.canvasy(0))
            self._scroll_pixels(y - anchor[1])

    def _sync_region(self):
        if self._count != len(self._rows):
            self._count = len(self._rows)
            self.configure(scrollregion=(0, 0, 1, self.row_height * self._count))

    def yview(self, *args):
        self._sync_region()
        if args:
            self._refresh()
            if args[0] == "scroll" and args[2] == "units":
                args = "scroll", int(args[1]) * self.row_height, "units"
        return super().yview(*args)

    def yview_moveto(self, fraction):
        self.yview("moveto", fraction)

    def yview_scroll(self, number, what):
        self.yview("scroll", number, what)

    def _scroll_pixels(self, pixels):
        self._sync_region()
        super().yview_scroll(pixels, "units")
        self._refresh()
        return "break"

    def _wheel(self, event):
        delta = -event.delta
        if abs(delta) >= 120:
            delta = round(delta * self.row_height * 3 / 120)
        return self._scroll_pixels(delta)

    def _touchpad(self, event):
        _, dy = self.tk.call("tk::PreciseScrollDeltas", event.delta)
        return self._scroll_pixels(-dy)

    def see(self, iid):
        if not self.exists(iid):
            return
        self._sync_region()
        y = self._rows.index(iid) * self.row_height - int(self.canvasy(0))
        height = max(self.row_height, self.winfo_height())
        if y < 0:
            self._scroll_pixels(y)
        elif y + self.row_height > height:
            self._scroll_pixels(y + self.row_height - height)

    def _resize(self, event):
        # Keep a previously visible selection on screen as the sidebar shrinks.
        # If the user scrolled away from the selection, leave their place alone.
        if self._selected and event.height < self._height:
            y = self._rows.index(self._selected) * self.row_height - int(self.canvasy(0))
            if 0 <= y and y + self.row_height <= self._height:
                self.see(self._selected)
        self._height = event.height
        self._refresh()

    def _pick(self, iid):
        if iid:
            changed = iid != self._selected
            self.selection_set(iid)
            self.see(iid)
            if changed:
                self.event_generate("<<TreeviewSelect>>")
        return "break"

    def _click(self, event):
        self.focus_set()
        return self._pick(self.identify_row(event.y))

    def _navigate(self, event):
        if not self._rows:
            return "break"
        last = len(self._rows) - 1
        page = max(1, self.winfo_height() // self.row_height - 1)
        index = self._rows.index(self._focus) if self._focus else -1
        target = {"Up": index - 1, "Down": index + 1, "Home": 0, "End": last,
                  "Prior": index - page, "Next": index + page, "Return": index}[event.keysym]
        return self._pick(self._rows[max(0, min(last, target))])

    def _refresh(self, event=None):
        if self._paint_job is None:
            self._paint_job = self.after_idle(self._paint)

    def _paint(self):
        self._paint_job = None
        self._sync_region()
        super().delete("all")
        w, h = self.winfo_width(), self.row_height
        top = int(self.canvasy(0))
        first = max(0, top // h)
        end = min(len(self._rows), (top + self.winfo_height() + h - 1) // h)
        focused = self.focus_get() == self
        for i in range(first, end):
            key, y = self._rows[i], i * h
            selected = key == self._selected
            if selected:
                self.create_rectangle(0, y, w, y+h, fill="#e0f2ef", outline="", tags="selected")
                self.create_rectangle(0, y, 3, y+h, fill="#006f69", outline="")
            self.create_line(0, y+h-1, w, y+h-1, fill="#e4ebeb")
            if focused and key == self._focus:
                self.create_rectangle(0, y, w-1, y+h-1, outline="#006f69", tags="focus")
            lines = self._labels[key].rstrip("\n").split("\n")[:3]
            first_line = self._title if key in self._titled else self._line
            text_y = y + (h - first_line - (len(lines) - 1) * self._line) // 2
            for line, text in enumerate(lines):
                titled = not line and key in self._titled
                font = self.heading_font if titled else self.font
                color = "#005b59" if selected and not line else "#16283b" if titled else "#495e6e"
                self.create_text(10, text_y, text=_fit(text, font, w-20), font=font, fill=color,
                                 anchor="nw", tags="detail" if line else "heading")
                text_y += self._line if line else first_line
