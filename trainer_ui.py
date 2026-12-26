"""Desktop controls for Melee Training Lab."""

from __future__ import annotations

import ctypes
import math
import queue
import re
import sys
import threading
import time
import traceback
import tkinter as tk
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from tkinter import filedialog, font as tkfont, messagebox, simpledialog, ttk

from app_updates import ASSETS as UPDATE_ASSETS, UpdateMenu
from situation_file import EXTENSION as SITUATION_EXTENSION
from clip_timeline import ClipTimeline, FORCE, UNLOCK
from library_list import LibraryList
from preview_settings import elapsed_time, input_window
from embedded_game import NativeViewport
from engine_session import read_json, write_json
from game_setup import has_retail_engine, prepare_game, profile_directory, select_iso
from fighter_states import fighter_name, state_name
from pad_overlay import InputOverlay, PadEditor
from frame_inputs import BUTTONS
from replay_preview import SituationPlayer
from practice_table import PracticeTable
from replay_store import DEFAULT_SEQUENCE
from recording_picker import RecordingPicker
from session import LabSession

INK = "#16283b"
MUTED = "#495e6e"
PAPER = "#f4f6f6"
WHITE = "#ffffff"
TEAL = "#006f69"
TINT = "#e0f2ef"
AMBER = "#ffbd5d"
LINE = "#d4dddd"
BAR = "#172d3d"
FPS = 60

MODE_LABELS = {
    "original": "Keep base inputs",
    "neutral": "No input",
    "shield": "Hold shield",
    "di_left": "Hold left",
    "di_right": "Hold right",
    "recorded": "Repeat selected loop",
    "random": "Repeat a random loop",
    "tech": "Attempt tech in place",
    "grab": "Repeated grab attempts",
    "jump_oos": "Shield, then jump",
    "shine_oos": "Shield, then shine",
    "roll_in_oos": "Shield, then roll toward",
    "roll_out_oos": "Shield, then roll away",
    "shieldgrab": "Shield, then grab",
    "tech_in": "Attempt tech toward",
    "tech_out": "Attempt tech away",
    "getup_attack": "Get-up attack",
    "mash": "Mash out of grabs",
    "sdi_up": "SDI up",
}
MODES = {v: k for k, v in MODE_LABELS.items()}
OPPONENT_STARTS = {"input": "On my first input", "clip": "At clip start", "frame": "At selected frame"}
KINDS = {
    "All situations": "",
    "Has variations": "family",
    "Match bookmarks": "bookmark",
    "Opened replays": "replay",
    "My situations": "custom",
    "Saved variations": "version",
    "Training drills": "drill",
    "Hidden": "hidden",
}
ALL_FOLDERS = ""
FIGHTERS = [
    "Bowser",
    "Captain Falcon",
    "Donkey Kong",
    "Dr. Mario",
    "Falco",
    "Fox",
    "Ganondorf",
    "Ice Climbers",
    "Jigglypuff",
    "Kirby",
    "Link",
    "Luigi",
    "Mario",
    "Marth",
    "Mewtwo",
    "Mr. Game & Watch",
    "Ness",
    "Peach",
    "Pichu",
    "Pikachu",
    "Roy",
    "Samus",
    "Sheik",
    "Yoshi",
    "Young Link",
    "Zelda",
]
STAGES = [
    "Battlefield",
    "Final Destination",
    "Dream Land",
    "Yoshi's Story",
    "Fountain of Dreams",
    "Pokémon Stadium",
]


PAD_BUTTONS = (
    (0x0100, "A"),
    (0x0200, "B"),
    (0x0400, "X"),
    (0x0800, "Y"),
    (0x0010, "Z"),
    (0x0040, "L"),
    (0x0020, "R"),
    (0x1000, "Start"),
    (0x0001, "D-left"),
    (0x0002, "D-right"),
    (0x0004, "D-down"),
    (0x0008, "D-up"),
)


def button_names(value):
    try:
        mask = int(str(value), 0)
    except (ValueError, TypeError):
        return "—"
    return " + ".join(name for bit, name in PAD_BUTTONS if mask & bit) or "None"


def adapter_readout(engine, controller):
    if not engine.get("running"):
        return "Wii U adapter · automatic port" if controller == "wii_u" else ""
    port = engine.get("adapter_port", -1)
    opened = engine.get("adapter_open", False)
    if opened and isinstance(port, int) and port >= 0:
        text = f"Wii U adapter · controller in port {port + 1}"
        axes = engine.get("adapter_axes", [])
    elif opened:
        text = "Wii U adapter connected · waiting for controller"
        axes = []
    elif engine.get("adapter_mode") or controller == "wii_u":
        return "Wii U adapter · waiting for adapter"
    else:
        return ""
    count = engine.get("adapter_reports")
    if isinstance(count, int):
        text += f" · {count:,} raw reports"
    if isinstance(axes, (list, tuple)) and len(axes) == 6:
        x, y, cx, cy, ltr, rtr = axes
        text += f"\nRaw main X/Y {x}/{y}   ·   C-stick X/Y {cx}/{cy}   ·   Triggers L/R {ltr}/{rtr}"
    return text


def signed(value):
    if abs(value) < 0.0001:
        return "0"
    return f"{value:+.2f}".rstrip("0").rstrip(".")


def replay_player_names(row):
    names = (row.get("player_name"), row.get("opponent_name"))
    if not any(names):
        return ()
    codes = (row.get("connect_code"), row.get("opponent_code"))
    if names[0] == names[1] and all(codes) and codes[0] != codes[1]:
        return codes
    # Only one identity may be present, and singles can use any two ports.
    sides = zip(names, ("port", "opponent_port"), ("player", "opponent"))
    return tuple(name or (f"P{row[port] + 1}" if isinstance(row.get(port), int)
                          else row.get(fighter) or "?") for name, port, fighter in sides)


def fit_row_pair(names, width, measure, separator):
    """Give both labels room, letting a short one yield space to its neighbor."""
    join = separator.join
    if measure(join(names)) <= width:
        return join(names)
    available = width - measure(separator)
    widths = [measure(name) for name in names]
    shortened = []
    for i, name in enumerate(names):
        limit = max(available // 2, available - widths[1 - i])
        if widths[i] > limit:
            low, high = 0, len(name)
            while low < high:
                middle = (low + high + 1) // 2
                if measure(name[:middle] + "…") <= limit:
                    low = middle
                else:
                    high = middle - 1
            name = name[:low] + "…"
        shortened.append(name)
    return join(shortened)


def library_labels(rows, format_names=" vs. ".join, format_heading=None):
    """Use explicit titles and match details, independent of the player's notes."""
    labels, groups = {}, defaultdict(list)
    short = {"Captain Falcon": "Falcon", "Mr. Game & Watch": "G&W", "Donkey Kong": "DK",
             "Ice Climbers": "ICs", "Jigglypuff": "Puff", "Ganondorf": "Ganon"}
    for row in rows:
        fighters = tuple(f for f in (row.get("player"), row.get("opponent")) if f)
        matchup = " vs. ".join(fighters)
        compact = " vs. ".join(short.get(f, f) for f in fighters)
        title, stage = row.get("title") or "Untitled", row.get("stage") or ""
        names = replay_player_names(row)
        if row.get("kind") != "bookmark":
            detail = " · ".join(filter(None, (stage, (compact if names else matchup) if matchup != title else "")))
            lines = [title, format_names(names), detail] if names else [title, detail]
            labels[row["id"]] = "\n".join(lines)
            continue
        heading = row.get("custom_title") or matchup or title
        try:
            day = datetime.fromisoformat(row["date"].replace("Z", "+00:00")).astimezone().date()
        except (KeyError, ValueError, TypeError, AttributeError):
            day = None
        groups[(heading, matchup, compact, stage, names)].append((row, day))

    for (heading, matchup, compact, stage, names), marks in groups.items():
        days = {day for _, day in marks if day}
        date_format = "%b %d, %Y" if len({d.year for d in days}) > 1 else "%b %d"
        contexts = defaultdict(list)
        for row, day in marks:
            context = day.strftime(date_format) if day and len(days) > 1 else ""
            contexts[context].append(row)
        formatter = format_heading if heading == matchup and format_heading else format_names
        people = formatter(names) if names else ""
        for context, entries in contexts.items():
            entries.sort(key=lambda r: (r.get("date") or "", r.get("path") or "", r.get("marker", 0), r["id"]))
            for ordinal, row in enumerate(entries, 1):
                mark = f"Mark {ordinal}" if len(entries) > 1 else ""
                if people and heading == matchup:
                    lines = [people, " · ".join(filter(None, (compact, stage)))]
                    if mark or context:
                        lines.append(" · ".join(filter(None, (context, mark))))
                else:
                    detail = " · ".join(filter(None, (stage, compact if heading != matchup else "", context, mark)))
                    lines = [heading, people, detail] if people else [heading, detail]
                labels[row["id"]] = "\n".join(lines)
    return labels


def bounds(item, settings):
    marker = int(item.get("marker", item.get("frame", 0)))
    first = int(item.get("first_frame", min(0, marker - 600)))
    last = max(first, int(item.get("last_frame", marker + 600)))

    def limit(offset):
        return max(first, min(last, marker + round(float(offset) * FPS)))

    return (
        first,
        last,
        marker,
        limit(-settings.get("lead_seconds", 6)),
        limit(settings.get("takeover_offset", -3)),
        limit(settings.get("end_offset", 3)),
    )


def transport_state(engine):
    # During playback the regular UI heartbeat owns the moving timeline.
    # A paused frame number also changes when the physical D-pad steps.
    return (engine.get("frame") if engine.get("paused") else None,
            engine.get("paused"), engine.get("frame_mode"), engine.get("seeking"),
            engine.get("takeover"), engine.get("armed_port"), engine.get("recording"), engine.get("replay_muted", 0),
            engine.get("ack"), engine.get("literal_pad"), engine.get("edited_frame"), engine.get("edited_port"))


class SessionWorker(threading.Thread):
    """Serialize commands and coalesce polls without blocking the Tk event loop."""

    def __init__(self, session):
        super().__init__(daemon=True)
        self.session = session
        self.tasks = queue.Queue()
        self.results = queue.Queue()
        self.poll_queued = False

    def run(self):
        next_task = None
        while True:
            task = next_task if next_task is not None else self.tasks.get()
            next_task = None
            if task is None:
                return
            action, params = task
            # A burst can arrive while a previous practice switch is saving
            # or opening. Preserve every other operation in FIFO order.
            if action in ("select", "switch", "enter", "version", "seek"):
                while True:
                    try:
                        following = self.tasks.get_nowait()
                    except queue.Empty:
                        break
                    if following is None:
                        self.tasks.put(None)
                        break
                    if following[0] != action or (action == "seek" and
                            following[1].get("target") != params.get("target")):
                        next_task = following
                        break
                    self.results.put((action, params, None, None))
                    action, params = following
            try:
                if action:
                    state = self.session.command(action, **params)
                elif "transport" in params and self.session.engine.running() and (
                    transport_state(self.session.engine.poll()) == params["transport"]
                ):
                    state = None
                else:
                    state = self.session.snapshot()
                self.results.put((action, params, state, None))
            except Exception as exc:  # noqa: BLE001 - present backend errors without losing the UI worker
                self.results.put((action, params, None, str(exc) or type(exc).__name__))


class Dialog(ttk.Frame):
    """An in-window editor shared by library and practice actions."""

    def __init__(self, app, title):
        self.app = app
        self.desk = app if hasattr(app, "workspace") else app.app
        if self.desk.form is not None:
            self.desk.form.destroy()
        super().__init__(self.desk.workspace, style="Card.TFrame", padding=16)
        self.desk.form = self
        self.desk.practice.screen.conceal()
        self.grid(row=0, column=0, rowspan=5, sticky="nsew")
        self.tkraise()
        ttk.Label(self, text=title, style="Library.TLabel").pack(anchor="w")
        self.body = ttk.Frame(self, style="Card.TFrame", padding=(0, 18))
        self.body.pack(fill="x")
        self.body.columnconfigure(1, weight=1)
        self.variables = {}
        self.first = None
        self.on_cancel = None
        self.error = tk.StringVar()
        ttk.Label(self, style="CardDim.TLabel", textvariable=self.error).pack(
            anchor="w"
        )

    def destroy(self):
        if self.desk.form is self:
            self.desk.form = None
        super().destroy()

    def cancel(self):
        self.destroy()
        if self.on_cancel is not None:
            self.on_cancel()

    def field(self, key, label, value, choices=None):
        row = self.body.grid_size()[1]
        ttk.Label(self.body, text=label, style="Card.TLabel").grid(
            row=row, column=0, sticky="w", pady=5, padx=(0, 12)
        )
        var = self.variables[key] = tk.StringVar(value=value)
        if choices:
            field = ttk.Combobox(
                self.body, textvariable=var, values=choices, state="readonly", width=31
            )
        else:
            field = ttk.Entry(self.body, textvariable=var, width=36)
        field.grid(row=row, column=1, sticky="ew", pady=5)
        if self.first is None:
            self.first = field
        return field

    def notes(self, value=""):
        row = len(self.variables)
        ttk.Label(self.body, text="Practice notes", style="Card.TLabel").grid(
            row=row, column=0, sticky="nw", pady=5
        )
        box = tk.Text(
            self.body,
            height=4,
            width=36,
            wrap="word",
            relief="solid",
            borderwidth=1,
            font=self.app.font,
            foreground=INK,
            highlightthickness=0,
        )
        box.insert("1.0", value or "")
        box.grid(row=row, column=1, columnspan=2, sticky="ew", pady=5)
        self.note_widget = box

    def finish(self, label, callback):
        buttons = ttk.Frame(self.body, style="Card.TFrame")
        buttons.grid(
            row=self.body.grid_size()[1],
            column=0,
            columnspan=3,
            sticky="e",
            pady=(14, 0),
        )
        cancel = ttk.Button(buttons, text="Cancel", command=self.cancel)
        cancel.pack(side="left", padx=6)

        def submit():
            vals = {k: v.get().strip() for k, v in self.variables.items()}
            empty = next(
                (k for k, v in vals.items() if not v and k != "connect_code"), None
            )
            if empty:
                self.error.set("Enter a value for each required field.")
                return
            if hasattr(self, "note_widget"):
                vals["notes"] = self.note_widget.get("1.0", "end-1c").strip()
            callback(vals)
            self.destroy()

        ttk.Button(buttons, text=label, command=submit, style="Accent.TButton").pack(
            side="left"
        )
        for field in self.body.winfo_children():
            if isinstance(field, ttk.Entry) and not isinstance(field, ttk.Combobox):
                field.bind("<Return>", lambda _: submit())
        self.update_idletasks()
        if self.first:
            self.first.focus_set()
        else:
            cancel.focus_set()


class BookmarkButtonsDialog(Dialog):
    def __init__(self, app):
        super().__init__(app, "Bookmark buttons")
        sequence = app.state.get("settings", {}).get("bookmark_sequence", DEFAULT_SEQUENCE)
        labels = {name: f"D-pad {name}" if name in ("Up", "Down", "Left", "Right") else name
                  for name in BUTTONS}
        buttons = [labels[name] for name in ("Down", "Left", "Right", "Up", "A", "B", "X", "Y", "Z", "L", "R", "Start")]
        ttk.Label(self.body, text="Press these in order within one second during a match. "
                  "The final press marks the situation.", style="CardDim.TLabel", wraplength=420).grid(
                      row=0, column=0, columnspan=2, sticky="w", pady=(0, 8))
        fields = []
        for i, title in enumerate(("First press", "Second press", "Third press")):
            value = labels[sequence[i]] if i < len(sequence) else "None"
            fields.append(self.field(str(i), title, value, buttons if i == 0 else ["None", *buttons]))

        def third_press(*_):
            enabled = self.variables["1"].get() != "None"
            if not enabled:
                self.variables["2"].set("None")
            fields[2].configure(state="readonly" if enabled else "disabled")

        fields[1].bind("<<ComboboxSelected>>", third_press)
        third_press()

        def save(values):
            selected = [values[str(i)].removeprefix("D-pad ") for i in range(3) if values[str(i)] != "None"]
            self.desk.send("scan", bookmark_sequence=selected)

        self.finish("Save and scan", save)


class ReplayFoldersDialog(Dialog):
    def __init__(self, app):
        super().__init__(app, "Replay folders")
        settings = app.state.get("settings", {})
        paths = [p for p in [settings.get("replay_dir"), *settings.get("replay_dirs", [])] if p]
        self.folders = [(p, p) for p in paths]  # Original and chosen location, in search order.
        self.missing = set(app.state.get("scan", {}).get("missing_folders", []))

        group = ttk.Frame(self.body, style="Card.TFrame")
        group.grid(row=0, column=0, columnspan=3, sticky="ew", pady=(0, 12))
        group.columnconfigure(0, weight=1)
        self.listbox = tk.Listbox(group, height=5, width=30, exportselection=False, font=app.font)
        self.listbox.grid(row=0, column=0, sticky="nsew")
        horizontal = ttk.Scrollbar(group, orient="horizontal", command=self.listbox.xview)
        horizontal.grid(row=1, column=0, sticky="ew")
        vertical = ttk.Scrollbar(group, orient="vertical", command=self.listbox.yview)
        vertical.grid(row=0, column=1, sticky="ns")
        self.listbox.configure(xscrollcommand=horizontal.set, yscrollcommand=vertical.set)

        actions = ttk.Frame(group, style="Card.TFrame")
        actions.grid(row=2, column=0, columnspan=2, sticky="w", pady=(5, 0))
        self.add = ttk.Button(actions, text="Add folder…", command=self.choose_folder)
        self.add.pack(side="left")
        self.locate = ttk.Button(actions, text="Locate…", command=lambda: self.choose_folder(replace=True))
        self.locate.pack(side="left", padx=5)
        self.remove = ttk.Button(actions, text="Remove", command=self.remove_folder)
        self.remove.pack(side="left")
        self.listbox.bind("<<ListboxSelect>>", lambda _: self.update_buttons())
        self.listbox.bind("<Double-1>", lambda _: self.choose_folder(replace=True))
        self.listbox.bind("<Return>", lambda _: self.choose_folder(replace=True))
        self.refresh(next((i for i, path in enumerate(paths) if path in self.missing), 0))
        self.first = self.listbox if paths else self.add
        self.finish("Save and scan", self.save_folders)

    def update_buttons(self):
        state = ["!disabled"] if self.listbox.curselection() else ["disabled"]
        self.locate.state(state)
        self.remove.state(state)

    def refresh(self, index):
        self.listbox.delete(0, "end")
        for _, path in self.folders:
            label = f"Missing   {path}" if path in self.missing else path
            self.listbox.insert("end", label)
        if self.folders:
            index = min(index, len(self.folders) - 1)
            self.listbox.selection_set(index)
            self.listbox.activate(index)
            self.listbox.see(index)
        self.update_buttons()

    def choose_folder(self, *, replace=False):
        selected = self.listbox.curselection()
        if replace and not selected:
            return
        index = selected[0] if replace else len(self.folders)
        options = {}
        if replace:
            old = Path(self.folders[index][1])
            # A moved versioned install can leave several nonexistent parents.
            options["initialdir"] = next((str(p) for p in (old, *old.parents) if p.is_dir()), None)
        path = filedialog.askdirectory(parent=self, mustexist=True, title=(
            "Locate replay folder" if replace else "Add replay folder"), **options)
        if not path:
            return
        if any(Path(path) == Path(p) for i, (_, p) in enumerate(self.folders) if i != index):
            self.error.set("That folder is already in the list.")
            return
        if replace:
            self.folders[index] = (self.folders[index][0], path)
        else:
            self.folders.append((None, path))
        self.error.set("")
        self.missing.discard(path)
        self.refresh(index)

    def remove_folder(self):
        selected = self.listbox.curselection()
        if selected:
            index = selected[0]
            self.folders.pop(index)
            self.error.set("")
            self.refresh(index)

    def save_folders(self, values):
        paths = [path for _, path in self.folders]
        replacements = {old: path for old, path in self.folders if old and Path(old) != Path(path)}
        self.desk.send("scan", **values, replay_dir=paths[0] if paths else "", replay_dirs=paths[1:],
                       folder_replacements=replacements)


class PracticeSurface(tk.Canvas):
    """Keep one canvas alive while native matches are shown, hidden and resumed."""

    def __init__(self, parent, **options):
        super().__init__(parent, **options)
        self.current = None
        self.views = {}
        self.attach_threads = {}
        self.next_prepare = {}
        self.visible = self.show_requested = False
        self.message = None
        self.bind("<Configure>", self.resize)

    def resize(self, event=None):
        w, h = self.winfo_width(), self.winfo_height()
        if self.message is not None:
            self.coords(self.message, w // 2, h // 2)
        # A covered game is fitted by sync immediately before it is shown.
        if self.current and self.current.handle and (self.visible or event is None):
            self.current.fit(max(1, w), max(1, h))

    def viewport(self, pid):
        # Keep the embedded handles and their fitted size across visits. A PID
        # may have exited between snapshots; attach validates both HWNDs.
        view = self.views.pop(pid, None)
        if view is None:
            view = NativeViewport(pid, self)
        self.views[pid] = view
        if len(self.views) > 8:
            for key, cached in tuple(self.views.items()):
                if cached is not self.current and cached is not view and not self.attaching(cached):
                    self.views.pop(key)
                    self.next_prepare.pop(key, None)
                    self.attach_threads.pop(key, None)
                    if len(self.views) <= 8:
                        break
        return view

    @staticmethod
    def attach_hidden(view, size):
        # Only Win32 calls here. All Tk geometry and HWND lookups happen on
        # the UI thread before dispatch. The host never requests a reveal.
        try:
            if view.attach():
                view.fit(*size)
        except OSError:
            # A speculative process can be retired while Windows reparents it.
            pass

    def attaching(self, view):
        thread = self.attach_threads.get(view.pid)
        return thread is not None and thread.is_alive()

    def start_attachment(self, view, size):
        if self.attaching(view) or time.monotonic() < self.next_prepare.get(view.pid, 0):
            return
        self.next_prepare[view.pid] = time.monotonic() + .12
        thread = threading.Thread(target=self.attach_hidden, args=(view, size),
                                  name="Prepare game window", daemon=True)
        self.attach_threads[view.pid] = thread
        thread.start()

    def prepare_hidden(self, versions):
        if not versions or not self.winfo_ismapped():
            return
        if any(thread.is_alive() for thread in self.attach_threads.values()):
            return
        size = self.winfo_width(), self.winfo_height()
        if min(size) < 2:
            return
        for version in versions:
            pid = version["pid"]
            if not pid or (self.current and self.current.pid == pid):
                continue
            view = self.viewport(pid)
            if view.fitted != size and time.monotonic() >= self.next_prepare.get(pid, 0):
                # One speculative setup at a time. A foreground click can
                # start its own window while another process is still opening.
                self.start_attachment(view, size)
                return

    def conceal(self):
        if self.current and (self.visible or self.show_requested):
            self.current.hide(wait=False)
        self.visible = self.show_requested = False

    def hide_game(self, text="Opening situation…"):
        self.conceal()
        self.current = None
        self.delete("all")
        self.message = self.create_text(
            self.winfo_width() // 2, self.winfo_height() // 2, text=text,
            fill=WHITE, font=("Segoe UI", 11), tags="message",
        )

    def sync(self, engine):
        pid = engine.get("pid")
        if not engine.get("running") or not pid or not self.winfo_ismapped():
            return
        if not self.current or self.current.pid != pid:
            self.conceal()
            self.current = self.viewport(pid)
            self.next_prepare.pop(pid, None)
        view = self.current
        if (
            not engine.get("presentation_ready", False)
            or not engine.get("ready")
            or engine.get("seeking")
        ):
            if self.visible and engine.get("frame_transport"):
                return True
            if self.visible or self.show_requested:
                view.hide(wait=False)
            self.visible = self.show_requested = False
            return
        if self.attaching(view):
            return False
        if view.fitted is None:
            self.start_attachment(view, (self.winfo_width(), self.winfo_height()))
            return False
        if not view.attach():
            return False
        if not self.visible:
            self.resize()
        # SDL masks its child during a seek, including seeks shorter than a UI poll.
        view.show(frame=engine.get("frame") if engine.get("paused") else None)
        return self.check_visible()

    def check_visible(self):
        was_visible = self.visible
        self.visible = self.current.visible()
        self.show_requested = not self.visible
        if self.visible and not was_visible:
            # A cached preview at the old size can otherwise show around the
            # edges of the game when an inline tool makes the canvas smaller.
            self.delete("preview-picture", "preview-gutters", "message")
        return self.visible

    def close(self):
        for view in self.views.values():
            # Do not join a cross-process SetParent from Tk's window thread.
            # Session shutdown terminates the hidden worker's process.
            if not self.attaching(view):
                view.detach()
        self.views.clear()
        self.current = None


def bind_panel_scrolling(page, canvas, subtree=None):
    def scroll(event):
        if event.delta and canvas.yview() != (0.0, 1.0):
            direction = -1 if event.delta > 0 else 1
            canvas.yview_scroll(direction * max(1, abs(event.delta) // 120), "units")
        return "break"

    def reveal(event):
        if not canvas.winfo_ismapped():
            return
        y = event.widget.winfo_rooty() - canvas.winfo_rooty()
        bottom = y + event.widget.winfo_height()
        offset = y if y < 0 else max(0, bottom - canvas.winfo_height())
        if offset:
            height = max(1, canvas.bbox("all")[3])
            canvas.yview_moveto((canvas.canvasy(0) + offset) / height)

    children = [subtree or canvas]
    while children:
        widget = children.pop()
        children.extend(widget.winfo_children())
        if widget.winfo_class() not in ("Treeview", "Text", "TCombobox", "TSpinbox", "TScrollbar"):
            widget.bind("<MouseWheel>", scroll, add="+")
        if widget not in (canvas, page):
            widget.bind("<FocusIn>", reveal, add="+")


def reserve_button_text(widget, *labels):
    """Keep a themed button wide enough for every label it can display."""
    font = ttk.Style(widget).lookup(widget.winfo_class(), "font") or "TkDefaultFont"
    def measure(label):
        return widget.tk.getint(widget.tk.call("font", "measure", font, "-displayof", widget, label))
    widget.configure(width=math.ceil(max(map(measure, labels)) / max(1, measure("0"))))


class PracticePane(ttk.Frame):
    """The interactive match, transport and optional inspector share the library window."""

    def __init__(self, parent, app, screen, tools_panel):
        super().__init__(parent)
        self.app = app
        self.root = app.root
        self.screen = screen
        self.tools_panel = tools_panel
        self.tools_toggle = app.tools_button
        self.font = app.font
        self.state = {}
        self.selected = {}
        self.pending = 0
        self.dragging = False
        self.play_intent = None
        self.pending_trim = None
        self.expanded = False
        self.fighters = {}
        self.fighter_labels = ()
        self.drag_job = self.drag_target = self.drag_sent = None
        self.build_workspace()

    def send(self, action, **params):
        if action in ("watch", "practice", "save"):
            params["target"] = "game"
        self.app.send(action, **params)

    def build_workspace(self):
        self.columnconfigure(0, weight=1)
        transport = ttk.Frame(self, padding=(0, 6, 0, 0))
        transport.grid(row=1, column=0, sticky="ew")
        transport.columnconfigure(1, weight=1)
        self.clip_timeline = ClipTimeline(transport, on_scrub=self.clip_scrub, on_trim=self.clip_trim)
        self.timeline = self.clip_timeline
        self.clip_timeline.grid(row=0, column=0, columnspan=5, sticky="ew")
        self.clip_timeline.grid_remove()
        self.pause_button = ttk.Button(
            transport,
            text="Pause", compound="left",
            command=lambda: self.transport("toggle_pause"),
            width=7,
        )
        self.pause_button.grid(row=1, column=0, sticky="nsew", padx=(0, 8))
        self.scale = ttk.Scale(transport, orient="horizontal", takefocus=True)
        self.scale.grid(row=0, column=0, columnspan=5, sticky="ew")
        self.scale.bind("<ButtonPress-1>", self.scrub)
        self.scale.bind("<B1-Motion>", self.scrub)
        self.scale.bind("<ButtonRelease-1>", self.end_scrub)
        for key, delta in (("<Left>", -1), ("<Right>", 1)):
            self.scale.bind(key, lambda _, d=delta: self.step_cursor(d))
        clip_options = self.clip_options = ttk.Frame(transport)
        clip_options.grid(row=1, column=1, sticky="w")
        self.speed = tk.IntVar(self, value=100)
        self.speed_button = ttk.Menubutton(clip_options, text="1×", width=4)
        self.speed_button.pack(side="left")
        speeds = tk.Menu(self.speed_button, tearoff=False)
        self.speed_button.configure(menu=speeds)
        for rate in (25, 50, 100, 200, 400):
            speeds.add_radiobutton(label=f"{rate / 100:g}×", variable=self.speed, value=rate,
                                   command=lambda n=rate: self.send("settings", speed=n))
        self.set_start_button = ttk.Button(clip_options, text="Set start here", width=0,
                                           command=lambda: self.set_bound_at_playhead("start"))
        self.set_end_button = ttk.Button(clip_options, text="Set end here", width=0,
                                         command=lambda: self.set_bound_at_playhead("end"))
        self.edits_button = ttk.Menubutton(clip_options, text="Edits", width=5)
        self.edits_button.pack(side="left", padx=(3, 0))
        self.edits_menu = tk.Menu(self.edits_button, tearoff=False)
        self.edits_button.configure(menu=self.edits_menu)
        self.edits_menu.add_command(label="Discard edits from this frame", command=self.discard_edits)
        self.edits_menu.add_command(label="Return to first edit and discard",
                                    command=lambda: self.discard_edits(first=True))
        self.edits_button.state(["disabled"])
        self.time_text = tk.StringVar()
        clock = ttk.Label(transport, textvariable=self.time_text, width=8, anchor="e")
        clock.grid(row=1, column=2, padx=(5, 0))
        shortcuts = ttk.Frame(transport)
        shortcuts.grid(row=1, column=3, columnspan=2, sticky="e", padx=(4,0))
        art = Path(__file__).with_name("assets") / "gamecube"
        self.shortcut_icons = {
            name: tk.PhotoImage(master=shortcuts, file=str(art / f"shortcut-{name}.gif"))
            for name in ("left", "right", "down", "start")
        }
        self.back_button = ttk.Button(shortcuts, text="−1", image=self.shortcut_icons["left"],
                                      compound="left", command=lambda: self.send("backstep"), width=3)
        self.step_button = ttk.Button(shortcuts, text="+1", image=self.shortcut_icons["right"],
                                      compound="left", command=lambda: self.send("step"), width=3)
        self.frame_button = ttk.Button(shortcuts, text="Start · Freeze", image=self.shortcut_icons["start"],
                                       compound="left", command=lambda: self.send("framemode"), width=13)
        self.retry_button = ttk.Button(shortcuts, text="Retry", image=self.shortcut_icons["down"],
                                       compound="left", command=lambda: self.send("retry"), width=5)
        for col, shortcut in enumerate((self.back_button, self.step_button, self.frame_button, self.retry_button)):
            shortcut.grid(row=0, column=col, sticky="nsew", padx=1)
        # Start moves between the playback and frame-mode buttons. Size both
        # cells with the icon present so changing its owner cannot reflow the desk.
        self.pause_button.configure(image=self.shortcut_icons["start"])
        pause_width = self.pause_button.winfo_reqwidth()
        transport.columnconfigure(0, minsize=pause_width + 8)
        transport.rowconfigure(1, minsize=self.pause_button.winfo_reqheight())
        shortcuts.columnconfigure(2, minsize=self.frame_button.winfo_reqwidth() + 2)
        shortcuts.rowconfigure(0, minsize=self.frame_button.winfo_reqheight())

        def fit_transport(event):
            primary_width = pause_width + 8 + clip_options.winfo_reqwidth() + clock.winfo_reqwidth() + 5
            narrow = event.width < primary_width + shortcuts.winfo_reqwidth() + 5
            # At the minimum window width, even the clip controls alone may
            # need a dedicated row. Otherwise Tk silently hides the Edits menu.
            compact = event.width < primary_width
            clip_options.grid(row=2 if compact else 1, column=0 if compact else 1,
                              columnspan=5 if compact else 1, sticky="w")
            shortcuts.grid(row=1 + int(narrow) + int(compact), column=0 if narrow else 3,
                           columnspan=5 if narrow else 2, sticky="e",
                           padx=(4, 0), pady=(3 if narrow else 0, 0))
        transport.bind("<Configure>", fit_transport)
        options = ttk.Frame(self)
        options.grid(row=2, column=0, sticky="ew", pady=(6, 0))
        options.columnconfigure(1, weight=1)
        self.choices = ttk.Frame(options)
        self.choices.grid(row=0, column=0, sticky="w")
        self.control_choice = tk.IntVar(self, value=-1)
        self.replay_inputs = {}
        self.replay_button = ttk.Menubutton(self.choices, text="Replay inputs")
        reserve_button_text(self.replay_button, "Replay inputs", "Both replays off", *(f"P{p} replay off" for p in range(1, 5)))
        self.replay_menu = tk.Menu(self.replay_button, tearoff=False)
        self.replay_button.configure(menu=self.replay_menu)
        more = ttk.Frame(options)
        more.grid(row=0, column=2, sticky="e")
        self.save_changes_button = ttk.Button(more, text="Save changes", command=self.save_changes)
        self.mark_button = ttk.Button(more, text="Mark moment", command=self.mark_moment)
        self.fork_button = ttk.Button(
            more, text="Save as new variation…", command=self.save_variation
        )
        self.fork_button.pack(side="left")

        def fit_controls(_=None):
            # Fit player names and actions into the available game width.
            width = options.winfo_width() if options.winfo_ismapped() else self.screen.winfo_width()
            if width <= 1:
                return
            row = column = used = 0
            buttons = list(self.fighters.values())
            if self.selected.get("path") or self.selected.get("asset"):
                buttons.append(self.replay_button)
            else:
                self.replay_button.grid_remove()
            for button in buttons:
                needed = button.winfo_reqwidth() + 8
                if column and used + needed > width:
                    row, column, used = row + 1, 0, 0
                button.grid(row=row, column=column, sticky="w", padx=(0, 8))
                column += 1
                used += needed
            # Measure the visible actions directly on the first draw of a new selection.
            action_width = self.fork_button.winfo_reqwidth()
            if self.save_changes_button.winfo_manager():
                action_width += self.save_changes_button.winfo_reqwidth() + 4
            if self.mark_button.winfo_manager():
                action_width += self.mark_button.winfo_reqwidth() + 4
            narrow = row > 0 or used + action_width + 6 > width
            more.grid(
                row=int(narrow),
                column=0 if narrow else 2,
                sticky="w" if narrow else "e",
                pady=(3 if narrow else 0, 0),
            )

        self.fit_controls = fit_controls
        options.bind("<Configure>", fit_controls)
        # Contextual hints and drill scores can span several lines. They
        # belong in the sidebar's layout, independent of the native viewport.
        sidebar = self.app.sidebar
        self.feedback = ttk.Label(sidebar, text="\n", style="CardDim.TLabel", anchor="w", width=1)
        sidebar.rowconfigure(2, minsize=self.feedback.winfo_reqheight() + 4)
        self.feedback.grid(row=2, column=0, sticky="ew", pady=(4, 0))
        self.feedback.grid_remove()
        self.feedback.bind("<Button-1>", lambda _: self.app.show_replay_accuracy() if self.feedback["cursor"] else None)
        sidebar.bind("<Configure>", lambda e: self.feedback.configure(wraplength=max(1, e.width - 20)), add="+")
        self.build_tools(self.tools_panel)

    def toggle_tools(self):
        self.app.show_panel("library" if self.expanded else "tools")

    def scrub(self, event):
        if not self.selected:
            return "break"
        self.dragging = True
        self.scale.focus_set()
        low, high = float(self.scale["from"]), float(self.scale["to"])
        fraction = max(
            0, min(1, (event.x - 10) / max(1, self.scale.winfo_width() - 20))
        )
        frame = round(low + fraction * (high - low))
        self.scale.set(frame)
        self.time_text.set(
            f"{signed((frame - self.selected.get('marker', 0)) / FPS)} s"
        )
        return "break"

    def cancel_drag_seek(self):
        if self.drag_job is not None:
            self.root.after_cancel(self.drag_job)
        self.drag_job = self.drag_target = self.drag_sent = None
        self.play_intent = None

    def stage_frame(self, frame, phase):
        engine = self.state.get("engine", {})
        if phase == "begin":
            self.cancel_drag_seek()
            self.app.player.reset_picture()
            self.drag_origin = self.clip_timeline.frame
            self.app.player.hold_native(self.drag_origin)
            if not engine.get("paused"):
                self.send("pause")
        # A seek pauses at its destination. Until the engine catches up,
        # Space and Play must act on that destination, not the old snapshot.
        self.play_intent = False
        if self.drag_job is not None:
            self.root.after_cancel(self.drag_job)
            self.drag_job = None
        self.dragging = phase in ("begin", "drag")
        if phase == "cancel":
            frame = self.drag_origin
        self.drag_target = frame
        self.time_text.set(self.frame_clock(frame))
        self.app.player.picture(frame, original=not engine.get("modified_attempt"))
        if self.dragging:
            # Paint instantly from the source cache. An idle pointer resolves to an exact frame.
            self.drag_job = self.root.after(110, self.seek_drag_target)
        else:
            self.drag_target = frame
            self.seek_drag_target()

    def seek_drag_target(self):
        self.drag_job = None
        frame = self.drag_target
        if frame is None or self.app.pending_selection or self.app.transition:
            return
        if frame != self.drag_sent:
            self.drag_sent = frame
            self.send("seek", target="game", frame=frame)
        if not self.dragging:
            self.drag_target = self.drag_sent = None

    def clip_scrub(self, frame, phase):
        if not self.selected or self.app.transition:
            return
        before = self.clip_timeline.frame
        if phase == "commit" and not self.dragging:
            state = self.state.get("engine", {})
            if (self.play_intent is None and state.get("paused") and not state.get("seeking")
                    and abs(frame-before) == 1):
                self.send("step" if frame > before else "backstep")
                return
        self.stage_frame(frame, phase)
        if phase == "commit":
            self.clip_timeline.set_position(frame)

    def clip_trim(self, edge, frame, phase):
        if not self.selected or self.app.transition:
            return
        if phase == "commit":
            self.set_clip_bound(edge, frame)
        self.stage_frame(frame, phase)

    def set_bound_at_playhead(self, edge):
        if self.selected and self.clip_timeline.enabled and not (self.app.transition or self.app.pending_selection):
            self.set_clip_bound(edge, self.clip_timeline.frame)

    def frame_clock(self, frame):
        if self.selected.get("kind") == "replay":
            return elapsed_time(frame - self.selected["first_frame"], precise=True)
        return f"{signed((frame - self.selected['marker']) / FPS)} s"

    def mark_moment(self):
        if (self.selected.get("kind") == "replay" and self.clip_timeline.enabled
                and not (self.dragging or self.app.transition or self.app.pending_selection)):
            self.send("mark_moment", id=self.selected["id"], frame=self.clip_timeline.frame)

    def set_clip_bound(self, edge, frame):
        timeline = self.clip_timeline
        start = frame if edge == "start" else min(timeline.start, frame)
        end = frame if edge == "end" else max(timeline.end, frame)
        if (start, end) != (timeline.start, timeline.end):
            self.pending_trim = start, end
            timeline.set_range(timeline.first, timeline.last, timeline.marker, start, end,
                               preload_start=timeline.preload_start, review=timeline.review,
                               moments=timeline.moments)
            self.send("clip_range", id=self.selected["id"], target="game", start=start, end=end)

    def end_scrub(self, event):
        if self.dragging:
            self.scrub(event)
            self.dragging = False
            self.send("seek", frame=round(self.scale.get()))
        return "break"

    def step_cursor(self, delta):
        if self.selected:
            self.send("step" if delta > 0 else "backstep")
        return "break"

    def choose_control(self, port):
        if self.app.transition or self.app.pending_selection:
            return
        engine = self.state.get("engine", {})
        if not engine.get("ready") or engine.get("seeking"):
            return
        selected = engine.get("armed_port", -1)
        if selected < 0:
            selected = engine.get("takeover", -1)
        if engine.get("recording") or selected != (-1 if port is None else port):
            self.send("control", port=port)

    control_port = choose_control

    def set_replay_input(self, port):
        engine = self.state.get("engine", {})
        if (self.app.transition or self.app.pending_selection or engine.get("seeking")
                or engine.get("recording") or not engine.get("presentation_ready") or not engine.get("pid")):
            return
        self.send("replay_input", id=self.selected["id"], pid=engine["pid"], port=port,
                  enabled=self.replay_inputs[port].get())

    def prepare_selection(self, item, settings, preload_start, frame):
        participants = sorted((p, name) for p, name in
                              ((item.get("port"), item.get("player")),
                               (item.get("opponent_port"), item.get("opponent")))
                              if p is not None and name)
        self.display(dict(self.app.state, settings=settings, occupied_ports=[p for p, _ in participants],
                          engine=dict(situation=item, frame=frame, paused=True, scrub_start=preload_start,
                                      participants=[dict(port=p, character=n) for p, n in participants])))

    def show_sampled_frame(self, pid, frame):
        """Move the paused replay cursor with its published controller sample."""
        if (self.dragging or self.app.masked_actions or not self.clip_timeline.enabled or self.clip_timeline.frame == frame
                or self.state.get("engine", {}).get("pid") != pid):
            return
        self.clip_timeline.set_position(frame)
        self.time_text.set(self.frame_clock(frame))

    def draw_transport(self, engine, settings):
        participants = tuple(
            (p["port"], p["character"]) for p in engine.get("participants", [])
        )
        recorded = bool(self.selected.get("path") or self.selected.get("asset"))
        relayout = participants != self.fighter_labels or (recorded and bool(participants)) != bool(self.replay_inputs)
        if relayout:
            self.replay_menu.delete(0, "end")
            self.replay_inputs.clear()
            for button in self.fighters.values():
                button.destroy()
            self.fighters.clear()
            self.fighter_labels = participants
            for port, name in participants:
                button = ttk.Radiobutton(
                    self.choices,
                    text=f"Play {name} · P{port + 1}",
                    variable=self.control_choice, value=port,
                    command=lambda p=port: self.choose_control(p),
                )
                reserve_button_text(button, f"Play {name} · P{port + 1}", f"Playing {name} · P{port + 1}")
                self.fighters[port] = button
                if recorded:
                    enabled = tk.BooleanVar(self, value=True)
                    self.replay_inputs[port] = enabled
                    self.replay_menu.add_checkbutton(label=f"{name} · P{port + 1}", variable=enabled,
                                                     command=lambda p=port: self.set_replay_input(p))
        muted = engine.get("replay_muted", 0)
        off = []
        for port, name in participants:
            if port in self.replay_inputs:
                plays = engine.get("takeover", -1) != port and not (muted & (1 << port))
                if self.replay_inputs[port].get() != plays:
                    self.replay_inputs[port].set(plays)
                if not plays:
                    off.append(port)
        menu_label = "Replay inputs"
        if off:
            menu_label = "Both replays off" if len(off) == 2 else f"P{off[0] + 1} replay off"
        if self.replay_button.cget("text") != menu_label:
            self.replay_button.configure(text=menu_label)
        control = engine.get("takeover", -1)
        armed = engine.get("armed_port", -1)
        selected = armed if armed >= 0 else control
        recording = engine.get("recording")
        self.control_choice.set(-2 if recording else selected)
        hint = engine.get("drill_feedback") or ""
        if hint in (self.selected.get("notes"), self.selected.get("description")):
            hint = ""
        for port, name in participants:
            label = f"{'Playing' if port == control else 'Play'} {name} · P{port + 1}"
            if port == armed and not (muted & (1 << port)):
                hint = (f"Resume, then move or press a controller button to play as {name}."
                        if engine.get("paused") else f"Move or press a controller button to play as {name}.")
            if self.fighters[port]["text"] != label:
                self.fighters[port].configure(text=label)
        show_save = self.selected.get("kind") == "version"
        review = self.selected.get("kind") == "replay"
        if review != bool(self.mark_button.winfo_manager()):
            if review:
                self.mark_button.pack(side="left", before=self.fork_button, padx=(0, 4))
            else:
                self.mark_button.pack_forget()
            relayout = True
        if show_save != bool(self.save_changes_button.winfo_manager()):
            if show_save:
                self.save_changes_button.pack(side="left", before=self.fork_button, padx=(0, 4))
            else:
                self.save_changes_button.pack_forget()
            relayout = True
        if relayout:
            self.fit_controls()
        if recording:
            on_loops = self.expanded and self.tool == "opponent" and self.opponent_page.get() == "loops"
            hint = "" if on_loops else f"Recording slot {engine.get('slot', 1)}. Stop in Opponent behavior › Short loops."
        if engine.get("paused") and engine.get("fighters") and not recording:
            hint = ""
        mismatch = self.replay_mismatch(engine) if recorded else None
        if mismatch:
            hint = f"Replay differs at frame {mismatch['frame']}. Open Replay accuracy ›"
        if self.feedback["text"] != hint:
            self.feedback.configure(text=hint, cursor="hand2" if mismatch else "",
                                    foreground="#944211" if mismatch else MUTED)
        if bool(hint) != bool(self.feedback.winfo_manager()):
            self.feedback.grid() if hint else self.feedback.grid_remove()
        ready = engine.get("presentation_ready", engine.get("ready")) and not engine.get("seeking") and not self.app.transition
        # The session worker can finish before the engine executes its last
        # command. Keep toggling the requested state until that tick arrives.
        settled = (ready and not self.dragging and not self.app.pending
                   and engine.get("ack", 0) >= engine.get("issued", 0))
        if settled or engine.get("error") or not engine.get("running"):
            self.play_intent = None
        frozen = bool(engine.get("frame_mode")) and self.play_intent is not True
        paused = self.paused()
        plain_pause = paused and not frozen
        self.pause_button.configure(text="Play" if paused else "Pause",
                                    image=self.shortcut_icons["start"] if plain_pause else "")
        frame_text = "Start · Resume" if frozen else "Frame mode" if paused else "Start · Freeze"
        if self.frame_button.cget("text") != frame_text:
            self.frame_button.configure(text=frame_text, image="" if plain_pause else self.shortcut_icons["start"])
        can_route = ready and "replay_muted" in engine and not self.app.pending_selection and not recording
        self.replay_button.state(["!disabled" if can_route else "disabled"])
        self.frame_button.state(["selected" if frozen else "!selected"])
        for button in (*self.fighters.values(), self.pause_button, self.speed_button, self.back_button,
                       self.step_button, self.frame_button, self.retry_button):
            button.state(["!disabled" if ready else "disabled"])
        if self.play_intent is not None and not self.dragging:
            self.pause_button.state(["!disabled"])
        frame = engine.get("frame")
        trimmable = (recorded and ready and not self.app.pending_selection and frame is not None and
                     self.selected.get("first_frame", frame) <= frame <= self.selected.get("last_frame", frame))
        for button in (self.set_start_button, self.set_end_button):
            button.state(["!disabled" if trimmable else "disabled"])
        can_save = ready and engine.get("presentation_ready") and not self.app.pending_selection
        self.mark_button.state(["!disabled" if trimmable else "disabled"])
        self.fork_button.state(["!disabled" if can_save else "disabled"])
        self.save_changes_button.state(["!disabled" if can_save and engine.get("modified_attempt") else "disabled"])
        self.edits_button.state(["!disabled" if ready and paused and engine.get("first_edit") is not None
                                 else "disabled"])
        if (self.selected and frame is not None and not self.dragging and not engine.get("seeking")
                and self.play_intent is None):
            first, last, mark, start, _, end = bounds(self.selected, settings)
            if self.selected.get("path") or self.selected.get("asset"):
                if (start, end) == self.pending_trim or not self.pending:
                    self.pending_trim = None
                if self.pending_trim is not None:
                    start, end = self.pending_trim
                self.clip_timeline.set_input_window(*input_window(settings, start, end))
                self.clip_timeline.set_range(first, last, mark, start, end,
                                             preload_start=engine.get("scrub_start", start), review=review,
                                             moments=self.state.get("marked_frames", ()))
                if (engine.get("pid") and engine.get("paused") and self.app.mode == "practice"
                        and self.app.input_overlay.visible and self.screen.visible):
                    # A queued session snapshot can be older than the most
                    # recent native sample already painted by the input viewer.
                    frame = self.clip_timeline.frame
                else:
                    self.clip_timeline.set_position(frame)
            else:
                low = min(start, frame, engine.get("scrub_start", start))
                high = max(end, frame)
                self.scale.configure(from_=max(first, low), to=max(low + 1, min(last, high)))
                self.scale.set(frame)
            self.time_text.set(self.frame_clock(frame))

    def add_percent_control(self, tab):
        self.section(tab, 0, "Change damage")
        line = ttk.Frame(tab, style="Card.TFrame")
        line.grid(row=1, column=0, sticky="ew", pady=(0, 4))
        line.columnconfigure(0, weight=1)
        self.damage_port = tk.StringVar(value="Port 1")
        self.damage_ports = ttk.Combobox(
            line,
            state="readonly",
            values=[],
            textvariable=self.damage_port,
            width=12,
        )
        self.damage_ports.grid(row=1, column=0, sticky="ew", padx=(0, 5))
        self.percent = tk.StringVar(value="0")
        ttk.Spinbox(
            line, from_=0, to=999, increment=1, width=5, textvariable=self.percent
        ).grid(row=1, column=1)
        ttk.Label(line, text="%", style="Card.TLabel").grid(row=1, column=2, padx=(2, 5))
        self.damage_btn = ttk.Button(line, text="Set", width=4, command=self.set_damage)
        self.damage_btn.grid(row=1, column=3)
        self.description(tab, 2, "Set damage for this attempt. Retry to undo it.")

    def add_measurements(self, tab):
        self.section(tab, 0, "Drill feedback")
        measure = ttk.Frame(tab, style="Card.TFrame")
        measure.grid(row=1, column=0, sticky="ew", pady=(0, 4))
        measure.columnconfigure(0, weight=1)
        self.drill_result = self.description(tab, 2, "")
        self.measurement = tk.StringVar()
        self.measure_box = ttk.Combobox(
            measure, state="readonly", textvariable=self.measurement, width=12
        )
        self.measure_box.grid(row=1, column=0, sticky="ew")

        def choose_measure(_):
            options = self.state.get("catalog", {}).get("measurements", {})
            key = next(
                (k for k, v in options.items() if v == self.measurement.get()), "auto"
            )
            self.send("settings", feedback=key)

        self.measure_box.bind("<<ComboboxSelected>>", choose_measure)

    def build_opponent(self, tab):
        self.opponent_label = self.section(tab, 0, "Opponent")
        self.opponent_status = self.description(tab, 1, "")
        pages = ttk.Frame(tab, style="Card.TFrame")
        pages.grid(row=2, column=0, sticky="ew", pady=(3, 6))
        self.opponent_page = tk.StringVar(value="behavior")
        self.opponent_pages = {}
        for i, (key, label) in enumerate((("behavior", "Behavior"), ("loops", "Short loops"))):
            pages.columnconfigure(i, weight=1, uniform="views")
            ttk.Radiobutton(pages, text=label, value=key, variable=self.opponent_page,
                            style="Panel.Toolbutton", command=self.switch_opponent_page).grid(
                                row=0, column=i, sticky="ew")
            self.opponent_pages[key] = ttk.Frame(tab, style="Card.TFrame")
            self.opponent_pages[key].columnconfigure(0, weight=1)
        self.build_recordings(self.opponent_pages["loops"])
        behavior = self.opponent_pages["behavior"]
        self.opponent_restart = ttk.Button(behavior, text="Restart", style="Accent.TButton",
                                            command=self.restart_practice)
        self.opponent_restart.grid(row=0, column=0, sticky="ew", pady=(2, 0))
        self.track_section = ttk.Frame(behavior, style="Card.TFrame")
        self.track_section.columnconfigure(0, weight=1)
        self.track_section.grid(row=1, column=0, sticky="ew", pady=(8, 0))
        self.section(self.track_section, 0, "Base recording")
        self.track_list = ttk.Frame(self.track_section, style="Card.TFrame")
        self.track_list.grid(row=1, column=0, sticky="ew")
        self.track_list.columnconfigure(0, weight=1)
        self.track_hint = self.description(self.track_section, 2, "")
        self.track_key = self.matrix_request = None
        self.track_checks = {}
        self.section(behavior, 2, "Begin changing inputs")
        self.start_box = ttk.Combobox(behavior, state="readonly", values=list(OPPONENT_STARTS.values()), width=1)
        self.start_box.grid(row=3, column=0, sticky="ew")
        self.start_box.bind("<<ComboboxSelected>>", self.choose_opponent_start)
        self.frame_row = ttk.Frame(behavior, style="Card.TFrame")
        self.frame_row.grid(row=4, column=0, sticky="ew", pady=(3, 0))
        self.frame_row.columnconfigure(1, weight=1)
        self.frame_trigger = ttk.Button(self.frame_row, text="Use current frame", width=0, command=self.opponent_here)
        self.frame_trigger.grid(row=0, column=0, sticky="w")
        self.frame_readout = ttk.Label(self.frame_row, style="Card.TLabel", anchor="e", width=1)
        self.frame_readout.grid(row=0, column=1, sticky="ew", padx=(3, 0))
        self.section(behavior, 5, "Opponent inputs")
        self.mode = tk.StringVar()
        self.mode_box = ttk.Combobox(behavior, textvariable=self.mode, state="readonly", width=1)
        self.mode_box.grid(row=6, column=0, sticky="ew", pady=(0, 4))
        self.mode_box.bind("<<ComboboxSelected>>", self.choose_mode)
        self.opponent_help = self.description(behavior, 7, "")
        self.section(behavior, 8, "Defensive reactions")
        self.description(behavior, 9, "Override inputs only when the situation comes up.")
        self.reaction_boxes = {}
        for i, (key, label) in enumerate((("di", "Launch DI"), ("sdi", "SDI during hitlag"),
                                          ("tech_response", "Floor tech attempt"), ("getup", "After a missed tech"),
                                          ("shield_response", "After shieldstun"))):
            ttk.Label(behavior, text=label, style="Card.TLabel").grid(row=10+i*2, column=0, sticky="w", pady=(4, 2))
            box = ttk.Combobox(behavior, state="readonly", width=1)
            box.grid(row=11+i*2, column=0, sticky="ew")
            box.bind("<<ComboboxSelected>>", lambda _, k=key, b=box: self.send("settings", **{k: b.current()}))
            self.reaction_boxes[key] = box
        self.reset_reactions = ttk.Button(behavior, text="Clear reaction overrides",
                                          command=lambda: self.send("settings", **dict.fromkeys(self.reaction_boxes, 0)))
        self.reset_reactions.grid(row=20, column=0, sticky="w", pady=(8, 0))
        self.switch_opponent_page()

    def switch_opponent_page(self):
        for key, page in self.opponent_pages.items():
            if self.opponent_page.get() == key:
                page.grid(row=3, column=0, sticky="ew")
            else:
                page.grid_remove()
        self.tool_pages["opponent"][1].yview_moveto(0)

    def choose_mode(self, _):
        mode = MODES[self.mode.get()]
        if mode in ("recorded", "random"):
            self.opponent_page.set("loops")
            self.switch_opponent_page()
            playback = self.play_slot_btn if mode == "recorded" else self.random_btn
            if playback.instate(["disabled"]):
                self.mode.set(MODE_LABELS[self.state["settings"].get("opponent_mode", "original")])
                return
        self.send("settings", opponent_mode=mode)

    def choose_opponent_start(self, _):
        choice = tuple(OPPONENT_STARTS)[self.start_box.current()]
        if choice == "frame":
            self.opponent_here()
        else:
            self.send("settings", opponent_start=choice)

    def opponent_here(self):
        settings = self.state["settings"]
        _, _, _, cue, _, end = bounds(self.selected, settings)
        frame = self.clip_timeline.frame
        if not cue <= frame <= end:
            self.start_box.set(OPPONENT_STARTS[settings.get("opponent_start", "input")])
            self.app.notify("Choose a frame inside the clip.")
            return
        self.send("settings", opponent_start="frame", opponent_frame=frame)

    def choose_tracks(self):
        choices = [key for key, (checked, _) in self.track_checks.items() if checked.get()]
        if not choices or choices == [self.current_track]:
            choices = []
            if self.current_track in self.track_checks:
                self.track_checks[self.current_track][0].set(True)
        self.send("settings", opponent_tracks=choices)

    def draw_tracks(self, settings, port, enabled):
        family = self.state.get("versions") or []
        row_id = self.selected.get("id")
        matrix = self.state.get("recording_matrix") or {}
        if matrix.get("id") != row_id:
            matrix = {}
        if len(family) > 1 and not matrix and enabled and self.state.get("selected_id", row_id) == row_id:
            request = (row_id, tuple((v["id"], v["title"]) for v in family))
            if self.matrix_request != request:
                self.matrix_request = request
                self.send("opponent_matrix", id=row_id)
        if matrix:
            self.matrix_request = None
        # A recording shared by three variations must only get one chance in
        # the draw. The full per-port identity also survives renaming a variation.
        groups = defaultdict(list)
        self.current_track = None
        for entry in matrix.get("versions", ()):
            identity = entry.get("recordings", {}).get(str(port))
            if identity:
                groups[identity].append("Original" if entry["id"] == matrix.get("root_id") else entry["title"])
                if entry["id"] == row_id:
                    self.current_track = identity
        signature = (row_id, port, tuple((k, tuple(v)) for k, v in groups.items()))
        changed = signature != self.track_key
        if changed:
            self.track_key = signature
            for widget in self.track_list.winfo_children():
                widget.destroy()
            self.track_checks.clear()
            if len(groups) > 1:
                for i, (identity, names) in enumerate(groups.items()):
                    checked = tk.BooleanVar(self)
                    row = ttk.Frame(self.track_list, style="Card.TFrame")
                    row.grid(row=i, column=0, sticky="ew", pady=(0, 3))
                    row.columnconfigure(1, weight=1)
                    box = ttk.Checkbutton(row, variable=checked, command=self.choose_tracks, width=0)
                    box.grid(row=0, column=0, sticky="nw")
                    label = ttk.Label(row, text="  ·  ".join(names), style="Card.TLabel", width=1, cursor="hand2")
                    label.grid(row=0, column=1, sticky="ew", padx=(4, 0))
                    label.bind("<Configure>", lambda e: e.widget.configure(wraplength=max(1, e.width - 4)))
                    label.bind("<Button-1>", lambda _, b=box: b.invoke())
                    self.track_checks[identity] = checked, box
                bind_panel_scrolling(*self.tool_pages["opponent"], subtree=self.track_list)
        selected = settings.get("opponent_tracks") or [self.current_track]
        for identity, (checked, box) in self.track_checks.items():
            if not self.pending or changed:
                checked.set(identity in selected)
            box.state(["!disabled" if enabled else "disabled"])
        if len(family) > 1 and not matrix:
            hint = "Loading recordings…"
        elif any(entry.get("reason") for entry in matrix.get("versions", ())):
            hint = "Some variations are unavailable. Restart to apply your choice."
        elif len(groups) < 2:
            hint = ("All variations share these inputs." if len(family) > 1 else
                    "Save another recording in a variation to mix inputs here.")
        elif len(selected) > 1:
            hint = f"Restart or retry to pick one of {len(selected)} full recordings at random."
        else:
            hint = "Restart to apply. Check several to mix them on retry. Shared inputs are grouped."
        self.track_hint.configure(text=hint)

    def set_damage(self):
        try:
            value = int(self.percent.get())
            if not 0 <= value <= 999:
                raise ValueError
        except ValueError:
            self.app.notify("Enter a whole percent from 0 to 999.")
            return
        self.send(
            "percent", port=int(self.damage_port.get().split()[-1]) - 1, value=value
        )

    def build_tools(self, panel):
        # The sidebar supplies this page's size. When both the header and
        # scrollbar disappear, propagating the canvas's 1x1 request can
        # leave the home page unmapped after returning from a tool.
        panel.grid_propagate(False)
        panel.columnconfigure(0, weight=1)
        panel.rowconfigure(1, weight=1)
        self.tool_header = ttk.Frame(panel, style="Card.TFrame")
        self.tool_header.columnconfigure(1, weight=1)
        self.back_to_tools = ttk.Button(self.tool_header, text="‹ All tools", width=0, command=lambda: self.show_tool("home"))
        self.back_to_tools.grid(row=0, column=0, sticky="w")
        self.tool_title = ttk.Label(self.tool_header, style="Card.TLabel", font=("Segoe UI", 10, "bold"))
        self.tool_title.grid(row=0, column=1, padx=(8, 0), sticky="w")
        self.tool_pages, self.tool_names, self.tool_links = {}, {}, {}
        home = self.tool_page("home", "All tools")
        self.section(home, 0, "Edit frame inputs")
        self.description(home, 1, "Pick a fighter to pause and change buttons, sticks or triggers on this frame.")
        self.input_buttons = self.fighter_buttons(home, 2)
        self.editor_buttons = self.fighter_buttons(self.app.panel_pages["inputs"], 0)
        self.section(home, 3, "Practice")
        for key, title, caption, build in (
            ("opponent", "Opponent behavior", "Choose recordings, reactions or short loops.", self.build_opponent),
            ("timing", "Takeover timing", "Choose when you can take control.", self.build_practice),
            ("setup", "Damage & checkpoints", "Set percent or save a checkpoint.", self.build_setup),
            ("live", "Fighter data", "Inspect inputs, actions and drill results.", self.build_live),
        ):
            self.tool_link(home, home.grid_size()[1], key, title, caption)
            build(self.tool_page(key, title))
        self.build_diagnostics(self.tool_page("sync", "Replay accuracy"))
        self.section(home, 8, "Game overlays")
        self.overlays = ttk.Frame(home, style="Card.TFrame")
        self.overlays.grid(row=9, column=0, sticky="ew")
        self.boxes = tk.BooleanVar()
        self.box_toggle = ttk.Checkbutton(self.overlays, text="Hitboxes and hurtboxes", variable=self.boxes,
                                          command=lambda: self.send("settings", boxes=self.boxes.get()))
        self.box_toggle.grid(row=2, column=0, sticky="w", pady=2)
        self.show_tool("home")
        for key, (page, canvas) in self.tool_pages.items():
            if key != "home":
                bind_panel_scrolling(page, canvas)

    def add_overlay_switches(self, overlay):
        for row, (label, value) in enumerate((("Controllers", overlay.enabled),
                                              ("Fighter states when paused", overlay.states_enabled))):
            toggle = ttk.Checkbutton(self.overlays, text=label, variable=value, command=overlay.set_enabled)
            toggle.grid(row=row, column=0, sticky="w", pady=2)
        bind_panel_scrolling(self.tool_pages["home"][0], self.tool_pages["home"][1])

    def fighter_buttons(self, parent, row):
        group = ttk.Frame(parent, style="Card.TFrame")
        group.grid(row=row, column=0, sticky="ew", pady=(4, 2))
        buttons = []
        for i in range(2):
            group.columnconfigure(i, weight=1, uniform="players")
            button = ttk.Button(group, text=f"P{i+1}", width=1, command=lambda n=i: self.edit_fighter(n))
            button.grid(row=0, column=i, sticky="ew", padx=(0, 4) if not i else (4, 0))
            buttons.append(button)
        return buttons

    def edit_fighter(self, index):
        if index < len(self.fighter_labels):
            self.app.input_overlay.open_editor(self.fighter_labels[index][0])

    def tool_link(self, home, row, key, title, caption):
        # The whole two-line row is one keyboard-accessible navigation button.
        link = tk.Frame(home, bg=WHITE, takefocus=True, cursor="hand2",
                        highlightbackground=WHITE, highlightcolor=TEAL, highlightthickness=1)
        link.grid(row=row, column=0, sticky="ew")
        link.columnconfigure(0, weight=1)
        tk.Label(link, text=title, font=("Segoe UI", 10, "bold"), bg=WHITE, fg=INK,
                 padx=4, pady=0).grid(row=0, column=0, sticky="w", pady=(4, 0))
        sub = tk.Label(link, text=caption, font=("Segoe UI", 9), bg=WHITE, fg=MUTED,
                       anchor="w", padx=4, pady=0, justify="left")
        sub.grid(row=1, column=0, sticky="ew", pady=(1, 4))
        sub.bind("<Configure>", lambda e: sub.configure(wraplength=max(1, e.width - 10)))
        tk.Label(link, text="›", font=("Segoe UI", 16), bg=WHITE, fg=TEAL).grid(row=0, column=1, rowspan=2)
        def highlight(color):
            for widget in (link, *link.winfo_children()):
                widget.configure(bg=color)
        link.bind("<Enter>", lambda _: highlight(TINT))
        link.bind("<Leave>", lambda _: highlight(WHITE))
        for widget in (link, *link.winfo_children()):
            widget.bind("<Button-1>", lambda _: self.show_tool(key))
        for event in ("<Return>", "<space>"):
            link.bind(event, lambda _: self.show_tool(key))
        self.tool_links[key] = link, sub

    def show_tool(self, key):
        self.tool = key
        if key == "opponent":
            self.matrix_request = None
        if key == "home":
            self.tool_header.grid_remove()
        else:
            self.tool_title.configure(text=self.tool_names[key])
            self.tool_header.grid(row=0, column=0, sticky="ew", pady=(0, 5))
        for name, (page, canvas) in self.tool_pages.items():
            if key == name:
                canvas.master.grid(row=1, column=0, sticky="nsew")
                if key != "home":
                    canvas.yview_moveto(0)
            else:
                canvas.master.grid_remove()
        if self.expanded:
            self.draw_details()

    def tool_page(self, key, title):
        container = ttk.Frame(self.tools_panel, style="Card.TFrame")
        container.rowconfigure(0, weight=1)
        container.columnconfigure(0, weight=1)
        canvas = tk.Canvas(container, background=WHITE, borderwidth=0, highlightthickness=0, width=1, height=1)
        canvas.grid(row=0, column=0, sticky="nsew")
        scrollbar = ttk.Scrollbar(container, orient="vertical", command=canvas.yview)
        def scroll_bounds(first, last):
            scrollbar.set(first, last)
            if float(first) <= 0 and float(last) >= 1:
                scrollbar.grid_remove()
            else:
                scrollbar.grid(row=0, column=1, sticky="ns")
        canvas.configure(yscrollcommand=scroll_bounds)
        frame = ttk.Frame(canvas, padding=(4, 2, 4, 8), style="Card.TFrame")
        frame.columnconfigure(0, weight=1)
        self.tool_names[key] = title
        self.tool_pages[key] = frame, canvas
        embedded = canvas.create_window(0, 0, window=frame, anchor="nw")
        frame.bind("<Configure>", lambda _: canvas.configure(scrollregion=canvas.bbox("all")))
        canvas.bind("<Configure>", lambda e: canvas.itemconfigure(embedded, width=e.width))
        return frame

    @staticmethod
    def section(parent, row, title):
        label = ttk.Label(parent, text=title, style="Card.TLabel", foreground=TEAL, font=("Segoe UI", 10, "bold"))
        label.grid(row=row, column=0, sticky="ew", pady=(11 if row else 2, 4))
        return label

    @staticmethod
    def description(parent, row, text):
        label = ttk.Label(parent, text=text, width=1, style="CardDim.TLabel", justify="left")
        label.grid(row=row, column=0, sticky="ew", pady=(0, 5))
        label.bind("<Configure>", lambda e: label.configure(wraplength=max(1, e.width - 4)))
        return label

    def build_practice(self, tab):
        self.takeover_label = self.section(tab, 0, "Takeover timing")
        self.timing_help = self.description(tab, 1, "")
        self.gate_controls = ttk.Frame(tab, style="Card.TFrame")
        self.gate_controls.grid(row=2, column=0, sticky="ew", pady=(0, 6))
        self.gate_controls.columnconfigure(0, weight=1)
        self.lock_here = ttk.Button(self.gate_controls, text="Lock until here, then take over",
                                   width=0, command=lambda: self.takeover_here("both"))
        self.lock_here.grid(row=0, column=0, sticky="ew", pady=(3, 2))
        self.point_controls = {}
        for index, (key, label, color, hint) in enumerate((
            ("input_unlock", "Allow input from", UNLOCK, "Ignore gameplay inputs before this frame."),
            ("force_at", "End recording at", FORCE, "Take over here, even with no input."),
        )):
            top = 1 + 3 * index
            header = ttk.Frame(self.gate_controls, style="Card.TFrame")
            header.grid(row=top, column=0, sticky="ew", pady=(10, 2))
            ttk.Label(header, text=label, style="Card.TLabel", foreground=color,
                      font=("Segoe UI", 10, "bold")).pack(side="left")
            value = ttk.Label(header, style="Card.TLabel", foreground=INK)
            value.pack(side="right")
            self.description(self.gate_controls, top + 1, hint)
            controls = ttk.Frame(self.gate_controls, style="Card.TFrame")
            controls.grid(row=top + 2, column=0, sticky="ew")
            controls.columnconfigure(1, weight=1)
            buttons = []
            for col, (text, action) in enumerate((
                ("−1", -1), ("Set here", 0), ("+1", 1), ("Clear", None)
            )):
                button = ttk.Button(controls, text=text, width=0, padding=(6, 4),
                                    command=lambda k=key, a=action: self.takeover_here(k, a))
                button.grid(row=0, column=col, sticky="ew", padx=(0 if col == 0 else 4, 0))
                buttons.append(button)
            self.point_controls[key] = value, buttons
        self.takeover_when = self.description(tab, 3, "")
        self.takeover_when.configure(foreground=TEAL, font=("Segoe UI", 10, "bold"))
        self.timed_btn = ttk.Button(tab, text="Restart clip", command=self.restart_practice, style="Accent.TButton")
        self.timed_btn.grid(row=4, column=0, sticky="ew", pady=(4, 3))
        self.restart_note = self.description(tab, 5, "")
        self.loop = tk.BooleanVar()
        self.loop_button = ttk.Checkbutton(tab, text="Loop this drill", variable=self.loop,
                                           command=lambda: self.send("settings", loop=self.loop.get()))
        self.loop_button.grid(row=6, column=0, sticky="w", pady=(5, 2))
        self.timing_heading = self.section(tab, 7, "Scrubbing")
        self.timing_detail = self.description(tab, 8, "")
        self.timing = {}
        self.timing_widgets = {}
        for key, label, default in (("lookback_seconds", "Preload (s)", 30), ("end_offset", "Loop (s)", 3)):
            row = ttk.Frame(tab, style="Card.TFrame")
            row.grid(row=9, column=0, sticky="ew")
            row.columnconfigure(0, weight=1)
            ttk.Label(row, text=label, style="Card.TLabel").grid(row=0, column=0, sticky="w")
            var = self.timing[key] = tk.StringVar(value=str(default))
            spin = ttk.Spinbox(row, from_=0 if key == "lookback_seconds" else 3, to=86400,
                               increment=0.25, textvariable=var, width=6)
            spin.grid(row=0, column=1, sticky="e")
            spin.bind("<Return>", lambda _: self.apply_timing())
            apply = ttk.Button(row, text="Save", width=0, command=self.apply_timing)
            apply.grid(row=0, column=2, padx=(4, 0))
            self.timing_widgets[key] = row, spin, apply

    def takeover_here(self, point, action=0):
        engine = self.state.get("engine") or {}
        if action:
            change = dict(delta=action)
        else:
            change = dict(frame=self.clip_timeline.frame if action == 0 else None)
        self.send("input_window", id=self.selected["id"], pid=engine.get("pid"), point=point, **change)

    def restart_practice(self, mode=None):
        engine = self.state.get("engine") or {}
        params = dict(id=self.selected["id"], pid=engine.get("pid"))

        def restart():
            if self.selected.get("id") != params["id"] or self.state["engine"].get("pid") != params["pid"]:
                return
            if mode:
                self.send("settings", opponent_mode=mode)
            self.send("practice", **params)

        if engine.get("modified_attempt") or engine.get("checkpoint_available"):
            self.app.confirm("Restart practice?", "Restarting clears the current attempt and temporary checkpoint. "
                             "Saved variations stay in your library.", "Restart", restart)
        else:
            restart()

    def reload_corrections(self):
        engine = self.state["engine"]
        params = dict(id=self.selected["id"], pid=engine["pid"])
        def reload_here():
            self.send("reload_corrections", **params)
        if engine.get("checkpoint_available"):
            self.app.confirm("Reload replay?", "Reloading clears your temporary checkpoint.", "Reload", reload_here)
        else:
            reload_here()

    def build_recordings(self, tab):
        self.section(tab, 0, "Record a short loop")
        self.description(tab, 1, "Capture a button sequence for the opponent to repeat. Recording starts immediately.")
        row = ttk.Frame(tab, style="Card.TFrame")
        row.grid(row=2, column=0, sticky="ew", pady=(4, 6))
        row.columnconfigure(0, weight=1)
        self.record_port = tk.StringVar()
        self.slot = tk.StringVar()
        ttk.Label(row, text="Record as", style="Card.TLabel").grid(
            row=0, column=0, sticky="w"
        )
        self.ports = ttk.Combobox(
            row,
            state="readonly",
            values=["Port 1", "Port 2", "Port 3", "Port 4"],
            textvariable=self.record_port,
            width=12,
        )
        self.ports.grid(row=1, column=0, sticky="ew", padx=(0, 8), pady=(4, 0))
        ttk.Label(row, text="Slot", style="Card.TLabel").grid(
            row=0, column=1, sticky="w"
        )
        self.slot_box = ttk.Combobox(
            row,
            state="readonly",
            values=[str(k) for k in range(1, 7)],
            textvariable=self.slot,
            width=7,
        )
        self.slot_box.grid(row=1, column=1, sticky="ew", pady=(4, 0))
        self.slot_box.bind(
            "<<ComboboxSelected>>",
            lambda _: self.send("settings", slot=int(self.slot.get())),
        )
        actions = ttk.Frame(row, style="Card.TFrame")
        actions.grid(row=2, column=0, columnspan=2, sticky="w", pady=(5, 0))
        self.rec_btn = ttk.Button(actions, text="Record", width=0, command=self.record)
        self.clear_slot_btn = ttk.Button(actions, text="Clear slot…", width=0, command=self.clear_slot)
        self.finish_btn = ttk.Button(actions, text="Stop & save", width=0, command=lambda: self.send("finish_record"))
        self.cancel_record_btn = ttk.Button(actions, text="Cancel", width=0, command=lambda: self.send("cancel_record"))
        for i, button in enumerate((self.rec_btn, self.clear_slot_btn, self.finish_btn, self.cancel_record_btn)):
            button.grid(row=0, column=i % 2, padx=(0, 6))
        self.slot_summary = self.description(tab, 3, "")
        self.section(tab, 4, "Play against a loop")
        self.slot_hint = self.description(tab, 5, "")
        self.play_slot_btn = ttk.Button(tab, text="Restart with this loop", command=self.play_slot, style="Accent.TButton")
        self.play_slot_btn.grid(row=6, column=0, sticky="ew")
        self.random_btn = ttk.Button(tab, text="Restart with a random loop", command=lambda: self.restart_practice("random"))
        self.random_btn.grid(row=7, column=0, sticky="ew", pady=(4, 0))
        self.section(tab, 8, "Random selection")
        self.description(tab, 9, "A weight of 2 makes a loop twice as likely as 1. Zero skips it.")
        weights = ttk.Frame(tab, style="Card.TFrame")
        weights.grid(row=10, column=0, sticky="ew", pady=(4, 0))
        weights.columnconfigure(0, weight=1)
        ttk.Label(weights, text="Slot weight", style="Card.TLabel").grid(row=1, column=0, sticky="w")
        self.weight = tk.StringVar(value="1")
        ttk.Spinbox(weights, from_=0, to=100, textvariable=self.weight, width=5).grid(
            row=1, column=1, sticky="w", padx=(0, 6)
        )
        self.weight_btn = ttk.Button(
            weights, text="Set weight", width=0, command=self.set_weight
        )
        self.weight_btn.grid(row=1, column=2, sticky="w")
        self.weight_key = None

    def clear_slot(self):
        slot = int(self.slot.get() or 1)
        if slot not in self.occupied():
            return
        params = dict(slot=slot, id=self.selected["id"], pid=self.state["engine"].get("pid"))
        self.app.confirm("Clear short loop?", f"Remove the inputs in slot {slot}? Saved variations are unaffected.",
                         "Clear slot", lambda: self.send("clear_slot", **params))

    def set_weight(self):
        try:
            weight = int(self.weight.get())
            if not 0 <= weight <= 100:
                raise ValueError
        except ValueError:
            self.app.notify("Enter a recording weight from 0 to 100.")
            return
        self.send("weight", slot=int(self.slot.get()), value=weight)

    def build_setup(self, tab):
        self.add_percent_control(tab)
        self.section(tab, 3, "Temporary checkpoint")
        self.check_hint = self.description(tab, 4, "")
        actions = ttk.Frame(tab, style="Card.TFrame")
        actions.grid(row=5, column=0, sticky="ew")
        self.check_btn = ttk.Button(actions, text="Set checkpoint", command=lambda: self.send("checkpoint"))
        self.check_btn.pack(side="left", padx=(0, 6))
        self.restore_check_btn = ttk.Button(actions, text="Restore", width=0, command=lambda: self.send("restore_checkpoint"))
        self.restore_check_btn.pack(side="left")
        self.section(tab, 6, "Library")
        self.notes = self.description(tab, 7, "")
        self.edit_notes_btn = ttk.Button(tab, text="Edit notes…", command=self.edit_notes)
        self.edit_notes_btn.grid(row=8, column=0, sticky="w")
        self.description(tab, 9, "Copy this attempt into its own situation with a separate set of variations.").grid_configure(pady=(12, 5))
        self.save_btn = ttk.Button(tab, text="Copy to library…", command=self.save)
        self.save_btn.grid(row=10, column=0, sticky="w")
        self.del_btn = ttk.Button(tab, text="Delete situation…", command=self.delete)
        self.del_btn.grid(row=11, column=0, sticky="w", pady=(8, 0))
        self.del_btn.grid_remove()

    def edit_notes(self):
        identity = self.selected.get("id")
        if not identity:
            return
        if self.expanded:
            self.toggle_tools()
        self.app.note_editor.focus_set()

    def build_diagnostics(self, tab):
        tab.grid_columnconfigure(0, weight=1)
        self.accuracy_hint = self.description(tab, 0, "")
        self.resync = tk.BooleanVar(value=True)
        self.resync_button = ttk.Checkbutton(
            tab,
            text="Use replay corrections (default)",
            variable=self.resync,
            command=lambda: self.send("settings", resync=self.resync.get()),
        )
        self.resync_button.grid(row=1, column=0, sticky="w")
        self.correction_hint = self.description(tab, 2, "")
        self.reload_btn = ttk.Button(tab, text="Apply and reload here", command=self.reload_corrections)
        self.reload_btn.grid(row=3, column=0, sticky="w", pady=(0, 7))
        area = ttk.Frame(tab, style="Card.TFrame")
        area.grid(row=4, column=0, columnspan=2, sticky="ew")
        area.columnconfigure(0, weight=1)
        self.readout = PracticeTable(area)
        self.readout.grid(row=0, column=0, sticky="ew")
        self.map = tk.Canvas(
            area, width=152, height=145, background=BAR, highlightthickness=0
        )
        self.map.grid(row=2, column=0, sticky="ew", pady=(6, 0))
        self.map.bind("<Configure>", lambda _: self.plot_fighters())
        self.drawn_fighters = None
        self.frame_sources = []
        self.diag = self.description(tab, 5, "")
        self.diag.grid_configure(pady=(8, 0))
        self.diag_value = ""

    def build_live(self, tab):
        tab.columnconfigure(0, weight=1)
        self.add_measurements(tab)
        self.section(tab, 3, "Both fighters")
        self.description(tab, 4, "Pause to inspect this frame. Use Edit frame inputs in All tools to change it.")
        self.live = PracticeTable(tab)
        self.live.grid(row=5, column=0, sticky="ew")
        self.adapter_status = tk.StringVar()
        adapter = ttk.Label(tab, textvariable=self.adapter_status, style="CardDim.TLabel")
        adapter.grid(row=7, column=0, columnspan=2, sticky="ew", pady=(5, 0))
        tab.bind("<Configure>", lambda e: adapter.configure(wraplength=max(1, e.width - 24)), add="+")

    def show_live(self, engine):
        self.adapter_status.set(
            adapter_readout(engine, self.state.get("settings", {}).get("controller"))
        )
        players = engine.get("fighters") or []
        if isinstance(players, dict):
            players = [
                dict(f, port=f.get("port", p))
                for p, f in players.items()
                if isinstance(f, dict)
            ]
        players = sorted(
            (f for f in players if isinstance(f, dict)),
            key=lambda f: int(f.get("port", 0)),
        )[:2]
        rows = {}

        def pair(f, a, b):
            return " / ".join(str(f.get(k, "—")) for k in (a, b))

        for index, f in enumerate(players):

            def single(key, fighter=f):
                v = fighter.get(key)
                try:
                    return f"{float(v):.2f}".rstrip("0").rstrip(".")
                except (ValueError, TypeError):
                    return str(v) if v is not None else "—"

            stats = [
                ("Buttons", button_names(f.get("buttons"))),
                ("Stick X / Y", pair(f, "stick_x", "stick_y")),
                ("C-stick X / Y", pair(f, "cstick_x", "cstick_y")),
                ("L / R", pair(f, "trigger_l", "trigger_r")),
                ("Action", state_name(f.get("state"), fighter_name(f.get("character")))),
                ("Anim frame", single("action_frame")),
                ("Hitboxes", single("active_hitboxes")),
                ("Hitlag", single("hitlag")),
                ("Hitstun", single("hitstun")),
                ("Intangible", single("intangibility")),
                ("Interruptible", {"1": "Yes", "0": "No"}.get(str(f.get("iasa")), "—")),
                (
                    "L-cancel",
                    {"1": "Success", "2": "Miss", "0": "—"}.get(
                        str(f.get("l_cancel")), "—"
                    ),
                ),
                ("Shield", single("shield")),
                ("Jumps left", single("jumps")),
                ("Frame", single("frame")),
            ]
            for name, value in stats:
                rows.setdefault(name, ["—", "—"])[index] = value
        names = {int(p["port"]): p["character"] for p in engine.get("participants", ())}
        headers = [f"{names.get(port, 'Fighter')} · P{port + 1}" for port in
                   (int(f.get("port", i)) for i, f in enumerate(players))]
        self.live.set_rows(("Data", *(headers + ["—", "—"])[:2]),
                           [(label, *data) for label, data in rows.items()] or [("Waiting", "—", "—")])

    def compare_fighters(self, engine):
        rows = []
        for source, key in [("Native", "fighters"), ("Replay", "source_fighters")]:
            data = engine.get(key) or []
            if isinstance(data, dict):
                data = [
                    dict(f, port=f.get("port", p))
                    for p, f in data.items()
                    if isinstance(f, dict)
                ]
            for index, f in enumerate(data):
                if not isinstance(f, dict):
                    continue
                try:
                    port = int(f.get("port", index))
                    x = float(f["x"])
                    y = float(f["y"])
                    if not math.isfinite(x) or not math.isfinite(y):
                        continue
                except (KeyError, ValueError, TypeError):
                    continue
                action = (
                    f.get("state_name")
                    or f.get("action_name")
                    or state_name(f.get("state", f.get("action")), fighter_name(f.get("character")))
                )
                percent = f.get("percent")
                try:
                    damage = f"{float(percent):g}%"
                except (TypeError, ValueError):
                    damage = "—"
                rows.append((port, source, x, y, str(action), damage))
        rows.sort(key=lambda r: (r[0], r[1]))
        if rows == self.drawn_fighters:
            return
        self.drawn_fighters = rows
        self.frame_sources = rows
        measurements = []
        for port in sorted({r[0] for r in rows}):
            pair = {src: (f"{x:.1f}, {y:.1f}", action, damage)
                    for p, src, x, y, action, damage in rows if p == port}
            for index, label in enumerate(("X, Y", "Action", "Damage")):
                values = [pair.get(source, ("—",) * 3)[index] for source in ("Native", "Replay")]
                measurements.append((f"P{port+1} {label}", *values))
        self.readout.set_rows(("Fighter", "Native", "Replay"), measurements)
        self.plot_fighters()

    def plot_fighters(self):
        self.map.delete("all")
        w, h = self.map.winfo_width(), self.map.winfo_height()
        if w < 30 or h < 30:
            return
        rows = self.frame_sources
        xlim = max([105] + [abs(r[2]) * 1.1 for r in rows])
        ylim = max([65] + [abs(r[3]) * 1.15 for r in rows])

        def point(x, y):
            return w / 2 + x * (w - 16) / (2 * xlim), (h - 24) / 2 - y * (h - 36) / (
                2 * ylim
            )

        x0, y0 = point(0, 0)
        self.map.create_line(6, y0, w - 6, y0, fill="#49636e")
        self.map.create_line(x0, 5, x0, h - 24, fill="#49636e")
        for port, source, x, y, *_ in sorted(rows, key=lambda r: r[1], reverse=True):
            px, py = point(x, y)
            size = 6 if source == "Replay" else 3
            color = AMBER if source == "Replay" else "#74dbd2"
            self.map.create_oval(
                px - size,
                py - size,
                px + size,
                py + size,
                outline=color,
                fill="" if source == "Replay" else color,
                width=2,
            )
        self.map.create_text(
            5, h - 12, text="● Native", fill="#74dbd2", anchor="w", font=("Segoe UI", 8)
        )
        self.map.create_text(
            w - 5, h - 12, text="○ Replay", fill=AMBER, anchor="e", font=("Segoe UI", 8)
        )

    def save(self):
        if not self.selected:
            return
        live = self.state.get("engine", {}).get("running")
        d = Dialog(self, "Copy attempt to library" if live else "Save situation setup")
        d.field("title", "Name", self.selected.get("title", ""))
        d.notes(self.state.get("notes", ""))
        d.finish("Save", lambda p: self.send("save", **p))

    def discard_edits(self, first=False):
        desk = self.app
        if desk.transition or desk.pending_selection or desk.form or self.edits_button.instate(["disabled"]):
            return
        active = desk.input_overlay.source()
        if active and active[4]:
            sample, _, _, pid, _ = active
            self.send("discard_inputs", owner=desk.selected["id"], pid=pid, frame=sample["frame"], first=first)

    def save_changes(self):
        engine = self.state.get("engine") or {}
        if (self.app.form or self.app.transition or self.app.pending_selection or self.selected.get("kind") != "version"
                or engine.get("situation_id") != self.selected["id"] or self.save_changes_button.instate(["disabled"])):
            return
        self.app.flush_notes()
        self.app.transition = ("save_changes", self.selected["id"])
        self.send("save_changes", target="game", id=self.selected["id"], asset=self.selected["asset"], pid=engine["pid"])

    def save_variation(self):
        if not self.selected or self.app.form or self.app.transition:
            return
        self.app.flush_notes()
        # Stop on the chosen frame while the player names this attempt.
        self.send("pause")
        box = Dialog(self, "Save variation")
        family = self.state.get("versions", ())
        titles = {v["title"] for v in family}
        number = 1
        while f"Variation {number}" in titles:
            number += 1
        box.field("title", "Name", f"Variation {number}")
        box.finish(
            "Save variation", lambda values: self.app.save_variation(values["title"])
        )
        box.first.selection_range(0, "end")

    def delete(self):
        self.app.delete()

    def record(self):
        if not self.selected:
            return
        slot = int(self.slot.get() or 1)
        port = int(self.record_port.get().split()[-1]) - 1
        if slot in self.occupied():
            self.app.confirm(
                "Replace recording",
                f"Replace the inputs in slot {slot}?",
                "Replace",
                lambda: self.send("record", port=port),
            )
        else:
            self.send("record", port=port)

    def play_slot(self):
        if self.selected:
            self.restart_practice("recorded")

    def occupied(self):
        raw = self.state.get("slots") or []
        if isinstance(raw, dict):
            return {int(k) for k, v in raw.items() if v}
        return {int(x) for x in raw if isinstance(x, (int, str)) and str(x).isdigit()}

    def apply_timing(self):
        recorded = self.selected.get("path") or self.selected.get("asset")
        key, minimum = ("lookback_seconds", 0) if recorded else ("end_offset", 3)
        try:
            value = float(self.timing[key].get())
            if not minimum <= value <= 86400:
                raise ValueError
        except ValueError:
            self.app.notify(f"Enter a duration between {minimum} and 86400 seconds.")
            return False
        if self.state["settings"].get(key) != value:
            self.send("settings", **{key: value})
        return True

    def transport(self, action):
        if not self.selected:
            return
        if self.app.transition or self.app.pending_selection:
            return
        engine = self.state.get("engine", {})
        if action == "toggle_pause" and self.play_intent is not None and engine.get("running"):
            if not self.dragging:
                self.play_intent = not self.play_intent
                self.send("resume" if self.play_intent else "pause")
            return
        if engine.get("running") and not engine.get("presentation_ready", engine.get("ready")):
            return
        if not self.state.get("engine", {}).get("running"):
            if action in ("toggle_pause", "retry") and not self.app.pending_selection and not self.app.transition:
                self.app.choose_situation(self.selected["id"])
            return
        if action == "toggle_pause":
            self.play_intent = self.paused()
            action = "resume" if self.play_intent else "pause"
        self.send(action)

    def paused(self):
        if self.play_intent is not None:
            return not self.play_intent
        eng = self.state.get("engine", {})
        return (
            eng.get("paused") is True or str(eng.get("status", "")).lower() == "paused"
        )

    def display(self, state):
        old = self.state
        item = state.get("engine", {}).get("situation") or {}
        changed = item.get("id") != self.selected.get("id")
        self.selected = item
        self.state = dict(state, notes=item.get("notes", ""))
        self.pending = self.app.pending
        s = state.get("settings", {})
        previous = old.get("settings", {})
        recorded = item.get("path") or item.get("asset")
        if changed:
            self.clip_timeline.cancel_drag()
            self.clip_timeline.clear()
            self.cancel_drag_seek()
            self.dragging = False
            self.pending_trim = None
            if recorded:
                for button in (self.set_start_button, self.set_end_button):
                    button.pack(side="left", before=self.edits_button, padx=(3, 0))
                self.scale.grid_remove()
                self.clip_timeline.grid()
            else:
                self.set_start_button.pack_forget()
                self.set_end_button.pack_forget()
                self.clip_timeline.grid_remove()
                self.scale.grid()
            self.takeover_label.configure(text="Takeover timing" if recorded else "Drill timing")
            self.timing_help.configure(text=(
                "Your first input replaces the recording. Scrub to set an exact handoff or adjust the two points separately."
                if recorded else "Choose your fighter below the game. Set when the other fighter responds in Opponent behavior."))
            self.timing_heading.configure(text="Scrubbing" if recorded else "Loop length")
            self.timing_detail.configure(text=(
                "Seconds to prepare before the mark the next time this replay loads."
                if recorded else "Repeat from the start or your checkpoint. Choose at least three seconds."))
            for widget in (self.takeover_when, self.gate_controls, self.timing_widgets["lookback_seconds"][0]):
                widget.grid() if recorded else widget.grid_remove()
            for widget in (self.loop_button, self.timing_widgets["end_offset"][0]):
                widget.grid_remove() if recorded else widget.grid()
            self.tool_links["timing"][1].configure(text="Choose when you can take control." if recorded else "Set a loop for this drill.")
        if not recorded:
            for widget in self.timing_widgets["end_offset"][1:]:
                widget.state(["!disabled" if s.get("loop") else "disabled"])
        for key, var in self.timing.items():
            if key in s and (changed or previous.get(key) != s[key]):
                var.set(str(s[key]).removesuffix(".0"))
        mode = s.get("opponent_mode", "original")
        responses = state.get("catalog", {}).get("responses", {})
        for key, box in self.reaction_boxes.items():
            labels = responses.get(key, ())
            if labels and (not self.pending or changed):
                options = ("No override", *labels[1:])
                if tuple(box["values"]) != tuple(options):
                    box.configure(values=options)
                if box.current() != s.get(key, 0):
                    box.current(s.get(key, 0))
        self.reset_reactions.state(["!disabled" if any(s.get(key) for key in responses) else "disabled"])
        capabilities = state.get("capabilities") or {}
        modes = capabilities.get("modes") or [
            "original",
            "neutral",
            "shield",
            "di_left",
            "di_right",
            "recorded",
        ]
        ports = state.get("occupied_ports") or self.selected.get("occupied_ports")
        if not ports:
            players = (state.get("engine") or {}).get("fighters") or []
            ports = [
                int(p["port"])
                for p in players
                if isinstance(p, dict) and p.get("port") is not None
            ]
        if not ports:
            ports = [0, 1] if not self.selected.get("path") else list(range(4))
        participants = {
            int(p["port"]): p["character"]
            for p in state.get("engine", {}).get("participants", [])
        }
        by_port = {
            int(p): (
                f"{participants[int(p)]} · Port {int(p) + 1}"
                if int(p) in participants
                else f"Port {int(p) + 1}"
            )
            for p in sorted(ports)
        }
        labels = list(by_port.values())
        selected_label = by_port.get(int(s.get("port", 0)), labels[0])
        self.damage_ports["values"] = labels
        if changed or self.damage_port.get() not in labels:
            self.damage_port.set(selected_label)
        self.ports["values"] = labels
        if changed or self.record_port.get() not in labels or previous.get("port") != s.get("port"):
            other = next(
                (v for v in labels if v != selected_label),
                labels[0],
            )
            self.record_port.set(other)
        self.mode_box["values"] = [MODE_LABELS[m] for m in modes if m in MODE_LABELS]
        self.start_box["values"] = list(OPPONENT_STARTS.values())[:3 if recorded else 2]
        recording = bool(state.get("engine", {}).get("recording"))
        if changed or (recording and not old.get("engine", {}).get("recording")):
            self.opponent_page.set("loops" if recording else "behavior")
            self.switch_opponent_page()
        if not self.pending or changed:
            self.start_box.set(OPPONENT_STARTS.get(s.get("opponent_start"), OPPONENT_STARTS["input"]))
            self.mode.set(MODE_LABELS.get(mode, mode))
            speed = int(s.get("speed", 100))
            self.speed.set(speed)
            self.speed_button.configure(text=f"{speed / 100:g}×")
            self.loop.set(bool(s.get("loop", False)))
            self.boxes.set(bool(s.get("boxes", False)))
            self.resync.set(bool(s.get("resync", True)))
            measurements = state.get("catalog", {}).get("measurements", {})
            self.measure_box["values"] = list(measurements.values())
            self.measure_box.configure(state="readonly" if measurements else "disabled")
            self.measurement.set(
                measurements.get(s.get("feedback", "auto"), "Situation default")
            )
            self.slot.set(str(s.get("slot", 1)))
        self.draw_transport(state.get("engine", {}), s)
        self.sync_input_buttons()
        if self.expanded:
            self.draw_details()

    def sync_input_buttons(self):
        engine = self.state.get("engine") or {}
        enabled = (engine.get("presentation_ready", engine.get("ready")) and not engine.get("seeking")
                   and not self.app.transition and not self.app.pending_selection and not engine.get("recording"))
        for i, button in enumerate(self.input_buttons):
            port, name = self.fighter_labels[i] if i < len(self.fighter_labels) else (None, None)
            label = f"P{port + 1}  {name}" if name else f"P{i+1}"
            for widget in (button, self.editor_buttons[i]):
                if widget["text"] != label:
                    widget.configure(text=label)
                widget.state(["!disabled" if enabled and name else "disabled"])
                if widget is not button:
                    style = "Accent.TButton" if name and self.app.input_overlay.port == port else "TButton"
                    if widget["style"] != style:
                        widget.configure(style=style)

    def draw_details(self):
        if self.tool == "home":
            return
        item = self.selected
        s = self.state.get("settings", {})
        eng = self.state.get("engine") or {}
        recording = bool(eng.get("recording"))
        ready = (eng.get("running") and eng.get("presentation_ready", eng.get("ready"))
                 and not eng.get("seeking") and not recording and not self.app.pending_selection and not self.app.transition)
        recorded = bool(item.get("path") or item.get("asset"))
        if self.tool == "live":
            self.drill_result.configure(text=eng.get("drill_feedback") or
                                        "Choose a skill to measure. Situation default scores built-in drills only.")
            self.show_live(eng)
            return
        if self.tool == "sync":
            self.draw_accuracy(eng, s, recorded, ready)
            return
        if self.tool == "setup":
            self.draw_setup(eng, item, recorded, ready)
            return
        port = s.get("port", 0)
        player = dict(self.fighter_labels).get(port, f"P{port + 1}")
        other, opponent = next(((p, name) for p, name in self.fighter_labels if p != port), (-1, "Opponent"))
        if self.tool == "opponent":
            self.draw_opponent(eng, s, recorded, ready, player, other, opponent)
            return

        if recorded:
            self.takeover_label.configure(text=f"{player} · P{port + 1}")
            _, _, _, cue, _, end = bounds(item, s)
            frame = self.clip_timeline.frame
            can_set = ready and frame is not None and cue <= frame <= end and cue < end
            self.lock_here.state(["!disabled" if can_set else "disabled"])
            unlock, force = input_window(s, cue, end)
            for key, at, default in (("input_unlock", unlock, "Any time"), ("force_at", force, "Off")):
                value, buttons = self.point_controls[key]
                value.configure(text=default if at is None else f"Frame {at}")
                earlier, here, later, clear = buttons
                here.state(["!disabled" if can_set else "disabled"])
                earlier.state(["!disabled" if ready and at is not None and at > cue + 1 else "disabled"])
                later.state(["!disabled" if ready and at is not None and at < end else "disabled"])
                clear.state(["!disabled" if ready and at is not None else "disabled"])
            if eng.get("takeover") == port:
                summary = f"You control {player}. Restart to try the timing again."
            elif eng.get("replay_muted", 0) & (1 << port):
                summary = (f"Replay off. You take over at frame {unlock}." if unlock is not None
                           else "Replay off. You control this fighter from the start.")
            elif eng.get("force_suppressed") and force is not None:
                summary = "Replay back on. Restart to use the handoff again."
            elif force is not None and force == unlock:
                summary = f"Replay until frame {force}, then you play."
            elif force is not None:
                summary = (f"First input from frame {unlock}, or automatic at {force}." if unlock is not None
                           else f"First input or frame {force}, whichever comes first.")
            elif unlock is not None:
                summary = f"First input from frame {unlock} takes over."
            else:
                summary = "Play at any time with your first input."
            self.takeover_when.configure(text=summary)
        self.timed_btn.state(["!disabled" if ready else "disabled"])
        self.timed_btn.configure(text=f"Restart as {player}")
        self.restart_note.configure(text="Restart to try your timing from the clip start." if recorded else "")

    def draw_opponent(self, eng, s, recorded, ready, player, other, opponent):
        slots = self.occupied()
        mode = s.get("opponent_mode", "original")
        chosen = int(s.get("slot", 1))
        muted = other >= 0 and eng.get("replay_muted", 0) & (1 << other)
        self.opponent_label.configure(text=f"Opponent · {opponent}  P{other + 1}" if other >= 0 else "Opponent")
        title = eng.get("opponent_track_title")
        if not title:
            title = self.selected.get("title", "Variation") if self.selected.get("kind") == "version" else "Original"
        if muted:
            status = f"Turn on {opponent} under Replay inputs to play these inputs."
        elif eng.get("recording"):
            status = "Recording · Short loops"
        else:
            status = f"Current · {title}" if recorded else f"Playing as {player}"
            if eng.get("opponent_active"):
                slot = eng.get("response_slot")
                if slot:
                    status += f"  ·  Loop {slot} active" if slot in slots else f"  ·  Slot {slot} is empty"
                elif mode != "original" or any(s.get(key) for key in self.reaction_boxes):
                    status += "  ·  Behavior active"
        self.opponent_status.configure(text=status)
        self.opponent_restart.configure(text=f"Restart as {player} · P{s.get('port', 0) + 1}")
        self.opponent_restart.state(["!disabled" if ready else "disabled"])
        if recorded:
            self.track_section.grid()
            self.draw_tracks(s, other, ready and other >= 0)
            _, _, _, cue, _, end = bounds(self.selected, s)
            self.frame_row.grid()
            self.frame_trigger.state(["!disabled" if ready and cue <= self.clip_timeline.frame <= end else "disabled"])
            frame = s.get("opponent_frame")
            if frame is not None and s.get("opponent_start") == "frame":
                frame = max(cue + 1, min(frame, end))
                self.frame_readout.configure(text=f"Frame {frame}")
            else:
                self.frame_readout.configure(text="")
        else:
            self.track_section.grid_remove()
            self.frame_row.grid_remove()
        self.draw_slots(eng, s, ready, player, opponent)
        if mode == "recorded":
            help_text = (f"{opponent} repeats loop {chosen}. Change it under Short loops." if chosen in slots
                         else f"Slot {chosen} is empty. Choose or record one under Short loops.")
        elif mode == "random":
            if not slots:
                help_text = "Record a response under Short loops to use this option."
            elif ready and self.random_btn.instate(["disabled"]):
                help_text = "Set a loop weight above zero under Short loops."
            else:
                help_text = "Pick one loop by weight and repeat it. Adjust weights under Short loops."
        elif mode == "original":
            help_text = (f"{opponent} follows the recording except for reactions below." if recorded
                         else "No replay for this drill. The opponent stays idle except for reactions below.")
        elif mode == "shine_oos":
            help_text = "Only Fox and Falco can shine out of shield."
        else:
            help_text = f"{opponent} switches to this behavior at the chosen time."
        self.opponent_help.configure(text=help_text)

    def draw_setup(self, eng, item, recorded, ready):
        kind = item.get("kind")
        self.check_hint.configure(text="Save the current frame and restore it paused. " + (
            "Retry still goes to the clip start. Moving the start clears the checkpoint."
            if recorded else "Retry starts the drill here too."))
        self.check_btn.configure(text="Replace checkpoint" if eng.get("checkpoint_available") else "Set checkpoint")
        note = self.state.get("notes") or item.get("notes") or ""
        self.notes.configure(text=str(note))
        self.notes.grid() if note else self.notes.grid_remove()
        self.edit_notes_btn.configure(text="Edit notes…" if note else "Add notes…")
        self.del_btn.configure(text="Remove replay…" if kind == "replay" else "Delete situation…")
        self.del_btn.grid() if kind in ("custom", "replay") else self.del_btn.grid_remove()
        for button in (self.save_btn, self.check_btn, self.damage_btn):
            button.state(["!disabled" if ready else "disabled"])
        self.restore_check_btn.state(["!disabled" if ready and eng.get("checkpoint_available") else "disabled"])

    def draw_slots(self, eng, s, ready, player, opponent):
        slots = self.occupied()
        recording = bool(eng.get("recording"))
        chosen = int(s.get("slot", 1))
        weights = self.state.get("weights") or {}
        def weight_for(n):
            return weights.get(str(n), weights.get(n, 1))
        weight_key = (self.selected.get("id"), chosen, weight_for(chosen))
        if weight_key != self.weight_key:
            self.weight.set(str(weight_for(chosen)))
            self.weight_key = weight_key
        counts = self.state.get("slot_frames") or {}
        total = sum(weight_for(n) for n in slots)
        info = []
        for n in sorted(slots):
            frames = counts.get(n, counts.get(str(n)))
            duration = f"{frames}f  ·  {frames/FPS:.2f}s" if frames else "Saved"
            chance = f"{weight_for(n)/total:.0%}" if total else "Off"
            info.append(f"Slot {n}   {duration}   ·   Chance {chance}")
        if recording:
            info = [f"Recording slot {eng.get('slot', chosen)}   ·   {eng.get('active_slot_frames', 0)} frames",
                    "Cancel discards the loop and keeps your attempt."]
        elif chosen not in slots:
            info.insert(0, f"Slot {chosen} is empty.")
        self.slot_summary.configure(text="\n".join(info))
        trigger = s.get("opponent_start", "input")
        when = ("at clip start" if trigger == "clip" else f"at {self.frame_readout['text'].lower()}"
                if trigger == "frame" else "on your first input")
        self.slot_hint.configure(text=f"Play as {player}. {opponent} starts looping {when}. Change the timing in Behavior.")
        for button in (self.finish_btn, self.cancel_record_btn):
            button.grid() if recording else button.grid_remove()
        for button in (self.rec_btn, self.clear_slot_btn):
            button.grid_remove() if recording else button.grid()
        for picker in (self.ports, self.slot_box):
            picker.configure(state="disabled" if recording else "readonly")
        for button, enabled in [
            (self.weight_btn, chosen in slots and not recording),
            (self.rec_btn, ready), (self.finish_btn, recording), (self.clear_slot_btn, ready and chosen in slots),
            (self.play_slot_btn, ready and chosen in slots), (self.random_btn, ready and total > 0),
        ]:
            button.state(["!disabled" if enabled else "disabled"])

    @staticmethod
    def replay_mismatch(eng):
        report = eng.get("fidelity_report") or {}
        mismatch = report.get("first_divergence")
        if (report.get("status") != "diverged" or not mismatch or eng.get("seeking")
                or eng.get("modified_attempt") or eng.get("takeover", -1) >= 0
                or eng.get("recording") or eng.get("replay_muted") or eng.get("opponent_active")
                or eng.get("opponent_track_title") or not eng.get("source_fighters")):
            return None
        # Checks run asynchronously. Don't warn about a later frame after
        # rewinding, or a fork that is supposed to differ from the match.
        frame = eng.get("frame")
        if frame is None or mismatch["frame"] > frame:
            return None
        return mismatch

    def draw_accuracy(self, eng, s, recorded, ready):
        report = eng.get("fidelity_report") or {}
        mismatch = self.replay_mismatch(eng)
        if not recorded:
            status = "This drill has no source replay."
        elif not eng.get("source_fighters"):
            status = "No recorded fighter data for this frame."
        elif mismatch:
            status = (f"First difference at frame {mismatch['frame']} · P{mismatch['port'] + 1} {mismatch['field']}"
                      f"\nNative {mismatch['actual']:g}  ·  Replay {mismatch['expected']:g}")
        elif (eng.get("modified_attempt") or eng.get("takeover", -1) >= 0 or eng.get("recording")
              or eng.get("opponent_track_title") or eng.get("opponent_active") or eng.get("replay_muted")):
            status = "Inputs changed. Differences from the match are expected."
        elif report.get("status") == "match":
            status = f"{report['compared_rows']:,} fighter samples matched in the last check."
        else:
            status = "Partial comparison. Only frames with data from both sources can be checked."
        self.accuracy_hint.configure(text=status)
        self.resync_button.state(["!disabled" if recorded else "disabled"])
        preferred = s.get("resync", True)
        active = eng.get("resync_active", preferred)
        pending = active != preferred
        if pending:
            hint = "Reload here to apply the change. This clears temporary checkpoints."
        elif active and eng.get("assisted"):
            hint = "Use recorded position, facing and damage before each unedited frame when available."
        elif active:
            hint = "Corrections enabled. No correction data loaded."
        else:
            hint = "Position, facing and damage corrections are off. Replay inputs and setup still apply."
        self.correction_hint.configure(text=hint if recorded else "")
        self.reload_btn.grid() if pending and recorded else self.reload_btn.grid_remove()
        self.reload_btn.state(["!disabled" if ready else "disabled"])
        self.compare_fighters(eng)
        value = eng.get("detail") or ""
        if active and eng.get("assisted") and "corrections" in eng:
            count = eng["corrections"]
            label = "adjustment" if count == 1 else "adjustments"
            message = f"{count:,} fighter {label} during playback. Both fighters can be adjusted in one frame."
            value = message + ("\n" + value if value else "")
        if value != self.diag_value:
            self.diag.configure(text=value)
            self.diag_value = value


class LibraryNameDialog(simpledialog.Dialog):
    def __init__(self, parent, title, initial="", *, move_title=None, other_names=()):
        self.initial = initial
        self.move_title = move_title
        self.other_names = {name.casefold() for name in other_names}
        super().__init__(parent, title=title)

    def body(self, parent):
        ttk.Label(parent, text="Name").grid(row=0, column=0, sticky="w")
        self.entry = ttk.Entry(parent, width=38)
        self.entry.grid(row=1, column=0, sticky="ew", pady=(3, 5))
        self.entry.insert(0, self.initial)
        self.entry.selection_range(0, "end")
        self.move = tk.BooleanVar(self, value=self.move_title is not None)
        if self.move_title is not None:
            short = self.move_title if len(self.move_title) <= 32 else self.move_title[:31] + "…"
            ttk.Checkbutton(parent, text=f'Move “{short}” into this folder',
                            variable=self.move).grid(row=2, column=0, sticky="w")
        self.error = ttk.Label(parent, foreground="#9d3522")
        self.error.grid(row=3, column=0, sticky="w")
        return self.entry

    def validate(self):
        name = self.entry.get().strip()
        if not name or name.casefold() in self.other_names:
            self.error.configure(text="Enter a name." if not name else "A folder already has that name.")
            return False
        return True

    def apply(self):
        self.result = self.entry.get().strip(), self.move.get()


class TrainerApp:
    def __init__(self, root, session):
        self.root = root
        self.session = session
        self.worker = SessionWorker(session)
        self.worker.start()
        self.state = {}
        self.items = {}
        self.catalog_key = None
        self.selected = {}
        self.closing = False
        self.pending = 0
        self.pending_selection = None
        self.selection_request = None
        self.switch_job = self.version_cover_job = None
        self.switch_timer_active = False
        self.notice = ""
        self.notice_until = 0.0
        self.root.title("Melee Training Lab")
        self.layout_file = session.data / "desk-layout.json"
        layout = read_json(self.layout_file, {})
        self.folder_id = layout.get("library_folder", ALL_FOLDERS)
        self.folder_names = {}
        self.folder_ids = [ALL_FOLDERS, None]
        max_width = max(825, root.winfo_screenwidth() - 48)
        max_height = max(600, root.winfo_screenheight() - 105)
        width = min(max_width, max(825, layout.get("width", 1360)))
        height = min(max_height, max(600, layout.get("height", 850)))
        self.root.geometry(f"{width}x{height}")
        self.root.minsize(825, min(640, height))
        self.normal_size = (width, height)
        if layout.get("maximized") and root.tk.call("tk", "windowingsystem") == "win32":
            root.state("zoomed")
        self.font = ("Segoe UI", 10)
        self.style()
        self.root.rowconfigure(0, weight=1)
        self.root.columnconfigure(0, weight=1)
        body = ttk.Panedwindow(root, orient="horizontal")
        body.grid(row=0, column=0, sticky="nsew")
        game = ttk.Frame(body, padding=(12, 8, 8, 6))
        self.sidebar = ttk.Frame(body, style="Card.TFrame", width=340, padding=(8, 8, 8, 6))
        self.sidebar.grid_propagate(False)
        body.add(game, weight=1)
        body.add(self.sidebar, weight=0)
        self.sidebar_width = layout.get("sidebar_width")

        def fit_sidebar(width):
            preferred = self.sidebar_width or min(385, max(332, round(width * .25)))
            size = min(max(300, preferred), max(300, width - 470))
            if width > 1 and body.sashpos(0) != width - size:
                body.sashpos(0, width - size)

        def fit_desk(event):
            fit_sidebar(event.width)
            if self.root.state() == "normal":
                self.normal_size = (self.root.winfo_width(), self.root.winfo_height())

        def grab_divider(event):
            self.dragging_sidebar = str(body.identify(event.x, event.y)) != ""

        def finish_divider(_):
            if self.dragging_sidebar:
                self.dragging_sidebar = False
                self.sidebar_width = body.winfo_width() - body.sashpos(0)
                fit_sidebar(body.winfo_width())

        self.dragging_sidebar = False
        body.bind("<Configure>", fit_desk)
        body.bind("<ButtonPress-1>", grab_divider, add="+")
        body.bind("<ButtonRelease-1>", finish_divider, add="+")
        self.build_sidebar()
        self.build_library(self.panel_pages["library"])
        if layout.get("library_filter") in KINDS and layout["library_filter"] != "Hidden":
            self.filter.set(layout["library_filter"])
        self.mode = "practice"
        self.transition = None
        self.masked_actions = 0
        self.presented_key = None
        self.opened_id = self.opened_path = None
        self.form = None
        self.workspace = game
        self.note_id = None
        self.note_timer = None
        self.note_drafts = {}
        self.queued_notes = {}
        self.note_baseline = ""
        self.build_workspace(game)
        self.input_overlay = InputOverlay(self, self.player.canvas)
        self.practice.add_overlay_switches(self.input_overlay)
        self.show_panel("library")
        root.bind("<F5>", lambda _: self.toggle_playback())
        root.bind("<F6>", lambda _: self.practice.transport("retry") if self.form is None else None)
        root.bind("<space>", self.playback_key)
        self.held_release_keys = set()
        for button in ("A", "B", "X", "Y", "Z", "L", "R"):
            root.bind(f"<Shift-KeyPress-{button}>", lambda e, name=button: self.release_key(e, name))
        root.bind("<KeyRelease>", lambda e: self.held_release_keys.discard(e.keysym.upper()), add="+")
        root.bind("<FocusOut>", lambda _: self.held_release_keys.clear(), add="+")
        self.status = tk.StringVar(value="Opening the lab…")
        self.status_strip = ttk.Label(
            root,
            textvariable=self.status,
            style="Status.TLabel",
            anchor="w",
            padding=(15, 6),
        )
        self.show_status(True)
        root.bind("<Control-f>", self.search_library)
        root.bind("<Control-Shift-R>", self.show_recordings)
        root.bind("<Control-n>", lambda _: self.new())
        self.mac_shortcuts = root.tk.call("tk", "windowingsystem") == "aqua"
        root.bind("<Command-o>" if self.mac_shortcuts else "<Control-o>", lambda _: self.open_replay())
        root.bind(
            "<Escape>", lambda _: self.form.cancel() if self.form is not None else None
        )
        self.add_menus()
        root.protocol("WM_DELETE_WINDOW", self.close)
        if self.mac_shortcuts:
            root.createcommand("::tk::mac::Quit", self.close)
        self.next_full_poll = 0.0
        self.tick_job = root.after(30, self.tick)

    def toggle_playback(self):
        if self.form is None and self.selected and not self.transition and not self.pending_selection:
            self.practice.transport("toggle_pause")

    def playback_key(self, event):
        # Preserve normal typing, focused button activation and combobox behavior.
        if event.widget in (self.root, self.library, self.player.canvas,
                            self.practice.screen, self.practice.scale, self.practice.clip_timeline):
            self.toggle_playback()
            return "break"

    def release_key(self, event, name):
        if (self.form or self.transition or self.pending_selection or self.mode != "practice"
                or event.widget.winfo_toplevel() != self.root
                or event.widget.winfo_class() in {"Text", "Entry", "Spinbox", "TEntry", "TSpinbox", "TCombobox", "Menu"}
                or event.state & 0x2000C):
            return
        if name in self.held_release_keys:
            return "break"
        self.held_release_keys.add(name)
        overlay = self.input_overlay
        active = overlay.source()
        if not active or not active[4]:
            return
        sample, players, port, pid, _ = active
        if port not in dict(players):
            return
        if overlay.port is not None and self.panel.get() == "inputs":
            if overlay.editor.key == (self.selected["id"], pid, sample["frame"], port):
                overlay.editor.release(name)
        elif sample.get("pads") and sample["pads"][port][0] & BUTTONS[name]:
            self.send("release_input", owner=self.selected["id"], pid=pid, frame=sample["frame"],
                      port=port, button=name)
        return "break"

    def add_menus(self):
        menus = tk.Menu(self.root)
        library = tk.Menu(menus, tearoff=False)
        library.add_command(label="Open replay…", accelerator="Command+O" if self.mac_shortcuts else "Ctrl+O",
                            command=self.open_replay)
        library.add_command(label="Share situation…", command=self.share_situation)
        library.add_command(
            label="New situation…", accelerator="Ctrl+N", command=self.new
        )
        library.add_command(
            label="Find a situation",
            accelerator="Ctrl+F",
            command=self.search_entry.focus_set,
        )
        library.add_command(label="Replay folders…", command=self.source)
        library.add_command(label="Bookmark buttons…", command=lambda: BookmarkButtonsDialog(self))
        if has_retail_engine():
            library.add_command(label="Choose Melee ISO…", command=lambda: select_iso(
                self.root, profile_directory() / "game-disc.json"))
        library.add_command(label="Rescan replays", command=self.scan)
        library.add_command(label="Save setup as…", command=self.save)
        library.add_command(label="Delete saved situation…", command=self.delete)
        library.add_separator()
        library.add_command(label="Exit", command=self.close)
        menus.add_cascade(label="Library", menu=library)
        playback = tk.Menu(menus, tearoff=False)
        playback.add_command(label="Play / pause", accelerator="Space", command=self.toggle_playback)
        playback.add_command(label="Retry from clip start", accelerator="F6", command=lambda: self.practice.transport("retry"))
        playback.add_separator()
        playback.add_checkbutton(label="Controller inputs", variable=self.input_overlay.enabled,
                                 command=self.input_overlay.set_enabled)
        playback.add_checkbutton(label="Fighter states when paused", variable=self.input_overlay.states_enabled,
                                 command=self.input_overlay.set_enabled)
        menus.add_cascade(label="Playback", menu=playback)
        debug = tk.Menu(menus, tearoff=False)
        debug.add_command(label="Replay accuracy", command=self.show_replay_accuracy)
        menus.add_cascade(label="Debug", menu=debug)
        if getattr(sys, "frozen", False) and sys.platform in UPDATE_ASSETS:
            self.updates = UpdateMenu(self, menus)
        self.root.configure(menu=menus)

    def show_replay_accuracy(self):
        if not self.practice.selected or self.mode != "practice":
            self.notify("Open a replay to check accuracy.")
            return
        self.show_panel("tools")
        self.practice.show_tool("sync")

    def style(self):
        style = ttk.Style()
        themes = style.theme_names()
        if "vista" in themes:
            style.theme_use("vista")
        elif "clam" in themes:
            style.theme_use("clam")
        self.root.configure(bg=PAPER)
        style.configure(".", font=self.font, background=PAPER, foreground=INK)
        style.configure("TFrame", background=PAPER)
        style.configure("TLabel", background=PAPER)
        style.configure("Panel.Toolbutton", anchor="center", padding=(4, 5))
        style.map("Panel.Toolbutton", foreground=[("selected", TEAL)], background=[("selected", TINT)])
        style.configure("Card.TFrame", background=WHITE)
        style.configure("Card.TLabel", background=WHITE)
        style.configure("Dim.TLabel", foreground=MUTED)
        style.configure("CardDim.TLabel", background=WHITE, foreground=MUTED)
        style.configure("Section.TLabel", font=("Segoe UI", 13, "bold"))
        style.configure("Title.TLabel", font=("Segoe UI", 18, "bold"))
        style.configure(
            "Library.TLabel", background=WHITE, font=("Segoe UI", 16, "bold")
        )
        style.configure(
            "TButton", padding=(9, 5), background=WHITE, foreground=INK, borderwidth=1
        )
        style.map(
            "TButton",
            background=[("active", "#e6eeef")],
            foreground=[("disabled", "#79888c")],
        )
        style.configure(
            "Accent.TButton", background=TEAL, foreground=WHITE, bordercolor=TEAL
        )
        style.map(
            "Accent.TButton",
            background=[("disabled", PAPER), ("pressed", "#004c47"), ("active", "#005954")],
            bordercolor=[("disabled", LINE)],
            foreground=[("disabled", "#79888c"), ("!disabled", WHITE)],
        )
        style.configure(
            "Treeview",
            fieldbackground=WHITE,
            background=WHITE,
            foreground=INK,
            rowheight=31,
            borderwidth=0,
        )
        if style.theme_use() == "vista":
            # Windows draws the themed button background itself.
            style.configure(
                "Accent.TButton", foreground=TEAL, font=("Segoe UI", 10, "bold")
            )
            style.map(
                "Accent.TButton",
                foreground=[("disabled", "#79888c"), ("!disabled", TEAL)],
            )
        self.library_font = tkfont.Font(root=self.root, font=self.font)
        self.library_heading_font = self.library_font.copy()
        self.library_heading_font.configure(weight="bold")
        style.map(
            "Treeview",
            background=[("selected", TINT)],
            foreground=[("selected", "#005b59")],
        )
        style.configure(
            "Treeview.Heading",
            anchor="w",
            background=WHITE,
            foreground=MUTED,
            font=("Segoe UI", 9, "bold"),
            padding=(4, 5),
        )
        style.configure(
            "TNotebook", background=PAPER, borderwidth=0, tabmargins=(0, 0, 0, 0)
        )
        style.configure("TNotebook.Tab", padding=(12, 6), foreground=MUTED)
        style.map(
            "TNotebook.Tab",
            background=[("selected", WHITE)],
            foreground=[("selected", TEAL)],
        )
        style.configure(
            "Status.TLabel", background=BAR, foreground="#f3f6f6", font=("Segoe UI", 9)
        )
        style.configure("TCombobox", arrowsize=12, padding=(4, 3))
        style.configure("TEntry", padding=(5, 4))
        style.configure("TSpinbox", padding=(4, 3))

    def build_sidebar(self):
        self.sidebar.columnconfigure(0, weight=1)
        self.sidebar.rowconfigure(1, weight=1)
        nav = ttk.Frame(self.sidebar, style="Card.TFrame")
        nav.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        self.panel = tk.StringVar(self.root, value="library")
        self.panel_nav = tk.StringVar(self.root, value="library")
        self.panel_pages = {name: ttk.Frame(self.sidebar, style="Card.TFrame")
                            for name in ("library", "tools", "inputs")}
        buttons = []
        for col, (name, label) in enumerate((("library", "Situations"), ("tools", "Practice tools"))):
            btn = ttk.Radiobutton(nav, text=label, style="Panel.Toolbutton", variable=self.panel_nav,
                                  value=name, command=lambda n=name: self.show_panel(n))
            btn.grid(row=0, column=col, sticky="ew")
            nav.columnconfigure(col, weight=1, uniform="nav")
            buttons.append(btn)
        self.library_button, self.tools_button = buttons

    def show_panel(self, name):
        if name == "inputs" and self.input_overlay.port is None:
            return
        if self.panel.get() == "inputs" and name != "inputs" and self.input_overlay.port is not None:
            self.input_overlay.return_panel = name
            self.input_overlay.close_editor()
            return
        self.panel.set(name)
        self.panel_nav.set("library" if name == "library" else "tools")
        self.input_overlay.sync_edit_port()
        for key, page in self.panel_pages.items():
            if key == name:
                page.grid(row=1, column=0, sticky="nsew")
            else:
                page.grid_remove()
        self.practice.expanded = name == "tools"
        if self.practice.expanded:
            self.practice.show_tool("home")

    def mount_frame_editor(self, overlay):
        page = self.panel_pages["inputs"]
        page.columnconfigure(0, weight=1)
        page.rowconfigure(1, weight=1)
        canvas = tk.Canvas(page, background=WHITE, highlightthickness=0, borderwidth=0, width=1, height=1)
        canvas.grid(row=1, column=0, sticky="nsew")
        bar = ttk.Scrollbar(page, orient="vertical", command=canvas.yview)
        bar.grid(row=1, column=1, sticky="ns")
        bar.grid_remove()

        def scroll_bounds(first, last):
            bar.set(first, last)
            if float(first) == 0 and float(last) >= 1:
                bar.grid_remove()
            else:
                bar.grid()

        canvas.configure(yscrollcommand=scroll_bounds)
        editor = PadEditor(canvas, overlay)
        window = canvas.create_window(0, 0, anchor="nw", window=editor)
        canvas.bind("<Configure>", lambda e: canvas.itemconfigure(window, width=e.width))
        editor.bind("<Configure>", lambda _: canvas.configure(scrollregion=canvas.bbox("all")), add="+")
        bind_panel_scrolling(editor, canvas)
        return editor

    def show_frame_editor(self):
        self.practice.sync_input_buttons()
        self.show_panel("inputs")

    def hide_frame_editor(self, return_to):
        if self.panel.get() == "inputs":
            self.show_panel(return_to)

    def search_library(self, _event=None):
        if self.form is None:
            self.show_panel("library")
            self.search_entry.focus_set()
        return "break"

    def build_library(self, left):
        left.columnconfigure(0, weight=1)
        left.rowconfigure(4, weight=1)
        heading = ttk.Frame(left, style="Card.TFrame")
        heading.grid(row=0, column=0, sticky="ew", pady=(0, 9))
        heading.columnconfigure(0, weight=1)
        title = ttk.Label(heading, text="Library", style="Library.TLabel")
        title.grid(row=0, column=0, sticky="w")
        opener = ttk.Button(heading, text="Open replay…", command=self.open_replay)
        opener.grid(row=0, column=1, sticky="e")

        def fit_heading(event):
            narrow = title.winfo_reqwidth() + opener.winfo_reqwidth() + 5 > event.width
            opener.grid(row=int(narrow), column=0 if narrow else 1, sticky="w" if narrow else "e")

        heading.bind("<Configure>", fit_heading)
        self.search = tk.StringVar()
        search_row = ttk.Frame(left, style="Card.TFrame")
        search_row.grid(row=2, column=0, sticky="ew", pady=(0, 6))
        ttk.Label(search_row, text="Find", style="Card.TLabel").pack(
            side="left", padx=(0, 7)
        )
        self.search_entry = ttk.Entry(search_row, textvariable=self.search, width=18)
        self.search_entry.pack(side="left", fill="x", expand=True)
        self.search_entry.bind("<Escape>", self.clear_library_filters)
        self.search_entry.bind("<Down>", self.focus_library_results)
        self.search.trace_add("write", lambda *_: self.draw_library())
        self.filter = tk.StringVar(value="All situations")
        filters = ttk.Frame(left, style="Card.TFrame")
        filters.grid(row=3, column=0, sticky="ew", pady=(0, 8))
        filters.columnconfigure((0, 1), weight=1, uniform="filters")
        filt = self.kind_picker = ttk.Combobox(
            filters,
            textvariable=self.filter,
            values=list(KINDS),
            state="readonly",
            width=10,
        )
        filt.grid(row=0, column=0, sticky="ew", padx=(0, 3))
        filt.bind("<<ComboboxSelected>>", lambda _: self.draw_library())
        self.folder_picker = ttk.Combobox(filters, state="readonly", width=10, values=("All folders", "Unfiled"),
                                          postcommand=self.update_folder_picker)
        self.folder_picker.grid(row=0, column=1, sticky="ew", padx=(3, 0))
        self.folder_picker.current(0)
        self.folder_picker.bind("<<ComboboxSelected>>", self.choose_folder)
        self.folder_picker.bind("<Escape>", self.clear_library_filters)
        list_frame = ttk.Frame(left, style="Card.TFrame")
        list_frame.grid(row=4, column=0, sticky="nsew")
        list_frame.rowconfigure(0, weight=1)
        list_frame.columnconfigure(0, weight=1)
        self.library = LibraryList(list_frame, font=self.library_font, heading_font=self.library_heading_font)
        self.library.grid(row=0, column=0, sticky="nsew")
        self.library_name_width = 230

        def fit_library(event):
            width = max(1, event.width - 20)
            if width == self.library_name_width:
                return
            self.library_name_width = width
            if self.library.get_children():
                labels = library_labels(self.items.values(), self.format_library_names)
                for identity in self.library.get_children():
                    if identity in labels:
                        self.library.set(identity, "situation", self.filed_label(self.items[identity], labels[identity]))

        self.library.bind("<Configure>", fit_library, add="+")
        bar = ttk.Scrollbar(list_frame, orient="vertical", command=self.library.yview)
        self.library.configure(yscrollcommand=bar.set)
        bar.grid(row=0, column=1, sticky="ns")
        self.empty_search = ttk.Frame(list_frame, style="Card.TFrame", padding=8)
        self.empty_library_text = tk.StringVar(value="No matching situations")
        ttk.Label(self.empty_search, textvariable=self.empty_library_text, style="Card.TLabel").pack()
        ttk.Button(self.empty_search, text="Show all situations",
                   command=self.clear_library_filters).pack(pady=(7, 0))
        filt.bind("<Escape>", self.clear_library_filters)
        self.library.bind("<Escape>", self.clear_library_filters)
        self.library.bind("<<TreeviewSelect>>", self.choose)
        self.library.bind("<Double-1>", self.play_library_row)
        self.library.bind("<F2>", self.rename_library_row)
        self.library.bind("<Button-3>", self.library_context)
        if self.library.tk.call("tk", "windowingsystem") == "aqua":
            self.library.bind("<Button-2>", self.library_context)
            self.library.bind("<Control-Button-1>", self.library_context)
        self.library.bind("<Shift-F10>", self.library_context)
        self.library.bind("<Menu>", self.library_context)
        self.count = tk.StringVar()
        footer = ttk.Frame(left, style="Card.TFrame")
        footer.grid(row=5, column=0, sticky="ew", pady=(6, 2))
        footer.columnconfigure(0, weight=1)
        ttk.Label(footer, textvariable=self.count, style="CardDim.TLabel").grid(row=0, column=0, sticky="w")
        self.organize_button = ttk.Menubutton(footer, text="Organize")
        self.organize_button.grid(row=0, column=1, sticky="e")
        self.organize_menu = tk.Menu(self.organize_button, tearoff=False,
                                     postcommand=self.fill_organize_menu)
        self.organize_button.configure(menu=self.organize_menu)
        self.scan_text = tk.StringVar()
        self.scan_label = ttk.Label(left, textvariable=self.scan_text, style="CardDim.TLabel", wraplength=230)
        self.scan_label.grid(row=6, column=0, sticky="w", pady=(6, 0))
        self.scan_label.grid_remove()
        self.repair_folders = ttk.Button(left, text="Locate missing replay folder…", command=self.source)
        self.repair_folders.grid(row=7, column=0, sticky="w", pady=(6, 0))
        self.repair_folders.grid_remove()

    def display_scan(self, scan):
        missing = scan.get("missing_folders", [])
        message = scan.get("message", "") if scan.get("running") or scan.get("errors", 0) > len(missing) else ""
        if self.scan_text.get() != message:
            self.scan_text.set(message)
            self.scan_label.grid() if message else self.scan_label.grid_remove()
        if missing:
            label = ("Locate missing replay folder…" if len(missing) == 1
                     else f"Locate {len(missing)} missing replay folders…")
            if self.repair_folders.cget("text") != label:
                self.repair_folders.configure(text=label)
            if not self.repair_folders.winfo_manager():
                self.repair_folders.grid()
        elif self.repair_folders.winfo_manager():
            self.repair_folders.grid_remove()

    def build_workspace(self, right):
        right.columnconfigure(0, weight=1)
        right.rowconfigure(2, weight=1)
        heading = self.match_heading = ttk.Frame(right)
        heading.grid(row=0, column=0, sticky="ew", pady=(0, 6))
        heading.columnconfigure(0, weight=1)
        header = self.header = ttk.Frame(heading)
        header.grid(row=0, column=0, sticky="ew")
        header.columnconfigure(0, weight=1)
        self.title = tk.StringVar(value="Melee Training Lab")
        self.subtitle = tk.StringVar(value="Select a situation from the library.")
        ttk.Label(header, textvariable=self.title, style="Title.TLabel").grid(
            row=0, column=0, sticky="w"
        )
        ttk.Label(header, textvariable=self.subtitle, style="Dim.TLabel").grid(
            row=1, column=0, sticky="w"
        )
        self.version_ids = []
        self.version_bar = ttk.Frame(heading)
        self.version_bar.columnconfigure(1, weight=1)
        self.version_bar.grid(row=1, column=0, sticky="ew")
        self.version_label = ttk.Label(self.version_bar, text="Unsaved variation · From")
        # The first edit reveals the source picker and its longer status label.
        # Reserve its natural width before either widget is shown or hidden.
        self.version_bar.columnconfigure(0, minsize=self.version_label.winfo_reqwidth() + 5)
        self.version_label.configure(text="Variation")
        self.version_label.grid(row=0, column=0, sticky="w", padx=(0, 5))
        self.version_box = ttk.Combobox(self.version_bar, state="readonly", width=19)
        self.version_box.grid(row=0, column=1, sticky="ew")
        self.version_box.bind("<<ComboboxSelected>>", self.choose_version)
        self.version_box.bind("<F2>", self.rename_variation)
        self.rename_editor = None
        self.rename_id = None
        self.recordings_button = ttk.Button(self.version_bar, text="Pair recordings…", command=self.show_recordings)
        self.recordings_button.grid(row=0, column=2, padx=(4, 0))
        self.version_bar.rowconfigure(0, minsize=max(self.version_box.winfo_reqheight(),
                                                     self.recordings_button.winfo_reqheight()))
        self.rename_variation_btn = ttk.Button(self.version_bar, text="Rename…", command=self.rename_variation)
        self.delete_variation_btn = ttk.Button(self.version_bar, text="Delete variation…", command=self.delete)
        self.version_bar.grid_remove()
        heading.bind("<Configure>", lambda _: self.fit_version_bar())
        self.player = SituationPlayer(right, self.session, canvas_factory=PracticeSurface)
        self.player.grid(row=2, column=0, sticky="nsew")
        self.player.canvas.hide_game("Choose a situation")
        self.practice = PracticePane(self.player, self, self.player.canvas, self.panel_pages["tools"])
        self.build_details(self.panel_pages["library"])

    def build_details(self, library):
        self.title_id = self.title_timer = None
        self.title_baseline = ""
        self.queued_titles = {}
        self.title_drafts = {}
        self.title_edit = tk.StringVar(master=library)
        self.title_status = tk.StringVar(master=library)
        self.title_caption = tk.StringVar(master=library, value="Situation title")
        field = ttk.Frame(library, style="Card.TFrame")
        field.grid(row=6, column=0, sticky="ew", pady=(6, 0))
        field.columnconfigure(0, weight=1)
        ttk.Label(field, textvariable=self.title_caption, style="Card.TLabel").grid(row=0, column=0, sticky="w")
        ttk.Label(field, textvariable=self.title_status, style="CardDim.TLabel").grid(row=0, column=1, sticky="e")
        self.title_editor = ttk.Entry(field, textvariable=self.title_edit, font=self.library_heading_font,
                                      width=1, state="disabled")
        self.title_editor.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(3, 0))
        self.title_edit.trace_add("write", self.title_modified)
        self.title_editor.bind("<FocusOut>", self.commit_title)
        self.title_editor.bind("<Return>", self.commit_title)
        self.title_editor.bind("<Escape>", self.revert_title)
        self.title_editor.bind("<Control-s>", self.commit_title)
        note_heading = ttk.Frame(library, style="Card.TFrame")
        self.note_heading = note_heading
        note_heading.grid(row=7, column=0, sticky="ew", pady=(6, 3))
        ttk.Label(note_heading, text="Notes", style="Card.TLabel").pack(
            side="left"
        )
        self.note_status = tk.StringVar()
        ttk.Label(note_heading, textvariable=self.note_status, style="CardDim.TLabel").pack(
            side="right"
        )
        self.note_editor = tk.Text(
            library,
            height=3,
            width=1,
            wrap="word",
            undo=True,
            font=self.font,
            background=WHITE,
            foreground=INK,
            padx=9,
            pady=6,
            relief="flat",
            highlightthickness=1,
            highlightbackground=LINE,
            highlightcolor=TEAL,
        )
        self.note_editor.grid(row=8, column=0, sticky="ew")
        self.note_editor.configure(state="disabled")
        self.note_editor.bind("<<Modified>>", self.note_modified)
        self.note_editor.bind("<FocusOut>", lambda _: self.flush_notes())
        self.note_editor.bind("<Control-s>", self.save_notes_key)
        self.note_editor.bind("<Tab>", self.next_focus)
        if self.root.tk.call("tk", "windowingsystem") == "aqua":
            self.title_editor.bind("<Command-s>", self.commit_title)
            self.note_editor.bind("<Command-s>", self.save_notes_key)

    def title_modified(self, *_):
        if not self.title_id:
            return
        if self.title_timer:
            self.root.after_cancel(self.title_timer)
        self.title_status.set("Editing…")
        self.title_timer = self.root.after(550, self.commit_title)

    def set_title_text(self, identity, title):
        self.title_id = None
        self.title_edit.set(title)
        self.title_editor.xview_moveto(0)
        self.title_id = identity

    def revert_title(self, _event=None):
        if self.title_timer:
            self.root.after_cancel(self.title_timer)
            self.title_timer = None
        self.set_title_text(self.title_id, self.queued_titles.get(self.title_id, self.title_baseline))
        self.title_status.set("Saving…" if self.title_id in self.queued_titles else "")
        return "break"

    def commit_title(self, event=None, *, leaving=False):
        if self.title_timer:
            self.root.after_cancel(self.title_timer)
            self.title_timer = None
        identity = self.title_id
        if not identity:
            return "break"
        value = self.title_edit.get().strip()
        if not value:
            # Leave the field empty while the player is typing a replacement.
            if event or leaving:
                return self.revert_title()
            self.title_status.set("Enter a title")
            return "break"
        if (event or leaving) and self.title_edit.get() != value:
            self.set_title_text(identity, value)
        if value != self.queued_titles.get(identity, self.title_baseline):
            self.title_drafts[identity] = self.queued_titles[identity] = value
            self.title_status.set("Saving…")
            self.send("rename_situation", id=identity, title=value, inline=True)
        elif identity not in self.queued_titles:
            self.title_status.set("")
        return "break"

    def display_title(self, row):
        identity, saved = row.get("id"), row.get("title", "")
        if identity not in self.queued_titles and self.title_drafts.get(identity) == saved:
            self.title_drafts.pop(identity, None)
        if identity == self.title_id:
            if (identity in self.queued_titles or self.title_timer or saved == self.title_baseline
                    or self.title_edit.get().strip() != self.title_baseline):
                return
        else:
            self.commit_title(leaving=True)
        self.title_caption.set("Variation title" if row.get("kind") == "version" else "Situation title")
        self.title_baseline = saved
        self.title_editor.configure(state="normal" if identity else "disabled")
        self.set_title_text(identity, self.title_drafts.get(identity, saved))
        self.title_status.set("Saving…" if identity in self.queued_titles else "")

    def next_focus(self, event):
        event.widget.tk_focusNext().focus_set()
        return "break"

    def save_notes_key(self, event=None):
        self.flush_notes()
        return "break"

    def note_modified(self, event=None):
        if not self.note_editor.edit_modified():
            return
        self.note_editor.edit_modified(False)
        if self.note_id is None:
            return
        if self.note_timer is not None:
            self.root.after_cancel(self.note_timer)
        self.note_status.set("Editing…")
        self.note_timer = self.root.after(450, self.flush_notes)

    def flush_notes(self):
        self.commit_title(leaving=True)
        if self.note_timer is not None:
            self.root.after_cancel(self.note_timer)
            self.note_timer = None
        identity = self.note_id
        if identity is None:
            return
        value = self.note_editor.get("1.0", "end-1c")
        if value == self.queued_notes.get(identity, self.note_baseline):
            return
        self.queued_notes[identity] = value
        self.note_drafts[identity] = value
        self.note_status.set("Saving…")
        self.send("notes", id=identity, text=value)

    def display_note(self, identity, saved):
        # A save can be acknowledged while a newer selection is suppressing
        # its snapshot. Keep the draft until this row's catalog catches up.
        if identity not in self.queued_notes and self.note_drafts.get(identity) == saved:
            self.note_drafts.pop(identity, None)
        if identity == self.note_id:
            if (
                saved == self.note_baseline
                or identity in self.queued_notes
                or self.note_timer is not None
                or self.note_editor.get("1.0", "end-1c") != self.note_baseline
            ):
                return
        else:
            self.flush_notes()
        self.note_id = identity
        self.note_baseline = saved
        self.note_editor.configure(state="normal")
        self.note_editor.delete("1.0", "end")
        self.note_editor.insert("1.0", self.note_drafts.get(identity, saved))
        self.note_editor.edit_reset()
        self.note_editor.edit_modified(False)
        self.note_editor.configure(state="normal" if identity else "disabled")
        self.note_status.set("Saving…" if identity in self.queued_notes else "")

    def cue_for(self, item):
        return self.session.version_cue(item)

    def switch_timer(self, active):
        # Tk and the session worker both need short waits during handoff. The
        # default Windows timer can round each wait to an entire video frame.
        if bool(getattr(self, "switch_timer_active", False)) == active or not hasattr(ctypes, "windll"):
            return
        if active:
            self.switch_timer_active = ctypes.windll.winmm.timeBeginPeriod(1) == 0
        else:
            ctypes.windll.winmm.timeEndPeriod(1)
            self.switch_timer_active = False

    def choose_situation(self, identity, *, version=False):
        self.switch_timer(version)
        if self.input_overlay.port is not None:
            self.input_overlay.close_editor()
        if self.form is not None:
            self.form.destroy()
        self.flush_notes()
        if self.switch_job is not None:
            self.root.after_cancel(self.switch_job)
        if self.version_cover_job is not None:
            self.root.after_cancel(self.version_cover_job)
            self.version_cover_job = None
        self.practice.cancel_drag_seek()
        self.opened_id = self.pending_selection = identity
        self.opened_path = self.items.get(identity, {}).get("path")
        action = "version" if version else "enter"
        self.transition = (action, identity)

        def launch():
            self.switch_job = None
            if version:
                self.send("version", id=identity, practice=True)
            else:
                self.send("enter", id=identity, paused=True)

        def show_cover(wait_for_render=True):
            self.version_cover_job = None
            if self.form is not None:
                return
            if self.pending_selection == identity:
                row = self.items[identity]
                self.display(dict(self.state, selected_id=identity, library_settings=self.session.settings_for(row),
                                  notes=row.get("notes", ""), versions=self.session.version_family(self.items, row)),
                             provisional=True)
            elif self.selected.get("id") == identity and not self.practice.screen.visible:
                engine = self.state.get("engine") or {}
                if engine.get("situation_id") == identity and engine.get("presentation_ready"):
                    if self.present_game(engine):
                        return
                    if wait_for_render:
                        # Give a ready native window its first present. If its
                        # shaders take longer, paint a still underneath it.
                        self.version_cover_job = self.root.after(240, lambda: show_cover(False))
                        return
                self.display(self.state, provisional=True)

        if version:
            # A resident variation can present its own frame directly. Opening,
            # decoding and scaling a fallback image first stalls Tk's event loop.
            launch()
            self.version_cover_job = self.root.after(120, show_cover)
        else:
            self.switch_job = self.root.after(100, launch)
            show_cover()

    def save_variation(self, title):
        self.transition = ("save_version", self.selected["id"])
        self.practice.screen.hide_game("Saving variation…")
        self.send("save_version", title=title, target="game", frame=self.cue_for(self.selected))

    def show_recordings(self, event=None):
        if self.form is not None or self.transition or self.pending_selection:
            return "break"
        if not self.selected:
            self.notify("Select a situation to compare its recordings.")
            return "break"
        self.input_overlay.editor.flush()
        sheet = RecordingPicker(self, bind_panel_scrolling)
        engine = self.state.get("engine") or {}
        if (engine.get("pid") and engine.get("ready") and not engine.get("paused")
                and not engine.get("seeking") and engine.get("situation_id") == self.selected["id"]):
            sheet.resume_pid = engine["pid"]
            self.send("pause")
        sheet.request()
        return "break"

    def choose_version(self, event=None):
        index = self.version_box.current()
        if not 0 <= index < len(self.version_ids):
            return
        if self.transition and self.transition[0] not in ("enter", "version"):
            return
        identity = self.version_ids[index]
        if identity != (self.pending_selection or self.selected.get("id")):
            self.choose_situation(identity, version=True)

    def rename_variation(self, event=None):
        item = self.selected
        if (item.get("kind") != "version" or self.transition or self.pending_selection
                or self.form is not None or self.rename_editor is not None):
            return
        self.rename_id = item["id"]
        self.rename_editor = bar = ttk.Frame(self.version_bar)
        bar.place(x=0, y=0, relwidth=1, relheight=1)
        ttk.Label(bar, text="Name").pack(side="left", padx=(0, 6))
        name = ttk.Entry(bar)
        name.insert(0, item["title"])
        name.pack(side="left", fill="x", expand=True)

        def save(event=None):
            title = name.get().strip()
            if not title:
                self.notify("Enter a name for this variation.")
                name.focus_set()
                return "break"
            self.send("rename_version", id=item["id"], title=title)
            self.close_rename()
            return "break"

        ttk.Button(bar, text="Save", width=6, command=save).pack(side="left", padx=(6, 0))
        ttk.Button(bar, text="Cancel", width=7, command=self.close_rename).pack(side="left", padx=(4, 0))
        name.bind("<Return>", save)
        name.bind("<Escape>", lambda _: self.close_rename())
        name.focus_set()
        name.selection_range(0, "end")
        return "break"

    def close_rename(self, *, focus=True):
        self.rename_editor.destroy()
        self.rename_editor = self.rename_id = None
        if focus:
            self.version_box.focus_set()
        return "break"

    def fit_version_bar(self):
        if not self.version_ids:
            return
        available = self.match_heading.winfo_width()
        actions = ((self.rename_variation_btn, self.delete_variation_btn)
                   if self.selected.get("kind") == "version" else ())
        fixed = self.version_bar.columnconfigure(0, "minsize") + self.recordings_button.winfo_reqwidth() + 4
        fixed += sum(button.winfo_reqwidth() + 4 for button in actions)
        picker = self.version_box.winfo_reqwidth()
        stacked = available < fixed + picker * 2 // 3
        for col, button in enumerate(actions):
            button.grid(row=int(stacked), column=(col + 1 if stacked else col + 3),
                        sticky="e", padx=(4, 0), pady=(2 if stacked else 0, 0))

        # Choose the row from the controls that can be used in this situation.
        # The currently visible subset changes when a take is edited or cleared.
        bar_width = fixed + picker
        same_row = available >= self.header.winfo_reqwidth() + bar_width + 18
        self.match_heading.columnconfigure(1, minsize=bar_width + 12 if same_row else 0)
        self.version_bar.grid(row=0 if same_row else 1, column=1 if same_row else 0, sticky="ew",
                              padx=(12 if same_row else 0, 0), pady=(0 if same_row else 3, 0))

    def display_versions(self, family, selected):
        if self.rename_id and self.rename_id != selected:
            self.close_rename(focus=False)
        variation = self.selected.get("kind") == "version"
        if not family:
            self.version_bar.grid_remove()
            self.match_heading.columnconfigure(1, minsize=0)
            self.version_ids = []
            return
        engine = self.state.get("engine") or {}
        dirty = selected == engine.get("situation_id") and engine.get("modified_attempt")
        label = ("Unsaved changes · In" if variation else "Unsaved variation · From") if dirty else "Variation"
        if self.version_label.cget("text") != label:
            self.version_label.configure(text=label)
        for widget in (self.version_label, self.version_box):
            if len(family) > 1 or variation or dirty:
                widget.grid()
            else:
                widget.grid_remove()
        if variation:
            for button in (self.rename_variation_btn, self.delete_variation_btn):
                button.state(["disabled" if self.transition or self.pending_selection else "!disabled"])
        else:
            self.rename_variation_btn.grid_remove()
            self.delete_variation_btn.grid_remove()
        self.version_ids = [v["id"] for v in family]
        names = []
        for version in family:
            label = (
                "Original" if version["id"] == version["root_id"] else version["title"]
            )
            if version["depth"] > 1:
                label = "  " * (version["depth"] - 1) + "↳ " + label
            display = label
            suffix = 1
            while display in names:
                suffix += 1
                display = f"{label} ({suffix})"
            names.append(display)
        if tuple(self.version_box["values"]) != tuple(names):
            self.version_box.configure(values=names)
        if selected in self.version_ids:
            self.version_box.current(self.version_ids.index(selected))
        self.fit_version_bar()

    def new(self):
        cat = self.state.get("catalog", {})
        fighters = cat.get("fighters") or FIGHTERS
        stages = cat.get("stages") or STAGES
        d = Dialog(self, "Create a training situation")
        d.field("title", "Name", "")
        d.field(
            "player", "Player", "Fox" if "Fox" in fighters else fighters[0], fighters
        )
        d.field(
            "opponent",
            "Opponent",
            "Marth" if "Marth" in fighters else fighters[-1],
            fighters,
        )
        d.field(
            "stage",
            "Stage",
            "Battlefield" if "Battlefield" in stages else stages[0],
            stages,
        )
        d.notes()
        d.finish("Create", lambda p: self.create_and_show("new", p))

    def create_and_show(self, action, params):
        self.flush_notes()
        self.folder_id = ALL_FOLDERS
        self.folder_picker.current(0)
        self.search.set("")
        self.filter.set("All situations")
        self.draw_library()
        self.send(action, **params)

    def source(self):
        ReplayFoldersDialog(self)

    def open_replay(self, path=None):
        if not path:
            directory = self.state.get("settings", {}).get("replay_dir")
            path = filedialog.askopenfilename(parent=self.root, title="Open replay or shared situation",
                                              initialdir=directory if directory and Path(directory).is_dir() else None,
                                              filetypes=[("Replays and situations", ("*.slp", "*.mtlab")),
                                                         ("Training Lab situation", "*.mtlab"),
                                                         ("Slippi replay", "*.slp"), ("All files", "*")])
        if path:
            if self.form is not None:
                self.form.cancel()
            self.notify(f"Opening {Path(path).name}…")
            self.create_and_show("open_replay", {"path": str(path)})

    def share_situation(self, item=None):
        item = item or self.selected
        if not item or not (item.get("path") or item.get("asset")):
            self.notify("Open a replay or a recorded situation to share it.")
            return
        root_id = item.get("root_id", item["id"])
        source = self.items.get(root_id, item)
        engine = self.state.get("engine") or {}
        if (self.selected and self.selected.get("root_id", self.selected.get("id")) == root_id
                and (engine.get("modified_attempt") or engine.get("recording"))):
            if not messagebox.askokcancel(
                "Share saved recordings?",
                "This file includes the original and all saved variations. "
                "To include your current edits, cancel and save the variation first.",
                parent=self.root,
            ):
                return
        title = re.sub(r'[\\/:*?"<>|\x00-\x1f]', "-", source["title"]).strip(" .") or "Situation"
        path = filedialog.asksaveasfilename(
            parent=self.root, title="Share situation and saved variations",
            initialfile=title[:100] + SITUATION_EXTENSION, defaultextension=SITUATION_EXTENSION,
            filetypes=[("Training Lab situation", "*.mtlab")],
        )
        if path:
            self.flush_notes()
            self.notify("Saving shared situation…")
            self.send("export_situation", id=item["id"], path=str(path))

    def scan(self):
        if not self.state.get("settings", {}).get("replay_dir"):
            self.source()
        else:
            self.send("scan")

    def save(self):
        if not self.selected:
            return
        d = Dialog(self, "Save situation setup")
        d.field("title", "Name", self.selected.get("title", ""))
        d.notes(self.note_editor.get("1.0", "end-1c"))
        d.finish("Save", lambda p: self.create_and_show("save", p))

    def show_status(self, visible):
        # A transient message must not resize the game underneath the player.
        if visible:
            if not self.status_strip.winfo_manager():
                self.status_strip.place(x=8, rely=1, y=-6, anchor="sw")
                self.status_strip.lift()
        else:
            self.status_strip.place_forget()

    def notify(self, text):
        self.notice = text
        self.notice_until = time.monotonic() + 8
        self.status.set(text)
        self.show_status(True)

    def confirm(self, title, prompt, action, accept):
        box = Dialog(self, title)
        ttk.Label(box.body, text=prompt, style="Card.TLabel", wraplength=480).grid(
            row=0, column=0, sticky="w"
        )
        box.finish(action, lambda _: accept())
        return box

    def delete(self):
        item = self.selected
        kind = item.get("kind")
        if kind not in ("custom", "version", "replay") or self.transition or self.pending_selection or self.form:
            return
        identity = item["id"]
        description = {"version": "variation", "replay": "replay"}.get(kind, "situation")
        prompt = f'Delete “{item["title"]}” from your library?'
        if any(row.get("parent_id") == identity for row in self.items.values()):
            prompt += " Its saved child variations will stay in the library."
        active = self.state.get("has_practice_attempt")
        if active:
            prompt += " This also deletes its current practice attempt."
        engine = self.state.get("engine") or {}
        playing = (
            engine.get("situation_id") == identity and engine.get("ready")
            and not engine.get("paused") and not engine.get("seeking")
        )
        if playing:
            self.send("pause")

        def resume_on_cancel():
            if (self.selected.get("id") == identity and not self.transition
                    and self.state.get("engine", {}).get("pid") == engine.get("pid")):
                self.send("resume")

        def remove():
            self.flush_notes()
            self.input_overlay.close_editor()
            self.player.forget_situation(identity)
            self.transition = ("delete", identity)
            self.send("delete", id=identity, expected_kind=kind)

        box = self.confirm(f"Delete {description}", prompt, f"Delete {description}", remove)
        if playing:
            box.on_cancel = resume_on_cancel
        if active:
            def save_first():
                box.destroy()
                self.practice.save_variation()
            ttk.Button(box.body, text="Save attempt as a new variation…", command=save_first).grid(
                row=1, column=0, sticky="w", pady=(8, 0)
            )

    @staticmethod
    def mask_action(action, params):
        return action in ("seek", "retry", "watch", "practice", "reload_corrections")

    def send(self, action, **params):
        if self.closing:
            return
        if action in ("enter", "leave", "switch", "select", "version", "save_version", "save_changes", "save", "seek", "retry",
                      "step", "backstep", "framemode", "pause", "resume", "discard_inputs", "delete", "control", "replay_input"):
            self.input_overlay.editor.flush()
        if action in ("enter", "leave", "switch", "version", "save_version", "save_changes", "pair_recordings"):
            self.presented_key = None
        if self.mask_action(action, params):
            self.masked_actions += 1
            if action != "seek" and self.selected:
                self.player.reset_picture()
                engine = self.state.get("engine", {})
                if engine.get("modified_attempt"):
                    self.player.hold_native(engine.get("frame"))
                if self.selected.get("asset") or self.selected.get("path"):
                    self.player.picture(self.cue_for(self.selected), original=not engine.get("modified_attempt"))
        if action in ("select", "enter", "switch", "version"):
            self.flush_notes()
            self.pending_selection = params["id"]
            self.selection_request = params
        self.pending += 1
        self.worker.tasks.put((action, params))
        if self.tick_job is not None:
            self.root.after_cancel(self.tick_job)
            self.tick_job = self.root.after(5, self.tick)

    def choose(self, event=None):
        picked = self.library.selection()
        if not picked:
            return
        selected = picked[0]
        current = self.pending_selection or self.state.get("selected_id")
        if selected in self.items and selected != self.library_anchor(current):
            self.choose_situation(selected)

    def play_library_row(self, event):
        if self.library.identify_row(event.y) in self.library.selection():
            self.toggle_playback()
        return "break"

    def focus_library_results(self, _event=None):
        results = self.library.get_children()
        if results:
            first = (self.library.selection() or results)[0]
            self.library.focus_set()
            self.library.focus(first)
            self.library.selection_set(first)
            self.library.see(first)
            self.choose()
        return "break"

    def selected_library_row(self):
        picked = self.library.selection()
        return self.items.get(picked[0]) if picked else None

    def rename_library_row(self, event=None, *, item=None):
        item = item or self.selected_library_row()
        if item:
            title = "Rename variation" if item["kind"] == "version" else "Rename situation"
            initial = item.get("custom_title") or library_labels([item])[item["id"]].splitlines()[0]
            result = LibraryNameDialog(self.root, title, initial).result
            if result:
                self.send("rename_situation", id=item["id"], title=result[0])
        return "break"

    def new_library_folder(self, item):
        family = self.items.get(item.get("root_id"), item) if item else None
        title = library_labels([family])[family["id"]].splitlines()[0] if family else None
        result = LibraryNameDialog(self.root, "New folder", move_title=title,
                                   other_names=self.folder_names.values()).result
        if result:
            name, move = result
            self.send("create_folder", name=name, situation_id=item["id"] if move and item else None)

    def rename_library_folder(self, identity):
        result = LibraryNameDialog(self.root, "Rename folder", self.folder_names[identity],
                                   other_names=(v for k, v in self.folder_names.items() if k != identity)).result
        if result:
            self.send("rename_folder", id=identity, name=result[0])

    def delete_library_folder(self, identity):
        if messagebox.askyesno("Delete folder", f'Delete “{self.folder_names[identity]}”? '
                               'Its situations will stay in the library under Unfiled.', parent=self.root):
            self.send("delete_folder", id=identity)

    def fill_organize_menu(self):
        self.build_organize_menu(self.organize_menu, self.selected_library_row())

    def build_organize_menu(self, menu, item):
        menu.delete(0, "end")
        if item:
            menu.add_command(label="Rename variation…" if item["kind"] == "version" else "Rename situation…",
                             accelerator="F2", command=lambda: self.rename_library_row(item=item))
            if item.get("path") or item.get("asset"):
                menu.add_command(label="Share situation…", command=lambda: self.share_situation(item))
            if item["kind"] == "bookmark" or item.get("hidden"):
                hide = not item.get("hidden")
                menu.add_command(label="Hide bookmark" if hide else "Restore bookmark",
                                 command=lambda: self.send("set_bookmark_hidden", id=item["id"], hidden=hide))
            if self.folder_names:
                if not hasattr(menu, "move_menu"):
                    menu.move_menu = tk.Menu(menu, tearoff=False)
                move = menu.move_menu
                move.delete(0, "end")
                def add_destination(label, identity):
                    move.add_command(label=label, state="disabled" if identity == item.get("folder_id") else "normal",
                                     command=lambda: self.send("move_situation", id=item["id"], folder_id=identity))
                for identity, name in self.folder_names.items():
                    add_destination(name, identity)
                move.add_separator()
                add_destination("Unfiled", None)
                menu.add_cascade(label="Move to folder", menu=move)
            menu.add_separator()
        menu.add_command(label="New folder…", command=lambda: self.new_library_folder(item))
        folder = self.folder_id
        if folder in self.folder_names:
            menu.add_command(label="Rename folder…", command=lambda: self.rename_library_folder(folder))
            menu.add_command(label="Delete folder…", command=lambda: self.delete_library_folder(folder))

    def library_context(self, event):
        if event.type == tk.EventType.ButtonPress:
            item = self.items.get(self.library.identify_row(event.y))
            x, y = event.x_root, event.y_root
        else:
            item = self.selected_library_row()
            bounds = self.library.bbox(item["id"]) if item else ()
            x = self.library.winfo_rootx() + 12
            y = self.library.winfo_rooty() + (bounds[1] + bounds[3] if bounds else 12)
        if not hasattr(self, "library_popup"):
            self.library_popup = tk.Menu(self.library, tearoff=False)
        self.build_organize_menu(self.library_popup, item)
        self.library_popup.tk_popup(x, y)
        return "break"

    def update_folder_picker(self):
        self.folder_ids = [ALL_FOLDERS, None, *self.folder_names]
        if self.folder_id not in self.folder_ids:
            self.folder_id = ALL_FOLDERS
        names = [f'Folder “{name}”' if name.casefold() in {"all folders", "unfiled"} else name
                 for name in self.folder_names.values()]
        if self.folder_id == ALL_FOLDERS:
            assigned = (self.selected_library_row() or {}).get("folder_id")
            if assigned in self.folder_names:
                index = self.folder_ids.index(assigned) - 2
                names[index] = "✓ " + names[index]
        self.folder_picker.configure(values=("All folders", "Unfiled", *names))
        self.folder_picker.current(self.folder_ids.index(self.folder_id))

    def choose_folder(self, _event=None):
        index = self.folder_picker.current()
        if 0 <= index < len(self.folder_ids):
            self.folder_id = self.folder_ids[index]
            self.update_folder_picker()
            self.draw_library()

    def clear_library_filters(self, _event=None):
        self.filter.set("All situations")
        self.folder_id = ALL_FOLDERS
        self.folder_picker.current(0)
        if self.search.get():
            self.search.set("")
        else:
            self.draw_library()
        self.search_entry.focus_set()
        return "break"

    def library_anchor(self, identity):
        kind = self.filter.get()
        show_versions = kind == "Saved variations" or (self.search.get().strip() and kind != "Has variations")
        item = self.items.get(identity, {})
        while item.get("kind") == "version":
            if show_versions and self.library.exists(item["id"]):
                break
            parent = self.items.get(item.get("parent_id"))
            if not parent:
                break
            item = parent
        return item.get("id", identity)

    def neighboring_rows(self, identity):
        order = self.library.get_children()
        anchor = identity if identity in order else self.library_anchor(identity)
        if anchor in order:
            middle = order.index(anchor)
            for distance in range(1, 9):
                for index in (middle + distance, middle - distance):
                    if 0 <= index < len(order) and order[index] in self.items:
                        yield self.items[order[index]]

    def format_library_names(self, names):
        return fit_row_pair(names, self.library_name_width, self.library_font.measure, " vs. ")

    def filed_label(self, row, label):
        if self.folder_id != ALL_FOLDERS or not row.get("folder_id"):
            return label
        folder = self.folder_names.get(row["folder_id"])
        if not folder:
            return label
        # The library has three lines. Share the mark/date or title line
        # when present, keeping the names and matchup on their own lines.
        lines = label.split("\n")
        if len(lines) < 3:
            lines.append("")
        title = row["kind"] != "bookmark" or row.get("custom_title")
        index = 0 if lines[2] and title else 2
        separator = "  [" if lines[index] else "["
        measure = (self.library_heading_font if index == 0 else self.library_font).measure
        lines[index] = fit_row_pair((lines[index], folder), self.library_name_width - measure("]"),
                                     measure, separator) + "]"
        return "\n".join(lines)

    def draw_library(self):
        if not hasattr(self, "library"):
            return
        needle = self.search.get().casefold().strip()
        kind = KINDS[self.filter.get()]
        labels = library_labels(self.items.values(), self.format_library_names,
                                lambda pair: fit_row_pair(pair, self.library_name_width,
                                                          self.library_heading_font.measure, " vs. "))
        terms = re.findall(r"\bmark \d+\b|\S+", " ".join(needle.split()))

        def matches(row):
            if not terms:
                return True
            names = ("title", "player", "opponent", "player_name", "opponent_name", "connect_code", "opponent_code",
                     "notes", "opponent_character",
                     "stage", "date", "kind", "path")
            folder = self.folder_names.get(row["folder_id"], "") if row.get("folder_id") else ""
            text = " ".join((labels[row["id"]], folder, *(str(row.get(k, "")) for k in names))).casefold()
            return all(
                bool(re.search(r"\b" + re.escape(term) + r"\b", text))
                if term.startswith("mark ") else term in text
                for term in terms
            )

        families = defaultdict(list)
        for row in self.items.values():
            if row.get("kind") != "version":
                continue
            root_id = row.get("root_id")
            if root_id not in self.items:
                root_id = row.get("parent_id")
                seen = {row["id"]}
                while root_id in self.items and self.items[root_id].get("kind") == "version" and root_id not in seen:
                    seen.add(root_id)
                    root_id = self.items[root_id].get("parent_id")
            if root_id in self.items:
                families[root_id].append(row)
        def visible(row):
            if self.folder_id != ALL_FOLDERS and row.get("folder_id") != self.folder_id:
                return False
            if kind == "hidden":
                if not row.get("hidden") or row.get("parent_id") in self.items:
                    return False
                return matches(row) or any(matches(child) for child in families.get(row["id"], ()))
            if row.get("hidden"):
                return False
            if kind == "family":
                children = families.get(row["id"])
                return bool(children) and (matches(row) or any(matches(child) for child in children))
            if kind and row.get("kind") != kind:
                return False
            if not needle and not kind and row.get("kind") == "version" and row.get("parent_id") in self.items:
                return False
            return matches(row)

        items = [row for row in self.items.values() if visible(row)]
        previous = self.library.yview()
        children = self.library.get_children()
        if children:
            self.library.delete(*children)
        for item in items:
            label = self.filed_label(item, labels[item["id"]])
            self.library.insert("", "end", iid=item["id"], values=(label,))
        if items or not (needle or kind or self.folder_id != ALL_FOLDERS):
            self.empty_search.grid_remove()
        else:
            empty_text = ("No situations with variations" if kind == "family" and not needle
                          else "No hidden bookmarks" if kind == "hidden" and not needle
                          else "No situations in this folder" if self.folder_id != ALL_FOLDERS and not needle and not kind
                          else "No matching situations")
            self.empty_library_text.set(empty_text)
            self.empty_search.grid(row=0, column=0)
            self.empty_search.tkraise()
        sel = self.library_anchor(
            self.pending_selection or self.state.get("selected_id")
        )
        if previous:
            self.library.yview_moveto(previous[0])
        filters_changed = getattr(self, "library_filters", None) != (kind, needle, self.folder_id)
        self.library_filters = kind, needle, self.folder_id
        if sel and self.library.exists(str(sel)):
            self.library.selection_set(str(sel))
            if filters_changed:
                self.library.see(str(sel))
        noun = (
            "result"
            if needle
            else {"bookmark": "bookmark", "hidden": "hidden bookmark",
                  "drill": "drill", "replay": "replay"}.get(kind, "situation")
        )
        self.count.set(f"{len(items):,} {noun}{'' if len(items) == 1 else 's'}")

    def tick(self):
        self.tick_job = None
        if self.closing:
            return
        delay = 120
        try:
            delay = self.service_events()
        except Exception:
            # pythonw has no console. Keep the most recent stack on this
            # machine so an interrupted presentation can be diagnosed.
            try:
                (self.session.data / "desktop-error.log").write_text(traceback.format_exc(), encoding="utf-8")
            except OSError:
                pass
            raise
        finally:
            # The worker also finishes native seeks through these polls. A
            # transient error drawing one snapshot must never stop that loop.
            if not self.closing:
                self.tick_job = self.root.after(delay, self.tick)

    def service_events(self):
        while True:
            try:
                action, params, state, error = self.worker.results.get_nowait()
            except queue.Empty:
                break
            if action:
                self.pending = max(0, self.pending - 1)
                if self.mask_action(action, params):
                    self.masked_actions = max(0, self.masked_actions - 1)
                if action in ("select", "enter", "switch", "version"):
                    # In A → B → A, the two A requests have the same id.
                    # Only the most recent request can finish the transition.
                    if self.switch_job is not None or params is not self.selection_request:
                        continue
                    if self.pending_selection and self.pending_selection != params["id"]:
                        continue
                    if state is None and error is None:  # superseded in the command queue
                        continue
                    if error or (state or {}).get("selected_id") == self.pending_selection:
                        self.pending_selection = None
                        if error:
                            self.switch_timer(False)
            else:
                self.worker.poll_queued = False
            if action == "recording_matrix":
                if isinstance(self.form, RecordingPicker) and self.form.identity == params["id"]:
                    if error:
                        self.form.failed(error)
                    elif (state or {}).get("recording_matrix"):
                        self.form.populate(state["recording_matrix"])
                    else:
                        self.form.failed("The situation changed. Read its recordings again.")
                continue
            if (action == "rename_situation" and params.get("inline")
                    and self.queued_titles.get(params["id"]) == params["title"]):
                identity = params["id"]
                del self.queued_titles[identity]
                if identity == self.title_id:
                    if not error:
                        self.title_baseline = params["title"]
                    if self.title_edit.get().strip() == params["title"]:
                        self.title_status.set("Could not save" if error else "Saved")
            if (
                action == "notes"
                and self.queued_notes.get(params["id"]) == params["text"]
            ):
                identity = params["id"]
                del self.queued_notes[identity]
                if identity == self.note_id:
                    if not error:
                        self.note_baseline = params["text"]
                    if self.note_editor.get("1.0", "end-1c") == params["text"]:
                        self.note_status.set("Could not save" if error else "Saved")
            if (
                self.transition
                and action == self.transition[0]
                and (
                    action in ("leave", "save_version")
                    or self.transition[1] == params.get("id")
                )
            ):
                self.transition = None
            if error:
                if action == "pair_recordings" and isinstance(self.form, RecordingPicker):
                    self.form.failed(error)
                if action == "patch_inputs":
                    self.input_overlay.editor.result(error, params, {})
                if action in ("enter", "version"):
                    if self.version_cover_job is not None:
                        self.root.after_cancel(self.version_cover_job)
                        self.version_cover_job = None
                    self.practice.screen.hide_game(error)
                    self.practice.pause_button.configure(text="Retry")
                    self.practice.pause_button.state(["!disabled"])
                self.status.set(error)
                self.show_status(True)
                self.notice = error
                self.notice_until = time.monotonic() + 9
                continue
            if state is not None:
                if self.transition == ("delete", state.get("selected_id")):
                    continue
                if action in ("step", "backstep", "framemode"):
                    prior, issued = self.state.get("engine", {}), state.get("engine", {})
                    if prior.get("pid") == issued.get("pid") and transport_state(prior) == transport_state(issued):
                        # The worker dispatched the command before the game finished.
                        # Keep the last painted frame until its replacement arrives.
                        continue
                if action == "patch_inputs":
                    self.input_overlay.editor.result(None, params, state.get("engine") or {})
                if action == "discard_inputs":
                    if self.input_overlay.port is not None:
                        self.input_overlay.close_editor()
                    self.notify("Edits discarded. Stepping forward follows this version.")
                if action == "pair_recordings":
                    if isinstance(self.form, RecordingPicker):
                        self.form.destroy()
                    saved = state["saved_pair"]
                    if "open_error" in saved:
                        self.notify(f'Saved “{saved["title"]}”. {saved["open_error"]} '
                                    'Open the variation by name to retry.')
                        if saved["id"] == state["selected_id"] and not self.pending_selection:
                            self.opened_id, self.opened_path = saved["id"], None
                            self.display(state)
                            self.practice.screen.hide_game(saved["open_error"])
                            self.practice.pause_button.configure(text="Retry")
                            self.practice.pause_button.state(["!disabled"])
                            continue
                    else:
                        self.notify(f'Saved {saved["title"]}')
                if action == "save_version":
                    self.notify(f"Saved {params['title']}")
                if action == "open_replay":
                    self.notice_until = 0
                if action == "export_situation":
                    self.notify(f"Saved {Path(params['path']).name}")
                if action == "mark_moment":
                    self.notify(f"Saved {state['marked_moment']['title']} to the library.")
                if action == "save_changes":
                    self.player.forget_situation(params["id"])
                    name = next((v["title"] for v in state.get("versions", ()) if v["id"] == params["id"]), "")
                    self.notify(f'Saved changes to “{name}”.' if name else "Changes saved.")
                if action == "create_folder" and state.get("created_folder_id"):
                    self.folder_id = state["created_folder_id"]
                if action == "move_situation":
                    destination = self.folder_names.get(params["folder_id"], "Unfiled")
                    self.notify(f"Moved to {destination}")
                if action == "delete":
                    self.note_drafts.pop(params["id"], None)
                    self.title_drafts.pop(params["id"], None)
                    label = "Variation deleted" if params.get("expected_kind") == "version" else "Situation deleted"
                    self.notify(state.get("delete_warning") or label)
                if action == "save":
                    saved = next(
                        (
                            row
                            for row in state.get("situations", [])
                            if str(row["id"]) not in self.items
                            and row["kind"] == "custom"
                        ),
                        None,
                    )
                    if saved:
                        self.notice = f"Saved {saved['title']}"
                        self.notice_until = time.monotonic() + 3
                        if not state.get("engine", {}).get("running"):
                            self.send("select", id=saved["id"])
                if not self.pending_selection or state.get("selected_id") == self.pending_selection:
                    self.display(state)
        now = time.monotonic()
        engine = self.state.get("engine") or {}
        transport = self.mode == "practice" and engine.get("ready") and not self.transition
        opening = (engine.get("running") and engine.get("situation_id") == self.selected.get("id")
                   and not self.practice.screen.visible and self.practice.screen.winfo_ismapped()
                   and not self.transition and self.form is None and not self.practice.dragging
                   and not self.masked_actions and self.mode == "practice")
        if opening and self.practice.screen.show_requested:
            # Windows can reveal an acknowledged frame between snapshots. Read
            # that window directly rather than redrawing every desktop control.
            if self.present_game(engine, requested=True):
                self.input_overlay.sync_badge()
                opening = False
        if opening and not self.practice.screen.show_requested:
            self.next_full_poll = min(self.next_full_poll, now + .012)
        if not self.worker.poll_queued and not self.pending:
            poll = None
            if now >= self.next_full_poll:
                needs_engine = opening and not self.practice.screen.show_requested
                self.next_full_poll = now + (.012 if needs_engine else .120)
                poll = {}
            elif transport:
                poll = {"transport": transport_state(engine)}
            if poll is not None:
                self.worker.poll_queued = True
                self.worker.tasks.put((None, poll))
        # Collect a finished snapshot on the next UI turn. Sleeping for a full
        # polling period *after* dispatch used to add up to two periods per step.
        if opening or self.pending_selection:
            delay = 5
        elif self.pending or self.worker.poll_queued:
            delay = 12
        else:
            delay = max(1, min(120, round((self.next_full_poll - now) * 1000)))
        return delay

    def display(self, state, *, provisional=False):
        self.state = state
        scan = state.get("scan", {})
        self.display_scan(scan)
        items = state.get("situations", [])
        self.items = {str(item["id"]): item for item in items}
        folders = {folder["id"]: folder["name"] for folder in state.get("library_folders", ())}
        key = tuple(
            (
                identity,
                i.get("title"),
                i.get("custom_title"),
                i.get("folder_id"),
                i.get("hidden"),
                i.get("parent_id"),
                i.get("root_id"),
                i.get("kind"),
                i.get("stage"),
                i.get("date"),
                i.get("notes"),
                i.get("player_name"),
                i.get("opponent_name"),
                i.get("connect_code"),
                i.get("opponent_code"),
                i.get("player"),
                i.get("opponent"),
            )
            for identity, i in self.items.items()
        )
        sid = str(state.get("selected_id") or "")
        changed = sid != self.selected.get("id", "")
        if key != self.catalog_key or folders != self.folder_names:
            self.catalog_key = key
            self.folder_names = folders
            self.update_folder_picker()
            self.draw_library()
        self.selected = self.items.get(sid, {})
        if changed and not self.pending_selection:
            anchor = self.library_anchor(sid)
            if anchor and self.library.exists(anchor):
                self.library.selection_set(anchor)
                self.library.see(anchor)
            elif self.library.selection():
                self.library.selection_remove(*self.library.selection())
        item = self.selected
        self.display_versions(state.get("versions", ()), sid)
        self.display_note(sid or None, state.get("notes", ""))
        self.display_title(item)
        family_root = (
            self.items.get(item.get("root_id"), {})
            if item.get("kind") == "version"
            else item
        )
        self.title.set(
            family_root.get("title") or item.get("title") or "Melee Training Lab"
        )
        context = family_root or item
        subtitle = [
            context.get("stage"),
            " vs. ".join(replay_player_names(context)),
            (context.get("date") or "")[:10],
        ]
        if context and (context.get("kind") != "bookmark" or context.get("custom_title")):
            matchup = " vs. ".join(
                str(context[k]) for k in ("player", "opponent") if context.get(k)
            )
            subtitle = [
                matchup if matchup != context.get("title") else "",
                context.get("stage"),
                " vs. ".join(replay_player_names(context)),
            ]
        self.subtitle.set(
            "  ·  ".join(str(v) for v in subtitle if v)
            or "Select a situation from the library."
        )
        settings = state.get("library_settings", state.get("settings", {}))
        engine = state.get("engine") or {}
        recorded = item.get("path") or item.get("asset")
        same_engine = bool(sid and engine.get("situation_id") == sid and engine.get("running"))
        if recorded:
            self.player.select(item, settings)
        if item and (changed or provisional):
            if self.version_cover_job is None:
                self.player.reset_picture()
                screen = self.practice.screen
                revealing = (same_engine and screen.show_requested and screen.current
                             and screen.current.pid == engine.get("pid"))
                if not revealing:
                    screen.hide_game()
                cue = self.cue_for(item)
                if same_engine:
                    frame = engine.get("frame") if engine.get("presentation_ready") else cue
                    modified = engine.get("modified_attempt")
                else:
                    resume = self.session.opening_position(item)
                    frame = resume.get("frame", cue)
                    modified = resume.get("branch")
                if recorded:
                    self.player.picture(frame, original=not modified, conceal=not revealing)
                if not same_engine or self.transition:
                    low = self.session.preview_range(item)[0] if recorded else cue
                    self.practice.prepare_selection(item, settings, low, frame)
            self.practice.grid(row=1, column=0, sticky="ew")
        elif not item:
            self.practice.grid_remove()
            self.practice.feedback.grid_remove()
            if changed:
                self.player.reset_picture()
                self.practice.screen.hide_game("Choose a situation")
        if same_engine and not self.transition:
            self.opened_id, self.opened_path = sid, item.get("path")
        elif (item and not same_engine and not self.transition and self.form is None
              and (self.opened_id, self.opened_path) != (sid, item.get("path"))):
            self.choose_situation(sid)
            return
        self.player.posters.set_busy(bool(same_engine or self.transition or self.pending_selection
                                         or (not item and scan.get("running"))))
        engine = state.get("engine") or {}
        if (
            self.mode == "practice"
            and not self.transition
            and engine.get("situation_id") == sid
        ):
            self.practice.display(state)
            native_at_pointer = (not self.practice.dragging or
                                 (self.practice.drag_sent == self.practice.drag_target == engine.get("frame")))
            if not self.masked_actions and self.form is None and native_at_pointer:
                self.present_game(engine)
        self.input_overlay.sync_badge()
        label = self.notice if time.monotonic() < self.notice_until else ""
        self.status.set(label)
        if label:
            self.show_status(True)
        else:
            self.show_status(False)

    def present_game(self, engine, *, requested=False):
        screen = self.practice.screen
        visible = screen.check_visible() if requested else screen.sync(engine)
        if visible:
            self.switch_timer(False)
            if self.version_cover_job is not None:
                self.root.after_cancel(self.version_cover_job)
                self.version_cover_job = None
            if not self.practice.dragging and self.player.target is not None:
                self.player.reset_picture()
            key = (engine.get("pid"), engine.get("presentation_ack"))
            if engine.get("play_on_show") and key != self.presented_key:
                self.presented_key = key
                self.send("presented", pid=engine["pid"], situation_id=engine["situation_id"],
                          presentation_ack=engine["presentation_ack"])
        return visible

    def close(self):
        if self.closing:
            return
        try:
            write_json(self.layout_file, dict(width=self.normal_size[0], height=self.normal_size[1],
                                              maximized=self.root.state() == "zoomed", sidebar_width=self.sidebar_width,
                                              library_filter=self.filter.get(), library_folder=self.folder_id))
        except OSError:
            pass
        self.flush_notes()
        if self.switch_job is not None:
            self.root.after_cancel(self.switch_job)
            self.switch_job = None
        if self.version_cover_job is not None:
            self.root.after_cancel(self.version_cover_job)
            self.version_cover_job = None
        self.input_overlay.editor.flush()
        self.closing = True
        self.switch_timer(False)
        self.input_overlay.close()
        self.practice.cancel_drag_seek()
        self.player.close()
        self.practice.screen.close()

        def shut_down():
            # Keep a single FIFO so a pending engine start cannot outlive the control desk.
            try:
                if self.worker.is_alive():
                    if self.mode == "practice":
                        self.worker.tasks.put(("leave", {}))
                    self.worker.tasks.put(None)
                    self.worker.join(timeout=5)
                if hasattr(self.session, "close"):
                    self.session.close()
            finally:
                done.set()

        done = threading.Event()
        threading.Thread(target=shut_down, daemon=True).start()
        self.root.withdraw()

        def await_close():
            if done.is_set():
                self.root.destroy()
            else:
                self.root.after(50, await_close)

        await_close()


def main():
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass
    root = tk.Tk()
    # Finder can deliver a replay while the first-run disc picker is open.
    # This is a single-window app, so keep the most recently requested game.
    app = None
    pending = next((p for p in reversed(sys.argv[1:])
                    if Path(p).suffix.lower() in (".slp", SITUATION_EXTENSION)), None)

    def open_document(*paths):
        nonlocal pending
        if paths:
            pending = paths[-1]
        if app is not None and pending:
            root.after_idle(app.open_replay, pending)
            pending = None

    if root.tk.call("tk", "windowingsystem") == "aqua":
        root.createcommand("::tk::mac::OpenDocument", open_document)
    try:
        if not prepare_game(root):
            root.destroy()
            return
        app = TrainerApp(root, LabSession())
        open_document()
        root.mainloop()
    except Exception as exc:
        messagebox.showerror("Melee Training Lab", str(exc), parent=root)
        raise


if __name__ == "__main__":
    if sys.platform == "darwin" and sys.argv[1:2] == ["--finish-macos-update"]:
        from mac_update import finish_macos_update
        finish_macos_update()
    else:
        main()
