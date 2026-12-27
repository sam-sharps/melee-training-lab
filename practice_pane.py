"""Playback controls under the game: transport, clip bounds, fighter choice and saving."""

from pathlib import Path
import tkinter as tk
from tkinter import ttk

from clip_timeline import ClipTimeline
from dialogs import Dialog
from fighter_states import fighter_label
from practice_tools import PracticeTools, replay_mismatch
from preview_settings import clip_bounds, frame_clock, input_window
from ui_theme import MUTED, enable, reserve_button_text


class PracticePane(ttk.Frame):
    """Drive the match shown above it. The tools share its view of the current situation."""

    def __init__(self, parent, app, screen, tools_panel):
        super().__init__(parent)
        self.app = app
        self.root = app.root
        self.screen = screen
        self.state = {}
        self.selected = {}
        self.pending = 0
        self.dragging = False
        self.play_intent = None
        self.pending_trim = None
        self.fighters = {}
        self.fighter_labels = ()
        self.drag_job = self.drag_target = self.drag_sent = None
        self.columnconfigure(0, weight=1)
        self.build_transport()
        self.build_actions()
        # Contextual hints and drill scores can span several lines. They
        # belong in the sidebar's layout, independent of the native viewport.
        sidebar = app.sidebar
        self.feedback = ttk.Label(sidebar, text="\n", style="CardDim.TLabel", anchor="w", width=1)
        sidebar.rowconfigure(2, minsize=self.feedback.winfo_reqheight() + 4)
        self.feedback.grid(row=2, column=0, sticky="ew", pady=(4, 0))
        self.feedback.grid_remove()
        self.feedback.bind("<Button-1>", lambda _: app.show_replay_accuracy() if self.feedback["cursor"] else None)
        sidebar.bind("<Configure>", lambda e: self.feedback.configure(wraplength=max(1, e.width - 20)), add="+")
        self.tools = PracticeTools(tools_panel, self)

    def send(self, action, **params):
        self.app.send(action, **params)

    @property
    def recorded(self):
        return bool(self.selected.get("path") or self.selected.get("asset"))

    @property
    def ready(self):
        """The displayed game can take a command that changes the attempt."""
        engine = self.state.get("engine") or {}
        return bool(engine.get("running") and engine.get("presentation_ready", engine.get("ready"))
                    and not engine.get("seeking") and not engine.get("recording")
                    and not self.app.pending_selection and not self.app.transition)

    def build_transport(self):
        transport = ttk.Frame(self, padding=(0, 6, 0, 0))
        transport.grid(row=0, column=0, sticky="ew")
        transport.columnconfigure(1, weight=1)
        self.clip_timeline = ClipTimeline(transport, on_scrub=self.clip_scrub, on_trim=self.clip_trim)
        self.clip_timeline.grid(row=0, column=0, columnspan=4, sticky="ew")
        self.clip_timeline.grid_remove()
        self.scale = ttk.Scale(transport, orient="horizontal", takefocus=True)
        self.scale.grid(row=0, column=0, columnspan=4, sticky="ew")
        self.scale.bind("<ButtonPress-1>", self.scrub)
        self.scale.bind("<B1-Motion>", self.scrub)
        self.scale.bind("<ButtonRelease-1>", self.end_scrub)
        for key, delta in (("<Left>", -1), ("<Right>", 1)):
            self.scale.bind(key, lambda _, d=delta: self.step_cursor(d))

        art = Path(__file__).with_name("assets") / "gamecube"
        self.shortcut_icons = {
            name: tk.PhotoImage(master=transport, file=str(art / f"shortcut-{name}.gif"))
            for name in ("left", "right", "down", "start")
        }

        def shortcut(parent, text, icon, command, width):
            return ttk.Button(parent, text=text, image=self.shortcut_icons[icon], compound="left",
                              command=command, width=width)

        self.pause_button = shortcut(transport, "Pause", "start", lambda: self.transport("toggle_pause"), 7)
        self.pause_button.grid(row=1, column=0, sticky="nsew", padx=(0, 8))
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
        self.time_text = tk.StringVar(self)
        clock = self.clock = ttk.Label(transport, textvariable=self.time_text, width=9, anchor="e")
        clock.grid(row=1, column=2, padx=(5, 0))
        shortcuts = self.shortcuts = ttk.Frame(transport)
        shortcuts.grid(row=1, column=3, sticky="e", padx=(4, 0))
        self.back_button = shortcut(shortcuts, "−1", "left", lambda: self.send("backstep"), 3)
        self.step_button = shortcut(shortcuts, "+1", "right", lambda: self.send("step"), 3)
        self.retry_button = shortcut(shortcuts, "Retry", "down", lambda: self.transport("retry"), 5)
        for col, button in enumerate((self.back_button, self.step_button, self.retry_button)):
            button.grid(row=0, column=col, sticky="nsew", padx=1)

        def fit_transport(event):
            primary = (self.pause_button.winfo_reqwidth() + 8 + clip_options.winfo_reqwidth()
                       + clock.winfo_reqwidth() + 5)
            narrow = event.width < primary + shortcuts.winfo_reqwidth() + 5
            # At the minimum window width, even the clip controls alone may
            # need a dedicated row. Otherwise Tk silently hides the Edits menu.
            compact = event.width < primary
            clip_options.grid(row=2 if compact else 1, column=0 if compact else 1,
                              columnspan=4 if compact else 1, sticky="w", pady=(3 if compact else 0, 0))
            shortcuts.grid(row=2 if narrow and not compact else 1, column=0 if narrow and not compact else 3,
                           columnspan=4 if narrow and not compact else 1, sticky="e",
                           padx=(4, 0), pady=(3 if narrow and not compact else 0, 0))

        transport.bind("<Configure>", fit_transport)

    def build_actions(self):
        options = self.options = ttk.Frame(self)
        options.grid(row=1, column=0, sticky="ew", pady=(6, 0))
        options.columnconfigure(1, weight=1)
        self.choices = ttk.Frame(options)
        self.choices.grid(row=0, column=0, sticky="w")
        self.control_choice = tk.IntVar(self, value=-1)
        self.replay_inputs = {}
        self.replay_button = ttk.Menubutton(self.choices, text="Replay inputs")
        reserve_button_text(self.replay_button, "Replay inputs", "Both replays off",
                            *(f"P{p} replay off" for p in range(1, 5)))
        self.replay_menu = tk.Menu(self.replay_button, tearoff=False)
        self.replay_button.configure(menu=self.replay_menu)
        self.actions = ttk.Frame(options)
        self.actions.grid(row=0, column=2, sticky="e")
        self.save_changes_button = ttk.Button(self.actions, text="Save changes", command=self.save_changes)
        self.mark_button = ttk.Button(self.actions, text="Mark moment", command=self.mark_moment)
        self.fork_button = ttk.Button(self.actions, text="Save as new variation…", command=self.save_variation)
        self.fork_button.pack(side="left")
        options.bind("<Configure>", self.fit_controls)

    def fit_controls(self, _=None):
        """Fit player names and actions into the available game width."""
        width = self.options.winfo_width() if self.options.winfo_ismapped() else self.screen.winfo_width()
        if width <= 1:
            return
        row = column = used = 0
        buttons = list(self.fighters.values())
        if self.recorded:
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
        for button in (self.save_changes_button, self.mark_button):
            if button.winfo_manager():
                action_width += button.winfo_reqwidth() + 4
        narrow = row > 0 or used + action_width + 6 > width
        self.actions.grid(row=int(narrow), column=0 if narrow else 2, sticky="w" if narrow else "e",
                          pady=(3 if narrow else 0, 0))

    # Scrubbing and clip bounds

    def scrub(self, event):
        if not self.selected:
            return "break"
        self.dragging = True
        self.scale.focus_set()
        low, high = float(self.scale["from"]), float(self.scale["to"])
        fraction = max(0, min(1, (event.x - 10) / max(1, self.scale.winfo_width() - 20)))
        frame = round(low + fraction * (high - low))
        self.scale.set(frame)
        self.time_text.set(frame_clock(self.selected, frame))
        return "break"

    def end_scrub(self, event):
        if self.dragging:
            self.scrub(event)
            self.dragging = False
            self.send("seek", frame=round(self.scale.get()))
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
        self.time_text.set(frame_clock(self.selected, frame))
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
        self.time_text.set(frame_clock(self.selected, frame))

    # Drawing

    def display(self, state):
        previous = self.selected.get("id")
        self.selected = state.get("engine", {}).get("situation") or {}
        changed = self.selected.get("id") != previous
        before, self.state = self.state, state
        self.pending = self.app.pending
        engine, settings = state.get("engine", {}), state.get("settings", {})
        if changed:
            self.show_situation_controls()
        if changed or not self.pending:
            speed = int(settings.get("speed", 100))
            self.speed.set(speed)
            self.speed_button.configure(text=f"{speed / 100:g}×")
        self.draw_fighters(engine)
        self.draw_feedback(engine)
        self.draw_transport(engine)
        self.draw_position(engine, settings)
        self.tools.display(before, changed)

    def show_situation_controls(self):
        """A replay has a trimmable timeline. A drill has a plain scrubber."""
        self.clip_timeline.cancel_drag()
        self.clip_timeline.clear()
        self.cancel_drag_seek()
        self.dragging = False
        self.pending_trim = None
        bounds = (self.set_start_button, self.set_end_button)
        if self.recorded:
            for button in bounds:
                button.pack(side="left", before=self.edits_button, padx=(3, 0))
            self.scale.grid_remove()
            self.clip_timeline.grid()
        else:
            for button in bounds:
                button.pack_forget()
            self.clip_timeline.grid_remove()
            self.scale.grid()

    def draw_fighters(self, engine):
        participants = tuple((p["port"], p["character"]) for p in engine.get("participants", []))
        relayout = participants != self.fighter_labels or (self.recorded and bool(participants)) != bool(self.replay_inputs)
        if relayout:
            self.build_fighters(participants)
        muted = engine.get("replay_muted", 0)
        control, armed = engine.get("takeover", -1), engine.get("armed_port", -1)
        off = []
        for port, name in participants:
            if port in self.replay_inputs:
                plays = control != port and not (muted & (1 << port))
                if self.replay_inputs[port].get() != plays:
                    self.replay_inputs[port].set(plays)
                if not plays:
                    off.append(port)
            label = f"{'Playing' if port == control else 'Play'} {fighter_label(port, name)}"
            if self.fighters[port]["text"] != label:
                self.fighters[port].configure(text=label)
        menu_label = ("Replay inputs" if not off else "Both replays off" if len(off) == 2
                      else f"P{off[0] + 1} replay off")
        if self.replay_button.cget("text") != menu_label:
            self.replay_button.configure(text=menu_label)
        self.control_choice.set(-2 if engine.get("recording") else armed if armed >= 0 else control)
        kind = self.selected.get("kind")
        for button, shown in ((self.mark_button, kind == "replay"), (self.save_changes_button, kind == "version")):
            if shown != bool(button.winfo_manager()):
                if shown:
                    button.pack(side="left", before=self.fork_button, padx=(0, 4))
                else:
                    button.pack_forget()
                relayout = True
        if relayout:
            self.fit_controls()

    def build_fighters(self, participants):
        self.replay_menu.delete(0, "end")
        self.replay_inputs.clear()
        for button in self.fighters.values():
            button.destroy()
        self.fighters.clear()
        self.fighter_labels = participants
        for port, name in participants:
            label = fighter_label(port, name)
            button = self.fighters[port] = ttk.Radiobutton(
                self.choices, variable=self.control_choice, value=port, command=lambda p=port: self.choose_control(p))
            reserve_button_text(button, f"Play {label}", f"Playing {label}")
            if self.recorded:
                self.replay_inputs[port] = tk.BooleanVar(self, value=True)
                self.replay_menu.add_checkbutton(label=label, variable=self.replay_inputs[port],
                                                 command=lambda p=port: self.set_replay_input(p))

    def draw_feedback(self, engine):
        """One line of guidance or drill results under the sidebar."""
        mismatch = replay_mismatch(engine) if self.recorded else None
        hint = engine.get("drill_feedback") or ""
        if hint in (self.selected.get("notes"), self.selected.get("description")):
            hint = ""
        armed = engine.get("armed_port", -1)
        if armed in dict(self.fighter_labels) and not (engine.get("replay_muted", 0) & (1 << armed)):
            hint = (f"{'Resume, then move' if engine.get('paused') else 'Move'} or press a controller button "
                    f"to play as {dict(self.fighter_labels)[armed]}.")
        if engine.get("recording"):
            hint = ("" if self.tools.showing_loops() else
                    f"Recording slot {engine.get('slot', 1)}. Stop in Opponent behavior › Short loops.")
        elif engine.get("paused") and engine.get("fighters"):
            hint = ""
        if mismatch:
            hint = f"Replay differs at frame {mismatch['frame']:,}. Open Replay accuracy ›"
        if self.feedback["text"] != hint:
            self.feedback.configure(text=hint, cursor="hand2" if mismatch else "",
                                    foreground="#944211" if mismatch else MUTED)
        if bool(hint) != bool(self.feedback.winfo_manager()):
            self.feedback.grid() if hint else self.feedback.grid_remove()

    def draw_transport(self, engine):
        app = self.app
        ready = bool(engine.get("presentation_ready", engine.get("ready")) and not engine.get("seeking")
                     and not app.transition)
        # The session worker can finish before the engine executes its last
        # command. Keep toggling the requested state until that tick arrives.
        settled = (ready and not self.dragging and not app.pending
                   and engine.get("ack", 0) >= engine.get("issued", 0))
        if settled or engine.get("error") or not engine.get("running"):
            self.play_intent = None
        paused = self.paused()
        self.pause_button.configure(text="Play" if paused else "Pause")
        for button in (*self.fighters.values(), self.pause_button, self.speed_button, self.back_button,
                       self.step_button, self.retry_button):
            enable(button, ready)
        if self.play_intent is not None and not self.dragging:
            enable(self.pause_button, True)
        enable(self.replay_button, ready and "replay_muted" in engine and not app.pending_selection
               and not engine.get("recording"))
        frame = engine.get("frame")
        trimmable = (self.recorded and ready and not app.pending_selection and frame is not None and
                     self.selected.get("first_frame", frame) <= frame <= self.selected.get("last_frame", frame))
        for button in (self.set_start_button, self.set_end_button, self.mark_button):
            enable(button, trimmable)
        can_save = ready and engine.get("presentation_ready") and not app.pending_selection
        enable(self.fork_button, can_save)
        enable(self.save_changes_button, can_save and engine.get("modified_attempt"))
        enable(self.edits_button, ready and paused and engine.get("first_edit") is not None)

    def draw_position(self, engine, settings):
        frame = engine.get("frame")
        if not self.selected or frame is None or self.dragging or engine.get("seeking") or self.play_intent is not None:
            return
        first, last, mark, start, _, end = clip_bounds(self.selected, settings)
        if self.recorded:
            if (start, end) == self.pending_trim or not self.pending:
                self.pending_trim = None
            if self.pending_trim is not None:
                start, end = self.pending_trim
            timeline = self.clip_timeline
            timeline.set_input_window(*input_window(settings, start, end))
            timeline.set_range(first, last, mark, start, end, preload_start=engine.get("scrub_start", start),
                               review=self.selected.get("kind") == "replay",
                               moments=self.state.get("marked_frames", ()))
            if (engine.get("pid") and engine.get("paused") and self.app.mode == "practice"
                    and self.app.input_overlay.visible and self.screen.visible):
                # A queued session snapshot can be older than the most
                # recent native sample already painted by the input viewer.
                frame = timeline.frame
            else:
                timeline.set_position(frame)
        else:
            low = min(start, frame, engine.get("scrub_start", start))
            high = max(end, frame)
            self.scale.configure(from_=max(first, low), to=max(low + 1, min(last, high)))
            self.scale.set(frame)
        self.time_text.set(frame_clock(self.selected, frame))

    # Actions

    def copy_situation(self):
        """Keep the open attempt as its own situation, with a separate set of variations."""
        if not self.selected or self.app.form or not self.ready:
            return
        self.app.details.save()
        box = Dialog(self.app, "Copy to a new situation")
        box.field("title", "Name", self.selected.get("title", ""))
        box.notes(self.state.get("notes", ""))
        box.finish("Copy", lambda values: self.send("save", target="game", **values))
        box.first.selection_range(0, "end")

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
        self.app.details.save()
        self.app.transition = ("save_changes", self.selected["id"])
        self.send("save_changes", target="game", id=self.selected["id"], asset=self.selected["asset"], pid=engine["pid"])

    def save_variation(self):
        if not self.selected or self.app.form or self.app.transition:
            return
        self.app.details.save()
        box = Dialog(self.app, "Save variation")
        family = self.state.get("versions", ())
        titles = {v["title"] for v in family}
        number = 1
        while f"Variation {number}" in titles:
            number += 1
        box.field("title", "Name", f"Variation {number}")
        box.finish("Save variation", lambda values: self.app.save_variation(values["title"]))
        box.first.selection_range(0, "end")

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
        # A single step runs the game for one frame without leaving the freeze.
        eng = self.state.get("engine", {})
        return eng.get("paused") is True or eng.get("frame_mode") is True
