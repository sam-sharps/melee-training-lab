"""Compare and combine the two saved input tracks of a Melee situation."""
from contextlib import closing
import sqlite3
import tkinter as tk
from tkinter import ttk


# Each fighter has an independent sequence. Original is always neutral grey.
TRACK_COLORS = ("#e7ecef", "#cceae0", "#dedcf5", "#f7e3bd", "#d2e6f7", "#f6d8db", "#e4edca")


def track_numbers(data, matrix):
    """Give each verified digest a durable, family-local number, even after its first donor is deleted."""
    root = matrix["root_id"]
    versions = matrix["versions"]
    original = next((v["recordings"] for v in versions if v["id"] == root), {})
    tracks = dict.fromkeys((int(port), digest) for version in versions if not version.get("reason")
                          for port, digest in version["recordings"].items() if digest)
    numbers = {(p, digest): 0 for p, digest in tracks if digest == original.get(str(p))}
    if len(numbers) == len(tracks):
        return numbers
    with closing(sqlite3.connect(data / "recording-labels.sqlite3", timeout=.5)) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS labels (family TEXT, port INTEGER, digest TEXT, number INTEGER,"
                   " PRIMARY KEY(family, port, digest), UNIQUE(family, port, number))")
        for port, digest in tracks:
            if (port, digest) in numbers:
                continue
            db.execute("INSERT OR IGNORE INTO labels SELECT ?, ?, ?, COALESCE(MAX(number), 0) + 1"
                       " FROM labels WHERE family=? AND port=?", (root, port, digest, root, port))
            numbers[port, digest] = db.execute("SELECT number FROM labels WHERE family=? AND port=? AND digest=?",
                                               (root, port, digest)).fetchone()[0]
    return numbers


def track_name(number):
    return f"Take {number}" if number else "Original"


class RecordingPicker(ttk.Frame):
    def __init__(self, desk, bind_scrolling):
        super().__init__(desk.workspace, style="Card.TFrame")
        self.desk, self.bind_scrolling = desk, bind_scrolling
        self.identity = desk.selected["id"]
        self.resume_pid = None
        self.matrix = None
        self.saving = False
        self.ports = []
        self.donors, self.buttons, self.open_buttons = {}, {}, {}
        desk.form = self
        desk.practice.screen.conceal()
        self.grid(row=0, column=0, rowspan=5, sticky="nsew")
        self.tkraise()
        self._layout_job = None
        self._first_reveal = False
        self._table_size = None
        self._chosen_cell = None
        # Pack always shrinks a requested width to its current cavity. This keeps
        # a rapid Windows restore/resize independent of stale Configure events.
        self.pack_propagate(False)
        content = ttk.Frame(self, style="Card.TFrame", width=880)
        content.pack(expand=True, fill="y", padx=14, pady=12)
        content.grid_propagate(False)
        content.columnconfigure(0, weight=1)
        content.rowconfigure(2, weight=1)
        head = ttk.Frame(content, style="Card.TFrame")
        head.grid(row=0, column=0, sticky="ew")
        head.columnconfigure(0, weight=1)
        ttk.Label(head, text="Pair recordings", style="Library.TLabel").grid(row=0, column=0, sticky="w")
        self.close_button = ttk.Button(head, text="Back to game", command=self.cancel)
        self.close_button.grid(row=0, column=1, sticky="e")
        self.help_text = ttk.Label(content, style="CardDim.TLabel", justify="left")
        self.help_text.grid(row=1, column=0, sticky="ew", pady=(5, 10))
        self.update_guidance()

        # The header and form stay outside the scrollable rows. Empty space
        # belongs below the form when all the rows fit.
        self.body = ttk.Frame(content, style="Card.TFrame")
        self.body.grid(row=2, column=0, sticky="nsew")
        self.columns = ttk.Frame(self.body, style="Card.TFrame")
        self.columns.place(x=0, y=0, relwidth=1)
        self.canvas = tk.Canvas(self.body, bg="white", highlightthickness=0, width=1, height=1)
        self.bar = ttk.Scrollbar(self.body, orient="vertical", command=self.canvas.yview)
        self.canvas.configure(yscrollcommand=self.bar.set)
        self.canvas.bind("<Configure>", self.reveal_after_resize)
        self.table = ttk.Frame(self.canvas, style="Card.TFrame")
        self._table_window = self.canvas.create_window(0, 0, anchor="nw", window=self.table)
        self.actions = ttk.Frame(self.body, style="Card.TFrame")
        self.actions.place(x=0, y=0, relwidth=1)
        self.actions.columnconfigure(0, weight=1)
        for widget in (self.body, self.table, self.columns, self.actions):
            widget.bind("<Configure>", self.schedule_layout)
        self.summary = tk.StringVar(self)
        self.message = tk.StringVar(self, value="Reading saved recordings…")
        self.footer = ttk.Frame(self.actions, style="Card.TFrame")
        self.footer.grid(row=0, column=0, sticky="ew", pady=(8, 0))
        self.footer.columnconfigure(0, weight=1)
        ttk.Separator(self.footer).grid(row=0, column=0, columnspan=2, sticky="ew", pady=(0, 8))
        ttk.Label(self.footer, text="New variation", style="Section.TLabel").grid(row=1, column=0, sticky="w")
        summary = ttk.Label(self.footer, textvariable=self.summary, style="Card.TLabel", justify="left")
        summary.grid(row=2, column=0, columnspan=2, sticky="w", pady=(2, 6))
        ttk.Label(self.footer, text="Name", style="Card.TLabel").grid(row=3, column=0, sticky="w")
        self.title = tk.StringVar(self)
        self.name = ttk.Entry(self.footer, textvariable=self.title, width=14)
        self.name.grid(row=4, column=0, sticky="ew", pady=(2, 0))
        self.name.bind("<Return>", self.submit)
        self.title.trace_add("write", lambda *_: self.update_save())
        self.save_button = ttk.Button(self.footer, text="Save and open", style="Accent.TButton", command=self.submit)
        self.save_button.grid(row=4, column=1, sticky="e", padx=(8, 0))
        self.footer.grid_remove()
        notice = ttk.Label(self.actions, textvariable=self.message, style="CardDim.TLabel")
        notice.grid(row=1, column=0, sticky="ew", pady=(5, 0))
        self.retry_button = ttk.Button(self.actions, text="Read recordings again", command=self.request)
        self.retry_button.grid(row=2, column=0, sticky="w", pady=(4, 0))
        self.retry_button.grid_remove()

        def wrap_copy(_event):
            width = max(1, content.winfo_width() - 8)
            for label in (self.help_text, notice, summary):
                self.wrap_text(label, width)

        content.bind("<Configure>", wrap_copy)
        self.close_button.focus_set()

    @staticmethod
    def wrap_text(widget, width):
        width = max(1, width)
        if str(widget.cget("wraplength")) != str(width):
            widget.configure(wraplength=width)

    def update_guidance(self):
        text = "Choose one recording per fighter. ✓ marks your choice. = marks the same inputs on the same frames."
        if self.desk.state.get("has_practice_attempt") or self.desk.state.get("engine", {}).get("modified_attempt"):
            text += " Save your current take as a variation to use it here."
        elif self.matrix and len(self.matrix["versions"]) == 1 and self.matrix["versions"][0]["recordings"]:
            text += " Save an edited take in the game to add another recording."
        self.help_text.configure(text=text)

    def schedule_layout(self, _event=None):
        if self._layout_job is None:
            self._layout_job = self.after(0, self.fit_table)

    def fit_table(self):
        self._layout_job = None
        width, height = self.body.winfo_width(), self.body.winfo_height()
        if width <= 1 or height <= 1:
            return
        header = self.columns.winfo_reqheight()
        available = max(1, height - header - self.actions.winfo_reqheight())
        rows = max(1, self.table.winfo_reqheight())
        viewport = min(rows, available)
        bar_width = self.bar.winfo_reqwidth() if rows > viewport else 0
        # Use the actual bounds on every resize. Only the rows scroll; neither
        # the viewport nor an old window size contributes a minimum to the form.
        size = (width, header, viewport, bar_width, rows)
        if size != self._table_size:
            self._table_size = size
            content_width = max(1, width - bar_width)
            self.columns.place_configure(width=-bar_width)
            self.canvas.place(x=0, y=header, relwidth=1, width=-bar_width, height=viewport)
            if bar_width:
                self.bar.place(relx=1, anchor="ne", y=header, width=bar_width, height=viewport)
            else:
                self.bar.place_forget()
            self.actions.place_configure(y=header + viewport)
            self.canvas.itemconfigure(self._table_window, width=content_width)
            self.canvas.configure(scrollregion=(0, 0, content_width, rows))
            self.reveal_after_resize()

        current = self.open_buttons.get(self.identity)
        if self._first_reveal and current is not None and current.winfo_viewable():
            self._first_reveal = False
            self.reveal_cell(current, viewport, rows)
            if self.focus_get() is self.close_button:
                current.focus_set()

    def reveal_after_resize(self, _event=None):
        focused = self.focus_get()
        cell = focused if focused is not None and focused.master is self.table else self._chosen_cell
        if cell is not None and cell.winfo_viewable():
            self.reveal_cell(cell, self.canvas.winfo_height(), self.table.winfo_reqheight())

    def reveal_cell(self, cell, viewport, rows):
        top = self.canvas.canvasy(0)
        start = max(0, cell.winfo_y() - 3)
        end = min(rows, cell.winfo_y() + cell.winfo_height() + 3)
        if start < top:
            self.canvas.yview_moveto(start / rows)
        elif end > top + viewport:
            self.canvas.yview_moveto((end - viewport) / rows)

    def request(self):
        self.retry_button.grid_remove()
        self.message.set("Reading saved recordings…")
        self.desk.send("recording_matrix", id=self.identity)

    def populate(self, matrix):
        if matrix.get("id") != self.identity:
            return
        try:
            self.numbers = track_numbers(self.desk.session.data, matrix)
        except sqlite3.Error as exc:
            self.failed(f"Could not load recording labels. {exc}")
            return
        self.matrix = matrix
        self.update_guidance()
        self.ports = [p["port"] for p in matrix["ports"]]
        self.versions = {v["id"]: v for v in matrix["versions"]}
        self._chosen_cell = None
        self.donors.clear()
        self.buttons.clear()
        self.open_buttons.clear()
        for container in (self.columns, self.table):
            for child in container.winfo_children():
                child.destroy()
            for i, weight in enumerate((4, 3, 3)):
                container.columnconfigure(i, weight=weight, uniform="tracks")
        for i, text in enumerate(["Open variation", *(f"P{p['port'] + 1} · {p['character']}" for p in matrix["ports"])]):
            heading = ttk.Label(self.columns, text=text, style="Section.TLabel", anchor="w", justify="left")
            heading.grid(row=0, column=i, sticky="ew", padx=(2, 5), pady=(0, 6))
            heading.bind("<Configure>", lambda e: self.wrap_text(e.widget, e.widget.winfo_width() - 2))
        focus = []
        names = set()
        self.labels = {}
        for i, v in enumerate(matrix["versions"]):
            ident, reason = v["id"], v.get("reason")
            row = 1 + 3 * i
            ttk.Separator(self.table).grid(row=row, column=0, columnspan=3, sticky="ew")
            base = "Original" if ident == matrix["root_id"] else v["title"]
            label = base
            suffix = 1
            while label in names:
                suffix += 1
                label = f"{base} ({suffix})"
            names.add(label)
            self.labels[ident] = label
            if ident == self.identity:
                label += "  ·  Current"
            button = self.open_buttons[ident] = tk.Button(
                self.table, text=label, anchor="w", justify="left", bg="white", fg="#006f69", cursor="hand2",
                relief="flat", overrelief="ridge", borderwidth=1, takefocus=True,
                highlightthickness=1, highlightcolor="#006f69", highlightbackground="white",
                command=lambda key=ident: self.open_version(key))
            button.grid(row=row + 1, column=0, sticky="ew", padx=(0, 5), pady=3)
            button.bind("<Configure>", lambda e: self.wrap_text(e.widget, e.widget.winfo_width() - 14))
            self.buttons[ident] = {}
            cells = [button]
            for col, port in enumerate(self.ports, 1):
                digest = v["recordings"].get(str(port))
                if not digest or reason:
                    ttk.Label(self.table, text="—", style="CardDim.TLabel").grid(row=row + 1, column=col, sticky="w")
                    cells.append(None)
                    continue
                n = self.numbers[port, digest]
                # Each fighter starts at a different hue. The number remains readable
                # when the palette repeats or when colors are hard to distinguish.
                color_index = (n - 1 + 3 * (col - 1)) % (len(TRACK_COLORS) - 1)
                color = TRACK_COLORS[1 + color_index] if n else TRACK_COLORS[0]
                cell = self.buttons[ident][port] = tk.Button(
                    self.table, bg=color, activebackground=color, fg="#16283b", activeforeground="#16283b",
                    relief="flat", overrelief="ridge", borderwidth=1, takefocus=True, highlightthickness=1,
                    highlightcolor="#006f69", highlightbackground="white", width=5, padx=1, pady=3,
                    command=lambda key=ident, p=port: self.choose(key, p))
                cell.grid(row=row + 1, column=col, sticky="ew", padx=(2, 5), pady=3)
                cells.append(cell)
                if ident == self.identity or port not in self.donors:
                    self.donors[port] = ident
            focus.append(cells)
            if reason:
                msg = ttk.Label(self.table, text=reason, style="CardDim.TLabel", wraplength=340)
                msg.grid(row=row + 2, column=0, columnspan=3, sticky="w", pady=(0, 4))
        for r, cells in enumerate(focus):
            for c, cell in enumerate(cells):
                if cell is None:
                    continue
                cell.bind("<Return>", self.activate_cell)
                for keysym, dr, dc in (("Up", -1, 0), ("Down", 1, 0), ("Left", 0, -1), ("Right", 0, 1)):
                    cell.bind(f"<{keysym}>", lambda _, y=r, x=c, a=dr, b=dc: self.move_focus(focus, y, x, a, b))
        self.bind_scrolling(self.table, self.canvas)
        self.message.set("")
        if len(self.ports) == 2 and len(self.donors) == 2:
            self.footer.grid()
        else:
            self.footer.grid_remove()
            self.message.set("No complete pair of saved fighter recordings is available.")
        self.paint_choices()
        self._first_reveal = True
        self.schedule_layout()

    @staticmethod
    def activate_cell(event):
        event.widget.invoke()
        return "break"

    @staticmethod
    def move_focus(rows, r, c, dr, dc):
        r, c = r + dr, c + dc
        while 0 <= r < len(rows) and 0 <= c < len(rows[r]):
            if rows[r][c] is not None:
                rows[r][c].focus_set()
                break
            r, c = r + dr, c + dc
        return "break"

    def choose(self, identity, port):
        if not self.saving:
            self.donors[port] = identity
            self._chosen_cell = self.buttons[identity][port]
            self._chosen_cell.focus_set()
            self.paint_choices()
            self.schedule_layout()

    def paint_choices(self):
        chosen = {p: self.versions[key]["recordings"][str(p)] for p, key in self.donors.items()}
        for ident, cells in self.buttons.items():
            for p, button in cells.items():
                digest = self.versions[ident]["recordings"][str(p)]
                donor = self.donors.get(p) == ident
                mark = "✓  " if donor else "=  " if chosen.get(p) == digest else ""
                button.configure(text=mark + track_name(self.numbers[p, digest]),
                                 relief="solid" if donor else "flat")
        names = [f"P{p['port'] + 1} {p['character']} from {self.labels[self.donors[p['port']]]}"
                 for p in self.matrix["ports"] if p["port"] in self.donors]
        self.summary.set("    +    ".join(names))
        self.update_save()

    def update_save(self):
        ready = len(self.donors) == 2 and self.title.get().strip() and not self.saving
        self.save_button.state(["!disabled" if ready else "disabled"])

    def submit(self, _event=None):
        title = self.title.get().strip()
        if self.saving or len(self.donors) != 2 or not title:
            return "break"
        self.saving = True
        self.set_editable(False)
        self.message.set("Saving the paired variation…")
        self.update_save()
        self.desk.transition = ("pair_recordings", self.identity)
        self.desk.send("pair_recordings", id=self.identity, title=title, sources={str(k): v for k, v in self.donors.items()})
        return "break"

    def set_editable(self, editable):
        for button in self.open_buttons.values():
            button.configure(state="normal" if editable else "disabled")
        for cells in self.buttons.values():
            for button in cells.values():
                button.configure(state="normal" if editable else "disabled")
        for widget in (self.close_button, self.name):
            widget.state(["!disabled" if editable else "disabled"])

    def failed(self, detail):
        self.saving = False
        self.set_editable(True)
        self.message.set(detail)
        if self.matrix is None:
            self.retry_button.grid()
        self.update_save()

    def open_version(self, identity):
        if self.saving:
            return
        engine = self.desk.state.get("engine") or {}
        in_game = engine.get("running") and engine.get("situation_id") == identity
        if identity == self.identity and (in_game or not self.versions[identity]["recordings"]):
            self.cancel()
            return
        self.desk.choose_situation(identity, version=True)

    def destroy(self):
        if self._layout_job is not None:
            self.after_cancel(self._layout_job)
            self._layout_job = None
        if self.desk.form is self:
            self.desk.form = None
        super().destroy()

    def cancel(self):
        if self.saving:
            return
        self.destroy()
        engine = self.desk.state.get("engine", {})
        if self.resume_pid and self.desk.selected.get("id") == self.identity and engine.get("pid") == self.resume_pid:
            self.desk.send("resume")
        target = self.desk.recordings_button if self.desk.recordings_button.winfo_ismapped() else self.desk.library
        target.focus_set()
