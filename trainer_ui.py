"""Melee Training Lab's desktop window. It connects the session, the game view and the sidebar."""

from __future__ import annotations

import ctypes
import queue
import re
import sys
import threading
import time
import traceback
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from app_updates import ASSETS as UPDATE_ASSETS, UpdateMenu
from details_editor import DetailsEditor
from dialogs import BookmarkButtonsDialog, ConfirmDialog, Dialog, ReplayFoldersDialog
from engine_session import read_json, write_json
from frame_inputs import BUTTONS
from game_setup import has_retail_engine, prepare_game, profile_directory, select_iso
from library_labels import situation_name
from library_panel import ALL_FOLDERS, LibraryPanel
from match_header import MatchHeader
from pad_overlay import InputOverlay, PadEditor
from practice_pane import PracticePane
from practice_surface import PracticeSurface
from recording_picker import RecordingPicker
from session import LabSession
from session_worker import SessionWorker, transport_state
from situation_file import EXTENSION as SITUATION_EXTENSION
from situation_player import SituationPlayer
from ui_theme import ScrollPane, apply_theme

PRELOAD_SECONDS = (10, 30, 60, 120)
FIGHTERS = (
    "Bowser", "Captain Falcon", "Donkey Kong", "Dr. Mario", "Falco", "Fox", "Ganondorf", "Ice Climbers",
    "Jigglypuff", "Kirby", "Link", "Luigi", "Mario", "Marth", "Mewtwo", "Mr. Game & Watch", "Ness", "Peach",
    "Pichu", "Pikachu", "Roy", "Samus", "Sheik", "Yoshi", "Young Link", "Zelda",
)
STAGES = ("Battlefield", "Final Destination", "Dream Land", "Yoshi's Story", "Fountain of Dreams", "Pokémon Stadium")
TYPING = {"Text", "Entry", "Spinbox", "TEntry", "TSpinbox", "TCombobox", "Menu"}


class TrainerApp:
    def __init__(self, root, session):
        self.root = root
        self.session = session
        self.worker = SessionWorker(session)
        self.worker.start()
        self.state = {}
        self.items = {}
        self.selected = {}
        self.mode = "practice"
        self.transition = self.form = None
        self.closing = False
        self.pending = self.masked_actions = 0
        self.pending_selection = self.selection_request = None
        self.switch_job = self.version_cover_job = None
        self.switch_timer_active = False
        self.presented_key = self.opened_id = self.opened_path = None
        self.notice, self.notice_until = "", 0.0
        self.held_release_keys = set()
        self.mac_shortcuts = root.tk.call("tk", "windowingsystem") == "aqua"
        root.title("Melee Training Lab")
        self.layout_file = session.data / "desk-layout.json"
        layout = read_json(self.layout_file, {})
        self.restore_window(layout)
        apply_theme(root)
        self.build_window(layout)
        self.input_overlay = InputOverlay(self, self.player.canvas)
        self.practice.tools.add_overlay_switches(self.input_overlay)
        self.show_panel("library")
        self.status = tk.StringVar(root, value="Opening the lab…")
        self.status_strip = ttk.Label(self.sidebar, textvariable=self.status, style="Status.TLabel", anchor="w",
                                      padding=(10, 5))
        self.status_strip.bind("<Configure>", lambda e: self.status_strip.configure(wraplength=max(1, e.width - 20)))
        self.show_status(True)
        self.bind_keys()
        self.add_menus()
        root.protocol("WM_DELETE_WINDOW", self.close)
        if self.mac_shortcuts:
            root.createcommand("::tk::mac::Quit", self.close)
        self.next_full_poll = 0.0
        self.tick_job = root.after(30, self.tick)

    # Window

    def restore_window(self, layout):
        root = self.root
        width = min(max(825, root.winfo_screenwidth() - 48), max(825, layout.get("width", 1360)))
        height = min(max(600, root.winfo_screenheight() - 105), max(600, layout.get("height", 850)))
        root.geometry(f"{width}x{height}")
        root.minsize(825, min(640, height))
        self.normal_size = (width, height)
        if layout.get("maximized") and root.tk.call("tk", "windowingsystem") == "win32":
            root.state("zoomed")

    def build_window(self, layout):
        root = self.root
        root.rowconfigure(0, weight=1)
        root.columnconfigure(0, weight=1)
        body = self.body = ttk.Panedwindow(root, orient="horizontal")
        body.grid(row=0, column=0, sticky="nsew")
        self.workspace = ttk.Frame(body, padding=(12, 8, 8, 6))
        self.sidebar = ttk.Frame(body, style="Card.TFrame", width=340, padding=(8, 8, 8, 6))
        self.sidebar.grid_propagate(False)
        body.add(self.workspace, weight=1)
        body.add(self.sidebar, weight=0)
        self.sidebar_width = layout.get("sidebar_width")
        self.dragging_sidebar = False
        body.bind("<Configure>", self.resized)
        body.bind("<ButtonPress-1>", self.grab_divider, add="+")
        body.bind("<ButtonRelease-1>", self.drop_divider, add="+")
        self.build_sidebar(layout)
        self.build_workspace()

    def resized(self, event):
        self.fit_sidebar(event.width)
        if self.root.state() == "normal":
            self.normal_size = (self.root.winfo_width(), self.root.winfo_height())

    def fit_sidebar(self, width):
        preferred = self.sidebar_width or min(385, max(332, round(width * .25)))
        size = min(max(300, preferred), max(300, width - 470))
        if width > 1 and self.body.sashpos(0) != width - size:
            self.body.sashpos(0, width - size)

    def grab_divider(self, event):
        self.dragging_sidebar = str(self.body.identify(event.x, event.y)) != ""

    def drop_divider(self, _event):
        if self.dragging_sidebar:
            self.dragging_sidebar = False
            self.sidebar_width = self.body.winfo_width() - self.body.sashpos(0)
            self.fit_sidebar(self.body.winfo_width())

    def build_sidebar(self, layout):
        self.sidebar.columnconfigure(0, weight=1)
        self.sidebar.rowconfigure(1, weight=1)
        nav = ttk.Frame(self.sidebar, style="Card.TFrame")
        nav.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        self.panel = tk.StringVar(self.root, value="library")
        self.panel_nav = tk.StringVar(self.root, value="library")
        self.panel_pages = {name: ttk.Frame(self.sidebar, style="Card.TFrame")
                            for name in ("library", "tools", "inputs")}
        for col, (name, label) in enumerate((("library", "Situations"), ("tools", "Practice tools"))):
            ttk.Radiobutton(nav, text=label, style="Panel.Toolbutton", variable=self.panel_nav, value=name,
                            command=lambda n=name: self.show_panel(n)).grid(row=0, column=col, sticky="ew")
            nav.columnconfigure(col, weight=1, uniform="nav")
        page = self.panel_pages["library"]
        page.columnconfigure(0, weight=1)
        page.rowconfigure(0, weight=1)
        kind = layout.get("library_filter")
        self.library = LibraryPanel(page, self, kind="All situations" if kind == "Hidden" else kind,
                                    folder=layout.get("library_folder", ALL_FOLDERS))
        self.library.grid(row=0, column=0, sticky="nsew")
        self.details = DetailsEditor(page, self.library.heading_font, self.send)
        self.details.grid(row=1, column=0, sticky="ew", pady=(6, 0))

    def build_workspace(self):
        area = self.workspace
        area.columnconfigure(0, weight=1)
        area.rowconfigure(1, weight=1)
        self.header = MatchHeader(area, self)
        self.header.grid(row=0, column=0, sticky="ew", pady=(0, 6))
        self.player = SituationPlayer(area, self.session, canvas_factory=PracticeSurface)
        self.player.grid(row=1, column=0, sticky="nsew")
        self.player.canvas.hide_game("Choose a situation")
        self.practice = PracticePane(self.player, self, self.player.canvas, self.panel_pages["tools"])

    def bind_keys(self):
        root = self.root
        root.bind("<F5>", lambda _: self.toggle_playback())
        root.bind("<F6>", lambda _: self.practice.transport("retry") if self.form is None else None)
        root.bind("<space>", self.playback_key)
        for key, action in (("Left", "backstep"), ("Right", "step")):
            root.bind(f"<{key}>", lambda e, a=action: self.step_key(e, a))
        for button in ("A", "B", "X", "Y", "Z", "L", "R"):
            root.bind(f"<Shift-KeyPress-{button}>", lambda e, name=button: self.release_key(e, name))
        root.bind("<KeyRelease>", lambda e: self.held_release_keys.discard(e.keysym.upper()), add="+")
        root.bind("<FocusOut>", lambda _: self.held_release_keys.clear(), add="+")
        command = "Command" if self.mac_shortcuts else "Control"
        root.bind(f"<{command}-f>", self.search_library)
        root.bind("<Control-Shift-R>", self.show_recordings)
        root.bind(f"<{command}-n>", lambda _: self.new())
        root.bind(f"<{command}-o>", lambda _: self.open_replay())
        root.bind("<Escape>", lambda _: self.form.cancel() if self.form is not None else None)

    def add_menus(self):
        command = "Command+" if self.mac_shortcuts else "Ctrl+"
        menus = tk.Menu(self.root)
        library = tk.Menu(menus, tearoff=False)
        library.add_command(label="Open replay…", accelerator=command + "O", command=self.open_replay)
        library.add_command(label="New situation…", accelerator=command + "N", command=self.new)
        library.add_command(label="Find a situation", accelerator=command + "F", command=self.search_library)
        library.add_separator()
        library.add_command(label="Rescan replays", command=self.scan)
        library.add_command(label="Replay folders…", command=self.source)
        library.add_command(label="Bookmark buttons…", command=self.choose_bookmark_buttons)
        if has_retail_engine():
            library.add_command(label="Choose Melee ISO…", command=lambda: select_iso(
                self.root, profile_directory() / "game-disc.json"))
        if not self.mac_shortcuts:
            library.add_separator()
            library.add_command(label="Exit", command=self.close)
        menus.add_cascade(label="Library", menu=library)
        playback = tk.Menu(menus, tearoff=False)
        playback.add_command(label="Play / pause", accelerator="Space", command=self.toggle_playback)
        playback.add_command(label="Retry", accelerator="F6", command=lambda: self.practice.transport("retry"))
        playback.add_separator()
        self.preload = tk.StringVar(self.root)
        self.preload_menu = tk.Menu(playback, tearoff=False, postcommand=self.fill_preload_menu)
        playback.add_cascade(label="Prepare before the mark", menu=self.preload_menu)
        menus.add_cascade(label="Playback", menu=playback)
        debug = tk.Menu(menus, tearoff=False)
        debug.add_command(label="Replay accuracy", command=self.show_replay_accuracy)
        menus.add_cascade(label="Debug", menu=debug)
        if getattr(sys, "frozen", False) and sys.platform in UPDATE_ASSETS:
            self.updates = UpdateMenu(self, menus)
        self.root.configure(menu=menus)

    def fill_preload_menu(self):
        """How much of the replay is ready for instant scrubbing the next time it loads."""
        current = float(self.state.get("settings", {}).get("lookback_seconds", 30))
        self.preload.set(f"{current:g}")
        self.preload_menu.delete(0, "end")
        for seconds in sorted({*map(float, PRELOAD_SECONDS), current}):
            self.preload_menu.add_radiobutton(
                label=f"{seconds:g} seconds", variable=self.preload, value=f"{seconds:g}",
                command=lambda s=seconds: self.send("settings", lookback_seconds=s))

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
        self.practice.tools.expanded = name == "tools"
        if name == "tools":
            self.practice.tools.show("home")

    def show_replay_accuracy(self):
        if not self.practice.selected or self.mode != "practice":
            self.notify("Open a replay to check accuracy.")
            return
        self.show_panel("tools")
        self.practice.tools.show("sync")

    def mount_frame_editor(self, overlay):
        page = self.panel_pages["inputs"]
        page.columnconfigure(0, weight=1)
        page.rowconfigure(1, weight=1)
        pane = ScrollPane(page)
        pane.grid(row=1, column=0, sticky="nsew")
        editor = pane.embed(PadEditor(pane.canvas, overlay))
        pane.bind_scrolling()
        return editor

    def show_frame_editor(self):
        self.practice.tools.sync_input_buttons()
        self.show_panel("inputs")

    def hide_frame_editor(self, return_to):
        if self.panel.get() == "inputs":
            self.show_panel(return_to)

    # Keyboard

    def toggle_playback(self):
        if self.form is None and self.selected and not self.transition and not self.pending_selection:
            self.practice.transport("toggle_pause")

    def on_game(self, widget):
        """Focus rests on the game or the window, rather than a control that uses the key itself."""
        return self.form is None and widget in (self.root, self.library.rows, self.player.canvas,
                                                self.practice.scale, self.practice.clip_timeline)

    def playback_key(self, event):
        # Preserve normal typing, focused button activation and combobox behavior.
        if self.on_game(event.widget):
            self.toggle_playback()
            return "break"

    def step_key(self, event, action):
        # A held key repeats. Skip repeats the game has not caught up with.
        if (self.on_game(event.widget) and self.practice.ready and self.pending < 3
                and not event.state & (0x1 | 0x4 | 0x8)):
            self.practice.send(action)
            return "break"

    def release_key(self, event, name):
        if (self.form or self.transition or self.pending_selection or self.mode != "practice"
                or event.widget.winfo_toplevel() != self.root
                or event.widget.winfo_class() in TYPING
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

    # Forms and messages

    def hold_playback(self):
        """Pause a playing game while a form covers it. Returns what release_playback needs to resume it."""
        engine = self.state.get("engine") or {}
        if (engine.get("situation_id") != self.selected.get("id") or not engine.get("ready")
                or engine.get("seeking") or engine.get("recording") or self.practice.paused()):
            return None
        self.send("pause")
        return self.selected["id"], engine.get("pid")

    def release_playback(self, held):
        if (held and not self.transition and not self.pending_selection and self.form is None
                and held == (self.selected.get("id"), (self.state.get("engine") or {}).get("pid"))):
            self.send("resume")

    def confirm(self, title, prompt, action, accept):
        return ConfirmDialog(self, title, prompt, action, accept)

    def show_status(self, visible):
        # Messages use the space the sidebar keeps free for feedback, so they
        # neither resize the game nor cover a control.
        if visible:
            if not self.status_strip.winfo_manager():
                self.status_strip.place(x=0, rely=1, relwidth=1, anchor="sw")
                self.status_strip.lift()
        else:
            self.status_strip.place_forget()

    def notify(self, text, seconds=8):
        self.notice = text
        self.notice_until = time.monotonic() + seconds
        self.status.set(text)
        self.show_status(True)

    # Library

    def current_id(self):
        """The situation being opened, or the open one."""
        return str(self.pending_selection or self.state.get("selected_id") or "")

    def search_library(self, _event=None):
        if self.form is None:
            self.show_panel("library")
            self.library.search_entry.focus_set()
        return "break"

    def rename_open_situation(self):
        """Titles are edited in one place, below the library."""
        if self.selected and self.form is None:
            self.show_panel("library")
            self.details.edit_title()
        return "break"

    def new(self):
        if self.form is not None:
            return
        catalog = self.state.get("catalog", {})
        fighters, stages = catalog.get("fighters") or FIGHTERS, catalog.get("stages") or STAGES
        form = Dialog(self, "New situation")
        form.field("title", "Title", "", optional=True)
        for key, label, choices, preferred in (("player", "Player", fighters, "Fox"),
                                               ("opponent", "Opponent", fighters, "Marth"),
                                               ("stage", "Stage", stages, "Battlefield")):
            form.field(key, label, preferred if preferred in choices else choices[0], choices)
        form.notes()
        form.finish("Create", lambda values: self.create_and_show("new", values))

    def create_and_show(self, action, params):
        self.details.save()
        self.library.show_everything()
        self.send(action, **params)

    def source(self):
        ReplayFoldersDialog(self)

    def choose_bookmark_buttons(self):
        BookmarkButtonsDialog(self)

    def scan(self):
        if not self.state.get("settings", {}).get("replay_dir"):
            self.source()
        else:
            self.send("scan")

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

    def share_situation(self, item):
        root_id = item.get("root_id", item["id"])
        engine = self.state.get("engine") or {}
        if (self.selected.get("root_id", self.selected.get("id")) == root_id
                and (engine.get("modified_attempt") or engine.get("recording"))):
            self.confirm("Share saved recordings", "The file includes the original and every saved variation. "
                         "To include your current edits, cancel and save them first.", "Share without edits",
                         lambda: self.root.after_idle(self.export_situation, item))
        else:
            self.export_situation(item)

    def export_situation(self, item):
        source = self.items.get(item.get("root_id", item["id"]), item)
        title = re.sub(r'[\\/:*?"<>|\x00-\x1f]', "-", situation_name(source)).strip(" .") or "Situation"
        path = filedialog.asksaveasfilename(
            parent=self.root, title="Share situation and saved variations",
            initialfile=title[:100] + SITUATION_EXTENSION, defaultextension=SITUATION_EXTENSION,
            filetypes=[("Training Lab situation", "*.mtlab")],
        )
        if path:
            self.details.save()
            self.notify("Saving shared situation…")
            self.send("export_situation", id=item["id"], path=str(path))

    def delete(self, item=None):
        item = item or self.selected
        kind, identity = item.get("kind"), item.get("id")
        if kind not in ("custom", "version", "replay") or self.transition or self.pending_selection or self.form:
            return
        opened = identity == self.selected.get("id")
        noun = {"version": "variation", "replay": "replay"}.get(kind, "situation")
        verb = "Remove" if kind == "replay" else "Delete"
        prompt = f"{verb} “{situation_name(item)}” from your library?"
        if kind == "replay":
            prompt += " The replay file stays on your computer."
        children = sum(row.get("parent_id") == identity for row in self.items.values())
        if children:
            prompt += f" Its {'variation stays' if children == 1 else f'{children} variations stay'} in the library."
        unsaved = opened and self.state.get("has_practice_attempt")
        if unsaved:
            prompt += " Your unsaved attempt is deleted too."

        def remove():
            self.details.save()
            if opened:
                self.input_overlay.close_editor()
            self.player.forget_situation(identity)
            self.transition = ("delete", identity)
            self.send("delete", id=identity, expected_kind=kind)

        form = self.confirm(f"{verb} {noun}", prompt, f"{verb} {noun}", remove)
        if unsaved:
            def save_first():
                form.destroy()
                self.practice.save_variation()

            ttk.Button(form.body, text="Save attempt as a new variation…", command=save_first).grid(
                row=1, column=0, sticky="w")

    # Opening situations and variations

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
        self.details.save()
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
        self.library.show_selected(identity)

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
        RecordingPicker(self).request()
        return "break"

    def choose_version(self, identity):
        if self.transition and self.transition[0] not in ("enter", "version"):
            return
        if identity != self.current_id():
            self.choose_situation(identity, version=True)

    # Commands and results

    @staticmethod
    def mask_action(action):
        """Cover the game while it moves to another point, so the frames between never flash by."""
        return action in ("seek", "retry", "reload_corrections")

    def send(self, action, **params):
        if self.closing:
            return
        if action in ("enter", "leave", "select", "version", "save_version", "save_changes", "save", "seek", "retry",
                      "step", "backstep", "pause", "resume", "discard_inputs", "delete", "control", "replay_input"):
            self.input_overlay.editor.flush()
        if action in ("enter", "leave", "version", "save_version", "save_changes", "pair_recordings"):
            self.presented_key = None
        if self.mask_action(action):
            self.masked_actions += 1
            if action != "seek" and self.selected:
                self.player.reset_picture()
                engine = self.state.get("engine", {})
                if engine.get("modified_attempt"):
                    self.player.hold_native(engine.get("frame"))
                if self.selected.get("asset") or self.selected.get("path"):
                    self.player.picture(self.cue_for(self.selected), original=not engine.get("modified_attempt"))
        if action in ("select", "enter", "version"):
            self.details.save()
            self.pending_selection = params["id"]
            self.selection_request = params
        self.pending += 1
        self.worker.tasks.put((action, params))
        if self.tick_job is not None:
            self.root.after_cancel(self.tick_job)
            self.tick_job = self.root.after(5, self.tick)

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
        """Apply finished commands, then ask for the next snapshot. Returns the delay before the next turn."""
        while True:
            try:
                action, params, state, error = self.worker.results.get_nowait()
            except queue.Empty:
                break
            self.receive(action, params, state, error)
        return self.schedule_poll()

    def receive(self, action, params, state, error):
        if action:
            self.pending = max(0, self.pending - 1)
            if self.mask_action(action):
                self.masked_actions = max(0, self.masked_actions - 1)
            if action in ("select", "enter", "version") and not self.finish_selection(params, state, error):
                return
        else:
            self.worker.poll_queued = False
        if action == "recording_matrix":
            self.show_matrix(params, state, error)
            return
        self.details.saved(action, params, error)
        if (self.transition and action == self.transition[0]
                and (action in ("leave", "save_version") or self.transition[1] == params.get("id"))):
            self.transition = None
        if error:
            self.show_error(action, params, error)
        elif state is not None and self.report_result(action, params, state):
            if not self.pending_selection or state.get("selected_id") == self.pending_selection:
                self.display(state)

    def finish_selection(self, params, state, error):
        """In A → B → A, both A requests have the same id. Only the most recent one can finish the switch."""
        if self.switch_job is not None or params is not self.selection_request:
            return False
        if self.pending_selection and self.pending_selection != params["id"]:
            return False
        if state is None and error is None:  # superseded in the command queue
            return False
        if error or (state or {}).get("selected_id") == self.pending_selection:
            self.pending_selection = None
            if error:
                self.switch_timer(False)
        return True

    def show_matrix(self, params, state, error):
        if isinstance(self.form, RecordingPicker) and self.form.identity == params["id"]:
            if error:
                self.form.failed(error)
            elif (state or {}).get("recording_matrix"):
                self.form.populate(state["recording_matrix"])
            else:
                self.form.failed("The situation changed. Read its recordings again.")

    def show_error(self, action, params, error):
        if action == "pair_recordings" and isinstance(self.form, RecordingPicker):
            self.form.failed(error)
        elif action == "patch_inputs":
            self.input_overlay.editor.result(error, params, {})
        elif action in ("enter", "version"):
            if self.version_cover_job is not None:
                self.root.after_cancel(self.version_cover_job)
                self.version_cover_job = None
            self.offer_reopen(error)
        self.notify(error, seconds=9)

    def offer_reopen(self, message):
        self.practice.screen.hide_game(message)
        self.practice.pause_button.configure(text="Retry")
        self.practice.pause_button.state(["!disabled"])

    def report_result(self, action, params, state):
        """Confirm a finished command. Returns False when its snapshot must not be drawn."""
        if self.transition == ("delete", state.get("selected_id")):
            return False
        if action in ("step", "backstep"):
            prior, issued = self.state.get("engine", {}), state.get("engine", {})
            if prior.get("pid") == issued.get("pid") and transport_state(prior) == transport_state(issued):
                # The worker dispatched the command before the game finished.
                # Keep the last painted frame until its replacement arrives.
                return False
        if action == "patch_inputs":
            self.input_overlay.editor.result(None, params, state.get("engine") or {})
        elif action == "discard_inputs":
            if self.input_overlay.port is not None:
                self.input_overlay.close_editor()
            self.notify("Edits discarded. Stepping forward follows this version.")
        elif action == "pair_recordings":
            return self.report_pair(state)
        elif action == "save_version":
            self.notify(f"Saved “{params['title']}”")
        elif action == "open_replay":
            self.notice_until = 0
        elif action == "export_situation":
            self.notify(f"Saved {Path(params['path']).name}")
        elif action == "mark_moment":
            self.notify("Saved this moment to the library")
        elif action == "save_changes":
            self.player.forget_situation(params["id"])
            name = next((v["title"] for v in state.get("versions", ()) if v["id"] == params["id"]), "")
            self.notify(f"Saved changes to “{name}”" if name else "Changes saved")
        elif action == "save":
            self.notify(f"Copied to “{params['title']}”" if params["title"] else "Copied to a new situation")
        elif action == "create_folder" and state.get("created_folder_id"):
            self.library.folder_id = state["created_folder_id"]
        elif action == "move_situation":
            self.notify(f"Moved to {self.library.folder_names.get(params['folder_id'], 'Unfiled')}")
        elif action == "delete":
            self.details.forget(params["id"])
            noun = {"version": "Variation deleted", "replay": "Replay removed"}.get(
                params.get("expected_kind"), "Situation deleted")
            self.notify(state.get("delete_warning") or noun)
        return True

    def report_pair(self, state):
        if isinstance(self.form, RecordingPicker):
            self.form.destroy()
        saved = state["saved_pair"]
        if "open_error" not in saved:
            self.notify(f"Saved “{saved['title']}”")
            return True
        self.notify(f"Saved “{saved['title']}”. {saved['open_error']} Open the variation by name to retry.")
        if saved["id"] != state["selected_id"] or self.pending_selection:
            return True
        self.opened_id, self.opened_path = saved["id"], None
        self.display(state)
        self.offer_reopen(saved["open_error"])
        return False

    def schedule_poll(self):
        now = time.monotonic()
        engine = self.state.get("engine") or {}
        screen = self.practice.screen
        opening = (engine.get("running") and engine.get("situation_id") == self.selected.get("id")
                   and not screen.visible and screen.winfo_ismapped()
                   and not self.transition and self.form is None and not self.practice.dragging
                   and not self.masked_actions and self.mode == "practice")
        if opening and screen.show_requested:
            # Windows can reveal an acknowledged frame between snapshots. Read
            # that window directly rather than redrawing every desktop control.
            if self.present_game(engine, requested=True):
                self.input_overlay.sync_badge()
                opening = False
        waiting = opening and not screen.show_requested
        if waiting:
            self.next_full_poll = min(self.next_full_poll, now + .012)
        if not self.worker.poll_queued and not self.pending:
            poll = None
            if now >= self.next_full_poll:
                self.next_full_poll = now + (.012 if waiting else .120)
                poll = {}
            elif self.mode == "practice" and engine.get("ready") and not self.transition:
                poll = {"transport": transport_state(engine)}
            if poll is not None:
                self.worker.poll_queued = True
                self.worker.tasks.put((None, poll))
        # Collect a finished snapshot on the next UI turn. Sleeping for a full
        # polling period *after* dispatch used to add up to two periods per step.
        if opening or self.pending_selection:
            return 5
        if self.pending or self.worker.poll_queued:
            return 12
        return max(1, min(120, round((self.next_full_poll - now) * 1000)))

    # Drawing

    def display(self, state, *, provisional=False):
        self.state = state
        self.items = {str(item["id"]): item for item in state.get("situations", [])}
        identity = str(state.get("selected_id") or "")
        changed = identity != self.selected.get("id", "")
        item = self.selected = self.items.get(identity, {})
        self.library.display(self.items, {f["id"]: f["name"] for f in state.get("library_folders", ())},
                             state.get("scan", {}))
        if changed and not self.pending_selection:
            self.library.show_selected(identity)
        root = self.items.get(item.get("root_id"), item) if item.get("kind") == "version" else item
        self.header.display(item, root, state.get("versions", ()))
        self.details.display(item, state.get("notes", ""))
        engine = state.get("engine") or {}
        same_engine = bool(identity and engine.get("situation_id") == identity and engine.get("running"))
        self.display_player(item, engine, same_engine, changed, provisional)
        if same_engine and not self.transition:
            self.opened_id, self.opened_path = identity, item.get("path")
        elif (item and not same_engine and not self.transition and self.form is None
              and (self.opened_id, self.opened_path) != (identity, item.get("path"))):
            self.choose_situation(identity)
            return
        self.player.posters.set_busy(bool(same_engine or self.transition or self.pending_selection
                                         or (not item and state.get("scan", {}).get("running"))))
        if self.mode == "practice" and not self.transition and engine.get("situation_id") == identity:
            self.practice.display(state)
            native_at_pointer = (not self.practice.dragging or
                                 (self.practice.drag_sent == self.practice.drag_target == engine.get("frame")))
            if not self.masked_actions and self.form is None and native_at_pointer:
                self.present_game(engine)
        self.input_overlay.sync_badge()
        self.status.set(self.notice if time.monotonic() < self.notice_until else "")
        self.show_status(bool(self.status.get()))

    def display_player(self, item, engine, same_engine, changed, provisional):
        """Cover a changing selection with its own still until the native game is ready."""
        recorded = item.get("path") or item.get("asset")
        settings = self.state.get("library_settings", self.state.get("settings", {}))
        if not item:
            self.practice.grid_remove()
            self.practice.feedback.grid_remove()
            if changed:
                self.player.reset_picture()
                self.practice.screen.hide_game("Choose a situation")
            return
        if recorded:
            self.player.select(item, settings)
        if not (changed or provisional):
            return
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
                frame, modified = resume.get("frame", cue), resume.get("branch")
            if recorded:
                self.player.picture(frame, original=not modified, conceal=not revealing)
            if not same_engine or self.transition:
                low = self.session.preview_range(item)[0] if recorded else cue
                self.practice.prepare_selection(item, settings, low, frame)
        self.practice.grid(row=1, column=0, sticky="ew")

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
                                              library_filter=self.library.kind.get(),
                                              library_folder=self.library.folder_id))
        except OSError:
            pass
        self.details.save()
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
