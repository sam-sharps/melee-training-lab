"""The sidebar's practice tools. Each tool builds one page and redraws it from the open situation."""

from collections import defaultdict
import math
import tkinter as tk
from tkinter import ttk

from clip_timeline import FORCE, UNLOCK
from fighter_states import fighter_label, fighter_name, state_name
from practice_table import PracticeTable
from preview_settings import FPS, clip_bounds, frame_clock, input_window
from ui_theme import (AMBER, BAR, INK, MUTED, TEAL, TINT, WHITE, ScrollPane, description, enable, section)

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
DRILL_LABEL = "Stand still"  # A drill has no recorded inputs to keep.
MODES = {**{label: mode for mode, label in MODE_LABELS.items()}, DRILL_LABEL: "original"}
DEFAULT_MODES = ("original", "neutral", "shield", "di_left", "di_right", "recorded")
OPPONENT_STARTS = {"input": "On my first input", "clip": "At clip start", "frame": "At selected frame"}
PAD_BUTTONS = (
    (0x0100, "A"), (0x0200, "B"), (0x0400, "X"), (0x0800, "Y"), (0x0010, "Z"), (0x0040, "L"), (0x0020, "R"),
    (0x1000, "Start"), (0x0001, "D-left"), (0x0002, "D-right"), (0x0004, "D-down"), (0x0008, "D-up"),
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


def replay_mismatch(eng):
    """A verified difference from the match at or before this frame, while the inputs are still the match's own."""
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


def fighter_samples(engine, key="fighters"):
    """One dict per fighter in port order. Older engines publish a mapping by port."""
    data = engine.get(key) or []
    if isinstance(data, dict):
        data = [dict(f, port=f.get("port", port)) for port, f in data.items() if isinstance(f, dict)]
    samples = [dict(f, port=int(f.get("port", i))) for i, f in enumerate(data) if isinstance(f, dict)]
    return sorted(samples, key=lambda f: f["port"])


def number(value):
    try:
        return f"{float(value):.2f}".rstrip("0").rstrip(".")
    except (ValueError, TypeError):
        return str(value) if value is not None else "—"


class Tool:
    """A page in the sidebar. `build` runs once. `draw` runs whenever the open page may have changed."""

    key = title = caption = ""

    def __init__(self, tools, tab):
        self.tools, self.pane, self.tab = tools, tools.pane, tab
        self.build(tab)

    def build(self, tab):
        raise NotImplementedError

    def sync(self, before, changed):
        """Copy saved settings into the controls. Runs even while the page is closed."""

    def draw(self):
        """Refresh live values on the visible page."""

    engine = property(lambda self: self.pane.state.get("engine") or {})
    settings = property(lambda self: self.pane.state.get("settings") or {})
    recorded = property(lambda self: self.pane.recorded)
    ready = property(lambda self: self.pane.ready)
    selected = property(lambda self: self.pane.selected)

    def send(self, action, **params):
        self.pane.send(action, **params)

    def notify(self, text):
        self.pane.app.notify(text)

    @property
    def target(self):
        """Names the game this page is showing, so a late click cannot change another one."""
        return dict(id=self.selected["id"], pid=self.engine.get("pid"))

    @property
    def player(self):
        """The fighter the player controls, as (port, name)."""
        port = self.settings.get("port", 0)
        return port, dict(self.pane.fighter_labels).get(port, f"P{port + 1}")

    @property
    def opponent(self):
        port, _ = self.player
        return next(((p, name) for p, name in self.pane.fighter_labels if p != port), (-1, "Opponent"))


class OpponentTool(Tool):
    key, title, caption = "opponent", "Opponent behavior", "Choose recordings, reactions or short loops."

    def build(self, tab):
        self.heading = section(tab, 0, "Opponent")
        self.status = description(tab, 1)
        tabs = ttk.Frame(tab, style="Card.TFrame")
        tabs.grid(row=2, column=0, sticky="ew", pady=(3, 6))
        self.page = tk.StringVar(tab, value="behavior")
        self.pages = {}
        for i, (key, label) in enumerate((("behavior", "Behavior"), ("loops", "Short loops"))):
            tabs.columnconfigure(i, weight=1, uniform="views")
            ttk.Radiobutton(tabs, text=label, value=key, variable=self.page, style="Panel.Toolbutton",
                            command=self.show_page).grid(row=0, column=i, sticky="ew")
            self.pages[key] = ttk.Frame(tab, style="Card.TFrame")
            self.pages[key].columnconfigure(0, weight=1)
        self.build_behavior(self.pages["behavior"])
        self.loops = ShortLoops(self, self.pages["loops"])
        self.show_page()

    def build_behavior(self, page):
        self.track_section = ttk.Frame(page, style="Card.TFrame")
        self.track_section.columnconfigure(0, weight=1)
        self.track_section.grid(row=0, column=0, sticky="ew")
        section(self.track_section, 0, "Base recording")
        self.track_list = ttk.Frame(self.track_section, style="Card.TFrame")
        self.track_list.grid(row=1, column=0, sticky="ew")
        self.track_list.columnconfigure(0, weight=1)
        self.track_hint = description(self.track_section, 2)
        self.track_key = self.matrix_request = self.current_track = None
        self.track_checks = {}

        section(page, 1, "Changes")
        rows = ttk.Frame(page, style="Card.TFrame")
        rows.grid(row=2, column=0, sticky="ew")
        rows.columnconfigure(1, weight=1)

        def picker(label):
            row = rows.grid_size()[1]
            ttk.Label(rows, text=label, style="Card.TLabel").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            box = ttk.Combobox(rows, state="readonly", width=1)
            box.grid(row=row, column=1, sticky="ew", pady=2)
            return box

        self.mode_box = picker("Inputs")
        self.mode_box.bind("<<ComboboxSelected>>", self.choose_mode)
        self.reaction_boxes = {}
        for key, label in (("di", "Launch DI"), ("sdi", "SDI during hitlag"), ("tech_response", "Floor tech"),
                           ("getup", "After a missed tech"), ("shield_response", "After shieldstun")):
            box = self.reaction_boxes[key] = picker(label)
            box.bind("<<ComboboxSelected>>", lambda _, k=key, b=box: self.send("settings", **{k: b.current()}))
        self.start_box = picker("Begin changes")
        self.start_box.bind("<<ComboboxSelected>>", self.choose_start)
        self.frame_row = ttk.Frame(rows, style="Card.TFrame")
        self.frame_row.grid(row=rows.grid_size()[1], column=1, sticky="ew", pady=2)
        self.frame_row.columnconfigure(0, weight=1)
        self.frame_readout = ttk.Label(self.frame_row, style="Card.TLabel")
        self.frame_readout.grid(row=0, column=0, sticky="w")
        self.frame_trigger = ttk.Button(self.frame_row, text="Use this frame", width=0, command=self.start_here)
        self.frame_trigger.grid(row=0, column=1, sticky="e")
        self.help = description(page, 3)
        self.help.grid_configure(pady=(6, 4))
        self.reset_reactions = ttk.Button(page, text="Clear reactions", command=lambda: self.send(
            "settings", **dict.fromkeys(self.reaction_boxes, 0)))
        self.reset_reactions.grid(row=4, column=0, sticky="w", pady=(4, 0))

    def show_page(self, name=None):
        if name:
            self.page.set(name)
        for key, page in self.pages.items():
            if self.page.get() == key:
                page.grid(row=3, column=0, sticky="ew")
            else:
                page.grid_remove()
        self.tools.pages["opponent"].canvas.yview_moveto(0)

    def mode_label(self, mode):
        return DRILL_LABEL if mode == "original" and not self.recorded else MODE_LABELS.get(mode, mode)

    def choose_mode(self, _=None):
        mode = MODES[self.mode_box.get()]
        if mode in ("recorded", "random") and not self.loops.playable(mode):
            self.mode_box.set(self.mode_label(self.settings.get("opponent_mode", "original")))
            self.show_page("loops")
            return
        self.send("settings", opponent_mode=mode)

    def choose_start(self, _=None):
        choice = tuple(OPPONENT_STARTS)[self.start_box.current()]
        if choice == "frame":
            self.start_here()
        else:
            self.send("settings", opponent_start=choice)

    def start_here(self):
        _, _, _, cue, _, end = clip_bounds(self.selected, self.settings)
        frame = self.pane.clip_timeline.frame
        if not cue <= frame <= end:
            self.start_box.set(OPPONENT_STARTS[self.settings.get("opponent_start", "input")])
            self.notify("Choose a frame inside the clip.")
            return
        self.send("settings", opponent_start="frame", opponent_frame=frame)

    def choose_tracks(self):
        choices = [key for key, (checked, _) in self.track_checks.items() if checked.get()]
        if not choices or choices == [self.current_track]:
            choices = []
            if self.current_track in self.track_checks:
                self.track_checks[self.current_track][0].set(True)
        self.send("settings", opponent_tracks=choices)

    def sync(self, before, changed):
        state, settings = self.pane.state, self.settings
        recording = bool(self.engine.get("recording"))
        if changed or (recording and not (before.get("engine") or {}).get("recording")):
            self.show_page("loops" if recording else "behavior")
        responses = state.get("catalog", {}).get("responses", {})
        if changed or not self.pane.pending:
            for key, box in self.reaction_boxes.items():
                if labels := responses.get(key, ()):
                    options = ("No override", *labels[1:])
                    if tuple(box["values"]) != options:
                        box.configure(values=options)
                    if box.current() != settings.get(key, 0):
                        box.current(settings.get(key, 0))
            modes = (state.get("capabilities") or {}).get("modes") or DEFAULT_MODES
            self.mode_box["values"] = [self.mode_label(m) for m in modes
                                       if m in MODE_LABELS and (self.recorded or m != "neutral")]
            self.mode_box.set(self.mode_label(settings.get("opponent_mode", "original")))
            self.start_box["values"] = list(OPPONENT_STARTS.values())[:3 if self.recorded else 2]
            self.start_box.set(OPPONENT_STARTS.get(settings.get("opponent_start"), OPPONENT_STARTS["input"]))
        enable(self.reset_reactions, any(settings.get(key) for key in self.reaction_boxes))
        self.loops.sync(before, changed)

    def draw(self):
        other, opponent = self.opponent
        self.heading.configure(text=fighter_label(other, opponent) if other >= 0 else "Opponent")
        self.status.configure(text=self.describe_attempt(other, opponent))
        if self.recorded:
            self.track_section.grid()
            self.draw_tracks(other, self.ready and other >= 0)
        else:
            self.track_section.grid_remove()
        frame = self.trigger_frame()
        if frame is None:
            self.frame_row.grid_remove()
        else:
            _, _, _, cue, _, end = clip_bounds(self.selected, self.settings)
            self.frame_row.grid()
            self.frame_readout.configure(text=frame_clock(self.selected, frame))
            enable(self.frame_trigger, self.ready and cue <= self.pane.clip_timeline.frame <= end)
        self.loops.draw(opponent)
        self.help.configure(text=self.describe_mode(opponent))

    def trigger_frame(self):
        """The chosen start frame, or None when the opponent starts on an event."""
        frame = self.settings.get("opponent_frame")
        if not self.recorded or self.settings.get("opponent_start") != "frame" or frame is None:
            return None
        _, _, _, cue, _, end = clip_bounds(self.selected, self.settings)
        return max(cue + 1, min(frame, end))

    def describe_attempt(self, other, opponent):
        engine = self.engine
        if other >= 0 and engine.get("replay_muted", 0) & (1 << other):
            return f"Turn on {opponent} under Replay inputs to play these inputs."
        if engine.get("recording"):
            return "Recording · Short loops"
        title = engine.get("opponent_track_title") or (
            self.selected.get("title", "Variation") if self.selected.get("kind") == "version" else "Original")
        status = [f"Current · {title}"] if self.recorded else []
        if engine.get("opponent_active"):
            slot = engine.get("response_slot")
            if slot:
                status.append(f"Loop {slot} active" if slot in self.loops.occupied() else f"Slot {slot} is empty")
            elif (self.settings.get("opponent_mode", "original") != "original"
                  or any(self.settings.get(key) for key in self.reaction_boxes)):
                status.append("Changes active")
        return "  ·  ".join(status)

    def describe_mode(self, opponent):
        mode, slot = self.settings.get("opponent_mode", "original"), int(self.settings.get("slot", 1))
        if mode == "recorded":
            return (f"{opponent} repeats loop {slot}." if self.loops.playable(mode)
                    else f"Slot {slot} is empty. Record it under Short loops.")
        if mode == "random":
            return (f"{opponent} repeats one loop, picked again on each retry." if self.loops.playable(mode)
                    else "Record a loop or raise its weight under Short loops.")
        if mode == "shine_oos":
            return "Only Fox and Falco can shine out of shield."
        if mode != "original":
            return ""
        return (f"{opponent} follows the recording until a chosen reaction comes up." if self.recorded
                else f"{opponent} stands still until a chosen reaction comes up.")

    def draw_tracks(self, port, enabled):
        state = self.pane.state
        family = state.get("versions") or []
        row_id = self.selected.get("id")
        matrix = state.get("recording_matrix") or {}
        if matrix.get("id") != row_id:
            matrix = {}
        if matrix:
            self.matrix_request = None
        elif len(family) > 1 and enabled and state.get("selected_id", row_id) == row_id:
            request = (row_id, tuple((v["id"], v["title"]) for v in family))
            if self.matrix_request != request:
                self.matrix_request = request
                self.send("opponent_matrix", id=row_id)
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
            self.build_tracks(groups)
        chosen = self.settings.get("opponent_tracks") or [self.current_track]
        for identity, (checked, box) in self.track_checks.items():
            if changed or not self.pane.pending:
                checked.set(identity in chosen)
            enable(box, enabled)
        if len(family) > 1 and not matrix:
            hint = "Loading recordings…"
        elif any(entry.get("reason") for entry in matrix.get("versions", ())):
            hint = "Some variations are unavailable."
        elif len(groups) < 2:
            hint = ("All variations share these inputs." if len(family) > 1 else
                    "Save another recording in a variation to mix inputs here.")
        elif len(chosen) > 1:
            hint = f"Retry picks one of {len(chosen)} at random."
        else:
            hint = "Applies on retry. Check several to get a random one each time."
        self.track_hint.configure(text=hint)

    def build_tracks(self, groups):
        for widget in self.track_list.winfo_children():
            widget.destroy()
        self.track_checks.clear()
        if len(groups) < 2:
            return
        for i, (identity, names) in enumerate(groups.items()):
            checked = tk.BooleanVar(self.tab)
            row = ttk.Frame(self.track_list, style="Card.TFrame")
            row.grid(row=i, column=0, sticky="ew", pady=(0, 3))
            row.columnconfigure(1, weight=1)
            box = ttk.Checkbutton(row, variable=checked, command=self.choose_tracks, style="Card.TCheckbutton")
            box.grid(row=0, column=0, sticky="nw")
            label = ttk.Label(row, text="  ·  ".join(names), style="Card.TLabel", width=1, cursor="hand2")
            label.grid(row=0, column=1, sticky="ew")
            label.bind("<Configure>", lambda e: e.widget.configure(wraplength=max(1, e.width - 4)))
            label.bind("<Button-1>", lambda _, b=box: b.invoke())
            self.track_checks[identity] = checked, box
        self.tools.pages["opponent"].bind_scrolling(self.track_list)


class ShortLoops:
    """Record button sequences and choose which one the opponent repeats."""

    def __init__(self, tool, page):
        self.tool, self.pane = tool, tool.pane
        section(page, 0, "Record a short loop")
        row = ttk.Frame(page, style="Card.TFrame")
        row.grid(row=1, column=0, sticky="ew", pady=(0, 6))
        row.columnconfigure(0, weight=1)
        self.port_box = ttk.Combobox(row, state="readonly", width=12)
        self.slot = tk.StringVar(page)
        self.slot_box = ttk.Combobox(row, state="readonly", values=[str(k) for k in range(1, 7)],
                                     textvariable=self.slot, width=7)
        self.slot_box.bind("<<ComboboxSelected>>", lambda _: tool.send("settings", slot=int(self.slot.get())))
        for column, (label, box) in enumerate((("Record as", self.port_box), ("Slot", self.slot_box))):
            ttk.Label(row, text=label, style="Card.TLabel").grid(row=0, column=column, sticky="w")
            box.grid(row=1, column=column, sticky="ew", padx=(0, 0 if column else 8), pady=(4, 0))
        actions = ttk.Frame(row, style="Card.TFrame")
        actions.grid(row=2, column=0, columnspan=2, sticky="w", pady=(6, 0))
        self.record_button = ttk.Button(actions, text="Record now", width=0, command=self.record)
        self.clear_button = ttk.Button(actions, text="Clear slot…", width=0, command=self.clear)
        self.finish_button = ttk.Button(actions, text="Stop & save", width=0, style="Accent.TButton",
                                        command=lambda: tool.send("finish_record"))
        self.cancel_button = ttk.Button(actions, text="Cancel", width=0, command=lambda: tool.send("cancel_record"))
        for i, button in enumerate((self.record_button, self.clear_button, self.finish_button, self.cancel_button)):
            button.grid(row=0, column=i % 2, padx=(0, 6))
        self.summary = description(page, 2)
        section(page, 3, "Play against a loop")
        self.choice = tk.StringVar(page)
        choices = ttk.Frame(page, style="Card.TFrame")
        choices.grid(row=4, column=0, sticky="ew")
        self.choices = {}
        for i, (mode, label) in enumerate((("original", "Off"), ("recorded", "This slot"), ("random", "Random slot"))):
            button = self.choices[mode] = ttk.Radiobutton(
                choices, text=label, variable=self.choice, value=mode, style="Card.TRadiobutton",
                command=lambda m=mode: tool.send("settings", opponent_mode=m))
            button.grid(row=0, column=i, sticky="w", padx=(0, 12))
        self.hint = description(page, 5)
        self.hint.grid_configure(pady=(6, 0))
        weights = ttk.Frame(page, style="Card.TFrame")
        weights.grid(row=6, column=0, sticky="ew", pady=(8, 0))
        weights.columnconfigure(0, weight=1)
        ttk.Label(weights, text="Slot weight for random picks", style="Card.TLabel").grid(row=0, column=0, sticky="w")
        self.weight = tk.StringVar(page, value="1")
        field = ttk.Spinbox(weights, from_=0, to=100, textvariable=self.weight, width=5)
        field.grid(row=0, column=1, padx=(0, 6))
        field.bind("<Return>", lambda _: self.set_weight())
        self.weight_button = ttk.Button(weights, text="Set", width=0, command=self.set_weight)
        self.weight_button.grid(row=0, column=2)
        self.weight_key = None

    def occupied(self):
        raw = self.pane.state.get("slots") or []
        if isinstance(raw, dict):
            return {int(k) for k, v in raw.items() if v}
        return {int(x) for x in raw if isinstance(x, (int, str)) and str(x).isdigit()}

    def weight_for(self, slot):
        weights = self.pane.state.get("weights") or {}
        return weights.get(str(slot), weights.get(slot, 1))

    def playable(self, mode):
        slots = self.occupied()
        if mode == "recorded":
            return int(self.tool.settings.get("slot", 1)) in slots
        return sum(self.weight_for(n) for n in slots) > 0

    def record(self):
        slot = int(self.slot.get() or 1)
        port = self.ports.get(self.port_box.get())
        if port is None:
            return

        def start():
            self.tool.send("record", port=port)

        if slot in self.occupied():
            self.pane.app.confirm("Replace recording", f"Replace the inputs in slot {slot}?", "Replace", start)
        else:
            start()

    def clear(self):
        slot = int(self.slot.get() or 1)
        if slot not in self.occupied():
            return
        params = dict(slot=slot, **self.tool.target)
        self.pane.app.confirm("Clear short loop", f"Remove the inputs in slot {slot}?", "Clear slot",
                              lambda: self.tool.send("clear_slot", **params))

    def set_weight(self):
        try:
            weight = int(self.weight.get())
            if not 0 <= weight <= 100:
                raise ValueError
        except ValueError:
            self.tool.notify("Enter a weight from 0 to 100.")
            return
        self.tool.send("weight", slot=int(self.slot.get()), value=weight)

    def sync(self, before, changed):
        settings = self.tool.settings
        self.ports = {fighter_label(port, name): port for port, name in self.pane.fighter_labels}
        labels = tuple(self.ports)
        self.port_box["values"] = labels
        port_changed = (before.get("settings") or {}).get("port") != settings.get("port")
        if labels and (changed or port_changed or self.port_box.get() not in labels):
            self.port_box.set(next((label for label, port in self.ports.items() if port != settings.get("port")), labels[0]))
        if changed or not self.pane.pending:
            self.slot.set(str(settings.get("slot", 1)))
            self.choice.set(settings.get("opponent_mode", "original"))

    def draw(self, opponent):
        state, engine = self.pane.state, self.tool.engine
        slots, chosen, ready = self.occupied(), int(self.tool.settings.get("slot", 1)), self.tool.ready
        recording = bool(engine.get("recording"))
        key = (self.tool.selected.get("id"), chosen, self.weight_for(chosen))
        if key != self.weight_key:
            self.weight.set(str(self.weight_for(chosen)))
            self.weight_key = key
        total = sum(self.weight_for(n) for n in slots)
        if recording:
            info = [f"Recording slot {engine.get('slot', chosen)}  ·  {engine.get('active_slot_frames', 0)} frames"]
        else:
            counts = state.get("slot_frames") or {}
            info = [] if chosen in slots else [f"Slot {chosen} is empty."]
            for n in sorted(slots):
                frames = counts.get(n, counts.get(str(n)))
                duration = f"{frames}f  ·  {frames / FPS:.2f} s" if frames else "Saved"
                info.append(f"Slot {n}   {duration}   ·   " + (f"{self.weight_for(n) / total:.0%} of random picks"
                                                             if self.weight_for(n) else "Skipped by random picks"))
        self.summary.configure(text="\n".join(info))
        trigger = self.tool.trigger_frame()
        start = self.tool.settings.get("opponent_start", "input")
        when = ("at the clip start" if start == "clip" else "on your first input" if trigger is None
                else f"at {frame_clock(self.tool.selected, trigger)}")
        self.hint.configure(text=f"{opponent} starts repeating {when}. Change that in Behavior.")
        for button in (self.finish_button, self.cancel_button):
            button.grid() if recording else button.grid_remove()
        for button in (self.record_button, self.clear_button):
            button.grid_remove() if recording else button.grid()
        for picker in (self.port_box, self.slot_box):
            picker.configure(state="disabled" if recording else "readonly")
        for widget, enabled in (
            (self.weight_button, chosen in slots and not recording), (self.record_button, ready),
            (self.finish_button, recording), (self.clear_button, ready and chosen in slots),
            (self.choices["original"], ready), (self.choices["recorded"], ready and self.playable("recorded")),
            (self.choices["random"], ready and self.playable("random")),
        ):
            enable(widget, enabled)


class TimingTool(Tool):
    key, title, caption = "timing", "Takeover timing", "Choose when you can take control."

    def build(self, tab):
        self.heading = section(tab, 0, "")
        self.takeover = ttk.Frame(tab, style="Card.TFrame")
        self.takeover.grid(row=1, column=0, sticky="ew")
        self.takeover.columnconfigure(0, weight=1)
        self.summary = description(self.takeover, 0)
        self.lock_here = ttk.Button(self.takeover, text="Lock until here, then take over", width=0,
                                    command=lambda: self.move_point("both"))
        self.lock_here.grid(row=1, column=0, sticky="ew", pady=(3, 2))
        self.points = {}
        for index, (key, label, color, hint) in enumerate((
            ("input_unlock", "Allow input from", UNLOCK, "Ignore gameplay inputs before this frame."),
            ("force_at", "End recording at", FORCE, "Take over here, even with no input."),
        )):
            top = 2 + 3 * index
            header = ttk.Frame(self.takeover, style="Card.TFrame")
            header.grid(row=top, column=0, sticky="ew", pady=(12, 2))
            ttk.Label(header, text=label, style="Card.TLabel", foreground=color,
                      font=("Segoe UI", 10, "bold")).pack(side="left")
            value = ttk.Label(header, style="Card.TLabel")
            value.pack(side="right")
            description(self.takeover, top + 1, hint)
            controls = ttk.Frame(self.takeover, style="Card.TFrame")
            controls.grid(row=top + 2, column=0, sticky="ew")
            controls.columnconfigure(1, weight=1)
            buttons = []
            for column, (text, action) in enumerate((("−1", -1), ("Set here", 0), ("+1", 1), ("Clear", None))):
                button = ttk.Button(controls, text=text, width=0, padding=(6, 4),
                                    command=lambda k=key, a=action: self.move_point(k, a))
                button.grid(row=0, column=column, sticky="ew", padx=(0 if column == 0 else 4, 0))
                buttons.append(button)
            self.points[key] = value, buttons

        self.drill = ttk.Frame(tab, style="Card.TFrame")
        self.drill.grid(row=2, column=0, sticky="ew")
        self.drill.columnconfigure(0, weight=1)
        self.loop = tk.BooleanVar(tab)
        ttk.Checkbutton(self.drill, text="Repeat from the start or your checkpoint", variable=self.loop,
                        style="Card.TCheckbutton", command=lambda: self.send("settings", loop=self.loop.get())).grid(
                            row=0, column=0, columnspan=3, sticky="w", pady=(0, 6))
        ttk.Label(self.drill, text="Length in seconds", style="Card.TLabel").grid(row=1, column=0, sticky="w")
        self.length = tk.StringVar(tab, value="3")
        self.length_field = ttk.Spinbox(self.drill, from_=3, to=86400, increment=.25, textvariable=self.length, width=6)
        self.length_field.grid(row=1, column=1, padx=(0, 6))
        self.length_field.bind("<Return>", lambda _: self.set_length())
        self.length_button = ttk.Button(self.drill, text="Set", width=0, command=self.set_length)
        self.length_button.grid(row=1, column=2)

    def move_point(self, point, action=0):
        """Set a point at the playhead, nudge it by whole frames, or clear it."""
        change = dict(delta=action) if action else dict(frame=self.pane.clip_timeline.frame if action == 0 else None)
        self.send("input_window", point=point, **self.target, **change)

    def set_length(self):
        try:
            value = float(self.length.get())
            if not 3 <= value <= 86400:
                raise ValueError
        except ValueError:
            self.notify("Enter at least three seconds.")
            return
        if self.settings.get("end_offset") != value:
            self.send("settings", end_offset=value)

    def sync(self, before, changed):
        settings, recorded = self.settings, self.recorded
        if changed:
            for widget in (self.heading, self.takeover):
                widget.grid() if recorded else widget.grid_remove()
            self.drill.grid_remove() if recorded else self.drill.grid()
            self.tools.name_tool(self.key, *((self.title, self.caption) if recorded else
                                             ("Drill loop", "Repeat this drill after a set time.")))
        if changed or not self.pane.pending:
            self.loop.set(bool(settings.get("loop")))
        length = settings.get("end_offset")
        if length is not None and (changed or (before.get("settings") or {}).get("end_offset") != length):
            self.length.set(number(length))
        for widget in (self.length_field, self.length_button):
            enable(widget, settings.get("loop"))

    def draw(self):
        if not self.recorded:
            return
        port, player = self.player
        self.heading.configure(text=fighter_label(port, player))
        _, _, _, cue, _, end = clip_bounds(self.selected, self.settings)
        frame, ready = self.pane.clip_timeline.frame, self.ready
        settable = ready and frame is not None and cue <= frame <= end and cue < end
        enable(self.lock_here, settable)
        unlock, force = input_window(self.settings, cue, end)
        for key, at, default in (("input_unlock", unlock, "Any time"), ("force_at", force, "Off")):
            value, (earlier, here, later, clear) = self.points[key]
            value.configure(text=default if at is None else self.describe_frame(at))
            enable(here, settable)
            enable(earlier, ready and at is not None and at > cue + 1)
            enable(later, ready and at is not None and at < end)
            enable(clear, ready and at is not None)
        self.summary.configure(text=self.describe_window(port, player, unlock, force))

    def describe_frame(self, frame):
        return f"{frame_clock(self.selected, frame)}  ·  Frame {frame:,}"

    def describe_window(self, port, player, unlock, force):
        engine, clock = self.engine, lambda frame: frame_clock(self.selected, frame)
        if engine.get("takeover") == port:
            return f"You control {player}. Retry to try the timing again."
        if engine.get("replay_muted", 0) & (1 << port):
            return (f"Replay off. You take over at {clock(unlock)}." if unlock is not None
                    else "Replay off. You control this fighter from the start.")
        if engine.get("force_suppressed") and force is not None:
            return "Replay back on. Retry to use the handoff again."
        if force is not None and force == unlock:
            return f"Replay until {clock(force)}, then you play."
        if force is not None:
            return (f"First input from {clock(unlock)}, or automatic at {clock(force)}." if unlock is not None
                    else f"First input or {clock(force)}, whichever comes first.")
        if unlock is not None:
            return f"First input from {clock(unlock)} takes over."
        return "Your first input takes over at any time."


class SetupTool(Tool):
    key, title, caption = "setup", "Damage & checkpoints", "Set percent or save a checkpoint."

    def build(self, tab):
        section(tab, 0, "Damage")
        self.damage = ttk.Frame(tab, style="Card.TFrame")
        self.damage.grid(row=1, column=0, sticky="ew")
        self.damage.columnconfigure(0, weight=1)
        self.rows, self.ports = {}, ()
        description(tab, 2, "Lasts until you retry.")
        section(tab, 3, "Temporary checkpoint")
        actions = ttk.Frame(tab, style="Card.TFrame")
        actions.grid(row=4, column=0, sticky="ew", pady=(0, 4))
        self.check_button = ttk.Button(actions, text="Set checkpoint", command=lambda: self.send("checkpoint"))
        self.check_button.pack(side="left", padx=(0, 6))
        self.restore_button = ttk.Button(actions, text="Restore", command=lambda: self.send("restore_checkpoint"))
        self.restore_button.pack(side="left")
        self.hint = description(tab, 5)

    def build_rows(self, ports):
        for widget in self.damage.winfo_children():
            widget.destroy()
        self.rows, self.ports = {}, ports
        for row, (port, name) in enumerate(ports):
            ttk.Label(self.damage, text=fighter_label(port, name), style="Card.TLabel").grid(row=row, column=0, sticky="w")
            value = tk.StringVar(self.tab)
            field = ttk.Spinbox(self.damage, from_=0, to=999, increment=1, width=5, textvariable=value)
            field.grid(row=row, column=1, pady=2)
            field.bind("<Return>", lambda _, p=port: self.set_damage(p))
            ttk.Label(self.damage, text="%", style="Card.TLabel").grid(row=row, column=2, padx=(3, 8))
            button = ttk.Button(self.damage, text="Set", width=0, command=lambda p=port: self.set_damage(p))
            button.grid(row=row, column=3, pady=2)
            self.rows[port] = value, field, button
        self.follow_game()
        self.tools.pages[self.key].bind_scrolling(self.damage)

    def set_damage(self, port):
        try:
            value = int(self.rows[port][0].get())
            if not 0 <= value <= 999:
                raise ValueError
        except ValueError:
            self.notify("Enter a whole percent from 0 to 999.")
            return
        self.shown[port] = None  # Follow the game again, even if it kept its own value.
        self.send("percent", port=port, value=value)

    def sync(self, before, changed):
        if changed:
            self.follow_game()

    def follow_game(self):
        """Drop a number that was typed but never set."""
        self.shown = dict.fromkeys(self.rows)

    def draw(self):
        if self.pane.fighter_labels != self.ports:
            self.build_rows(self.pane.fighter_labels)
        for fighter in fighter_samples(self.engine):
            port, percent = fighter["port"], fighter.get("percent")
            if port not in self.rows or percent is None:
                continue
            value, _, _ = self.rows[port]
            # Follow the match until the player types a different number.
            if self.shown[port] in (None, value.get()):
                self.shown[port] = str(int(float(percent)))
                if value.get() != self.shown[port]:
                    value.set(self.shown[port])
        engine = self.engine
        for _, field, button in self.rows.values():
            enable(field, self.ready)
            enable(button, self.ready)
        self.check_button.configure(text="Replace checkpoint" if engine.get("checkpoint_available") else "Set checkpoint")
        enable(self.check_button, self.ready)
        enable(self.restore_button, self.ready and engine.get("checkpoint_available"))
        self.hint.configure(text="Restore pauses here. " + (
            "Retry still goes to the clip start. Moving the start clears the checkpoint."
            if self.recorded else "Retry starts the drill here too."))


class FighterDataTool(Tool):
    key, title, caption = "live", "Fighter data", "Inspect inputs, actions and drill results."
    ROWS = (
        ("Buttons", lambda f: button_names(f.get("buttons"))),
        ("Stick X / Y", lambda f: f"{f.get('stick_x', '—')} / {f.get('stick_y', '—')}"),
        ("C-stick X / Y", lambda f: f"{f.get('cstick_x', '—')} / {f.get('cstick_y', '—')}"),
        ("L / R", lambda f: f"{f.get('trigger_l', '—')} / {f.get('trigger_r', '—')}"),
        ("Action", lambda f: state_name(f.get("state"), fighter_name(f.get("character")))),
        ("Anim frame", lambda f: number(f.get("action_frame"))),
        ("Hitboxes", lambda f: number(f.get("active_hitboxes"))),
        ("Hitlag", lambda f: number(f.get("hitlag"))),
        ("Hitstun", lambda f: number(f.get("hitstun"))),
        ("Intangible", lambda f: number(f.get("intangibility"))),
        ("Interruptible", lambda f: {"1": "Yes", "0": "No"}.get(str(f.get("iasa")), "—")),
        ("L-cancel", lambda f: {"1": "Success", "2": "Miss"}.get(str(f.get("l_cancel")), "—")),
        ("Shield", lambda f: number(f.get("shield"))),
        ("Jumps left", lambda f: number(f.get("jumps"))),
        ("Frame", lambda f: number(f.get("frame"))),
    )

    def build(self, tab):
        section(tab, 0, "Drill feedback")
        self.measure_box = ttk.Combobox(tab, state="readonly", width=12)
        self.measure_box.grid(row=1, column=0, sticky="ew", pady=(0, 4))
        self.measure_box.bind("<<ComboboxSelected>>", self.choose_measure)
        self.result = description(tab, 2)
        section(tab, 3, "Both fighters")
        self.table = PracticeTable(tab)
        self.table.grid(row=4, column=0, sticky="ew")
        self.adapter = description(tab, 5)
        self.adapter.grid_configure(pady=(6, 0))

    def choose_measure(self, _):
        options = self.pane.state.get("catalog", {}).get("measurements", {})
        self.send("settings", feedback=next((k for k, v in options.items() if v == self.measure_box.get()), "auto"))

    def sync(self, before, changed):
        if changed or not self.pane.pending:
            measurements = self.pane.state.get("catalog", {}).get("measurements", {})
            self.measure_box["values"] = list(measurements.values())
            self.measure_box.configure(state="readonly" if measurements else "disabled")
            self.measure_box.set(measurements.get(self.settings.get("feedback", "auto"), "Situation default"))

    def draw(self):
        engine = self.engine
        self.result.configure(text=engine.get("drill_feedback") or (
            "Choose a skill to measure." if self.settings.get("feedback", "auto") == "auto" else ""))
        self.adapter.configure(text=adapter_readout(engine, self.settings.get("controller")))
        fighters = fighter_samples(engine)[:2]
        names = dict(self.pane.fighter_labels)
        headers = [fighter_label(f["port"], names.get(f["port"], "Fighter")) for f in fighters]
        rows = [(label, *(read(f) for f in fighters), *["—"] * (2 - len(fighters))) for label, read in self.ROWS]
        self.table.set_rows(("", *(headers + ["—", "—"])[:2]), rows if fighters else [("Waiting", "—", "—")])


class AccuracyTool(Tool):
    """Reached from the Debug menu and from the warning about a verified difference."""

    key, title = "sync", "Replay accuracy"

    def build(self, tab):
        self.summary = description(tab, 0)
        self.resync = tk.BooleanVar(tab, value=True)
        self.resync_button = ttk.Checkbutton(tab, text="Use replay corrections (default)", variable=self.resync,
                                             style="Card.TCheckbutton",
                                             command=lambda: self.send("settings", resync=self.resync.get()))
        self.resync_button.grid(row=1, column=0, sticky="w")
        self.correction_hint = description(tab, 2)
        self.reload_button = ttk.Button(tab, text="Apply and reload here", command=self.reload)
        self.reload_button.grid(row=3, column=0, sticky="w", pady=(0, 7))
        self.table = PracticeTable(tab)
        self.table.grid(row=4, column=0, sticky="ew")
        self.map = tk.Canvas(tab, width=152, height=145, background=BAR, highlightthickness=0)
        self.map.grid(row=5, column=0, sticky="ew", pady=(6, 0))
        self.map.bind("<Configure>", lambda _: self.plot())
        self.positions = None
        self.detail = description(tab, 6)
        self.detail.grid_configure(pady=(8, 0))

    def reload(self):
        params = self.target

        def reload_here():
            self.send("reload_corrections", **params)

        if self.engine.get("checkpoint_available"):
            self.pane.app.confirm("Reload replay", "Reloading clears your temporary checkpoint.", "Reload", reload_here)
        else:
            reload_here()

    def sync(self, before, changed):
        if changed or not self.pane.pending:
            self.resync.set(bool(self.settings.get("resync", True)))

    def draw(self):
        engine, recorded = self.engine, self.recorded
        self.summary.configure(text=self.describe_match(engine, recorded))
        enable(self.resync_button, recorded)
        preferred = self.settings.get("resync", True)
        active = engine.get("resync_active", preferred)
        assisted = active and engine.get("assisted")
        if active != preferred:
            hint = "Reload here to apply the change. This clears temporary checkpoints."
        elif assisted:
            hint = "Use recorded position, facing and damage before each unedited frame when available."
        elif active:
            hint = "Corrections enabled. No correction data loaded."
        else:
            hint = "Position, facing and damage corrections are off. Replay inputs and setup still apply."
        self.correction_hint.configure(text=hint if recorded else "")
        self.reload_button.grid() if recorded and active != preferred else self.reload_button.grid_remove()
        enable(self.reload_button, self.ready)
        self.compare(engine)
        lines = [engine["detail"]] if engine.get("detail") else []
        if assisted and "corrections" in engine:
            count = engine["corrections"]
            lines.insert(0, f"{count:,} fighter {'adjustment' if count == 1 else 'adjustments'} during playback.")
        self.detail.configure(text="\n".join(lines))

    @staticmethod
    def describe_match(engine, recorded):
        report = engine.get("fidelity_report") or {}
        if not recorded:
            return "This drill has no source replay."
        if not engine.get("source_fighters"):
            return "No recorded fighter data for this frame."
        if mismatch := replay_mismatch(engine):
            return (f"First difference at frame {mismatch['frame']:,} · P{mismatch['port'] + 1} {mismatch['field']}"
                    f"\nNative {mismatch['actual']:g}  ·  Replay {mismatch['expected']:g}")
        if (engine.get("modified_attempt") or engine.get("takeover", -1) >= 0 or engine.get("recording")
                or engine.get("opponent_track_title") or engine.get("opponent_active") or engine.get("replay_muted")):
            return "Inputs changed. Differences from the match are expected."
        if report.get("status") == "match":
            return f"{report['compared_rows']:,} fighter samples matched in the last check."
        return "Partial comparison. Only frames with data from both sources can be checked."

    def compare(self, engine):
        positions = {}
        for source, key in (("Native", "fighters"), ("Replay", "source_fighters")):
            for f in fighter_samples(engine, key):
                try:
                    x, y = float(f["x"]), float(f["y"])
                except (KeyError, ValueError, TypeError):
                    continue
                if not (math.isfinite(x) and math.isfinite(y)):
                    continue
                action = (f.get("state_name") or f.get("action_name")
                          or state_name(f.get("state", f.get("action")), fighter_name(f.get("character"))))
                damage = "—" if f.get("percent") is None else f"{number(f['percent'])}%"
                positions[f["port"], source] = x, y, str(action), damage
        if positions == self.positions:
            return
        self.positions = positions
        rows = []
        for port in sorted({port for port, _ in positions}):
            pair = [positions.get((port, source)) for source in ("Native", "Replay")]
            rows.append((f"P{port + 1} X, Y", *(f"{p[0]:.1f}, {p[1]:.1f}" if p else "—" for p in pair)))
            rows.append((f"P{port + 1} Action", *(p[2] if p else "—" for p in pair)))
            rows.append((f"P{port + 1} Damage", *(p[3] if p else "—" for p in pair)))
        self.table.set_rows(("Fighter", "Native", "Replay"), rows)
        self.plot()

    def plot(self):
        """Both positions on a small stage map. The dot is the game and the ring is the replay."""
        self.map.delete("all")
        w, h = self.map.winfo_width(), self.map.winfo_height()
        if w < 30 or h < 30:
            return
        positions = self.positions or {}
        xlim = max([105] + [abs(p[0]) * 1.1 for p in positions.values()])
        ylim = max([65] + [abs(p[1]) * 1.15 for p in positions.values()])

        def point(x, y):
            return w / 2 + x * (w - 16) / (2 * xlim), (h - 24) / 2 - y * (h - 36) / (2 * ylim)

        x0, y0 = point(0, 0)
        self.map.create_line(6, y0, w - 6, y0, fill="#49636e")
        self.map.create_line(x0, 5, x0, h - 24, fill="#49636e")
        for (_, source), (x, y, *_) in sorted(positions.items(), key=lambda item: item[0][1], reverse=True):
            px, py = point(x, y)
            size, color, fill = (6, AMBER, "") if source == "Replay" else (3, "#74dbd2", "#74dbd2")
            self.map.create_oval(px - size, py - size, px + size, py + size, outline=color, fill=fill, width=2)
        self.map.create_text(5, h - 12, text="● Native", fill="#74dbd2", anchor="w", font=("Segoe UI", 8))
        self.map.create_text(w - 5, h - 12, text="○ Replay", fill=AMBER, anchor="e", font=("Segoe UI", 8))


class PracticeTools:
    """The All tools list and the page currently open from it."""

    LISTED = (OpponentTool, TimingTool, SetupTool, FighterDataTool)

    def __init__(self, panel, pane):
        self.panel, self.pane = panel, pane
        self.expanded = False
        self.current = "home"
        # The sidebar supplies this page's size. When both the header and
        # scrollbar disappear, propagating the canvas's 1x1 request can
        # leave the home page unmapped after returning from a tool.
        panel.grid_propagate(False)
        panel.columnconfigure(0, weight=1)
        panel.rowconfigure(1, weight=1)
        self.header = ttk.Frame(panel, style="Card.TFrame")
        self.header.columnconfigure(1, weight=1)
        self.back = ttk.Button(self.header, text="‹ All tools", width=0, command=lambda: self.show("home"))
        self.back.grid(row=0, column=0, sticky="w")
        self.heading = ttk.Label(self.header, style="Card.TLabel", font=("Segoe UI", 10, "bold"))
        self.heading.grid(row=0, column=1, padx=(8, 0), sticky="w")
        self.pages, self.names, self.links, self.tools = {}, {}, {}, {}
        self.build_home(self.add_page("home"))
        for tool in (*self.LISTED, AccuracyTool):
            self.names[tool.key] = tool.title
            self.tools[tool.key] = tool(self, self.add_page(tool.key))
            self.pages[tool.key].bind_scrolling()
        self.show("home")

    opponent = property(lambda self: self.tools["opponent"])
    timing = property(lambda self: self.tools["timing"])
    setup = property(lambda self: self.tools["setup"])
    live = property(lambda self: self.tools["live"])
    accuracy = property(lambda self: self.tools["sync"])

    def add_page(self, key):
        page = self.pages[key] = ScrollPane(self.panel)
        body = page.embed(ttk.Frame(page.canvas, padding=(4, 2, 4, 8), style="Card.TFrame"))
        body.columnconfigure(0, weight=1)
        return body

    def build_home(self, home):
        section(home, 0, "Edit frame inputs")
        description(home, 1, "Pauses on this frame so you can change buttons, sticks and triggers.")
        self.input_buttons = self.fighter_buttons(home, 2)
        self.editor_buttons = self.fighter_buttons(self.pane.app.panel_pages["inputs"], 0)
        section(home, 3, "Practice")
        for tool in self.LISTED:
            self.add_link(home, tool.key, tool.title, tool.caption)
        section(home, 8, "Game overlays")
        self.overlays = ttk.Frame(home, style="Card.TFrame")
        self.overlays.grid(row=9, column=0, sticky="ew")
        self.boxes = tk.BooleanVar(home)
        self.add_overlay("Hitboxes and hurtboxes", self.boxes,
                         lambda: self.pane.send("settings", boxes=self.boxes.get()))

    def add_overlay(self, label, variable, command):
        toggle = ttk.Checkbutton(self.overlays, text=label, variable=variable, command=command,
                                 style="Card.TCheckbutton")
        toggle.grid(row=self.overlays.grid_size()[1], column=0, sticky="w", pady=2)

    def add_overlay_switches(self, overlay):
        self.add_overlay("Controllers", overlay.enabled, overlay.set_enabled)
        self.add_overlay("Fighter states when paused", overlay.states_enabled, overlay.set_enabled)
        self.pages["home"].bind_scrolling()

    def fighter_buttons(self, parent, row):
        group = ttk.Frame(parent, style="Card.TFrame")
        group.grid(row=row, column=0, sticky="ew", pady=(4, 2))
        buttons = []
        for i in range(2):
            group.columnconfigure(i, weight=1, uniform="players")
            button = ttk.Button(group, text=f"P{i + 1}", width=1, command=lambda n=i: self.edit_fighter(n))
            button.grid(row=0, column=i, sticky="ew", padx=(0, 4) if not i else (4, 0))
            buttons.append(button)
        return buttons

    def edit_fighter(self, index):
        if index < len(self.pane.fighter_labels):
            self.pane.app.input_overlay.open_editor(self.pane.fighter_labels[index][0])

    def add_link(self, home, key, title, caption):
        # The whole two-line row is one keyboard-accessible navigation button.
        link = tk.Frame(home, bg=WHITE, takefocus=True, cursor="hand2",
                        highlightbackground=WHITE, highlightcolor=TEAL, highlightthickness=1)
        link.grid(row=home.grid_size()[1], column=0, sticky="ew")
        link.columnconfigure(0, weight=1)
        name = tk.Label(link, text=title, font=("Segoe UI", 10, "bold"), bg=WHITE, fg=INK, padx=4, pady=0)
        name.grid(row=0, column=0, sticky="w", pady=(4, 0))
        sub = tk.Label(link, text=caption, font=("Segoe UI", 9), bg=WHITE, fg=MUTED,
                       anchor="w", padx=4, pady=0, justify="left")
        sub.grid(row=1, column=0, sticky="ew", pady=(1, 4))
        sub.bind("<Configure>", lambda e: sub.configure(wraplength=max(1, e.width - 10)))
        tk.Label(link, text="›", font=("Segoe UI", 16), bg=WHITE, fg=TEAL).grid(row=0, column=1, rowspan=2)
        parts = (link, *link.winfo_children())

        def highlight(color):
            for widget in parts:
                widget.configure(bg=color)

        link.bind("<Enter>", lambda _: highlight(TINT))
        link.bind("<Leave>", lambda _: highlight(WHITE))
        for widget in parts:
            widget.bind("<Button-1>", lambda _: self.show(key))
        for event in ("<Return>", "<space>"):
            link.bind(event, lambda _: self.show(key))
        self.links[key] = link, name, sub

    def name_tool(self, key, title, caption):
        """A drill and a replay use the same page for different timing."""
        self.names[key] = title
        _, name, sub = self.links[key]
        name.configure(text=title)
        sub.configure(text=caption)
        if self.current == key:
            self.heading.configure(text=title)

    def show(self, key):
        self.current = key
        if key == "opponent":
            self.opponent.matrix_request = None
        elif key == "setup":
            self.setup.follow_game()
        if key == "home":
            self.header.grid_remove()
        else:
            self.heading.configure(text=self.names[key])
            self.header.grid(row=0, column=0, sticky="ew", pady=(0, 5))
        for name, page in self.pages.items():
            if key == name:
                page.grid(row=1, column=0, sticky="nsew")
                if key != "home":
                    page.canvas.yview_moveto(0)
            else:
                page.grid_remove()
        self.draw()

    def showing_loops(self):
        return self.expanded and self.current == "opponent" and self.opponent.page.get() == "loops"

    def display(self, before, changed):
        if changed or not self.pane.pending:
            self.boxes.set(bool((self.pane.state.get("settings") or {}).get("boxes")))
        self.sync_input_buttons()
        for tool in self.tools.values():
            tool.sync(before, changed)
        self.draw()

    def draw(self):
        if self.expanded and self.current != "home":
            self.tools[self.current].draw()

    def sync_input_buttons(self):
        editing = self.pane.app.input_overlay.port
        for i, buttons in enumerate(zip(self.input_buttons, self.editor_buttons)):
            port, name = self.pane.fighter_labels[i] if i < len(self.pane.fighter_labels) else (None, None)
            label = fighter_label(port, name) if name else f"P{i + 1}"
            for button in buttons:
                if button["text"] != label:
                    button.configure(text=label)
                enable(button, self.pane.ready and name)
            style = "Accent.TButton" if name and editing == port else "TButton"
            if str(buttons[1]["style"]) != style:
                buttons[1].configure(style=style)
