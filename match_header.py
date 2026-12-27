"""The open situation's name and its variation picker, above the game."""

import tkinter as tk
from tkinter import ttk

from library_labels import matchup, replay_player_names, situation_name
from ui_theme import enable


class MatchHeader(ttk.Frame):
    """Every control keeps its place, so switching or editing a variation never resizes the game."""

    def __init__(self, parent, app):
        super().__init__(parent)
        self.app = app
        self.columnconfigure(0, weight=1)
        self.title = tk.StringVar(self, value="Melee Training Lab")
        self.subtitle = tk.StringVar(self, value="Select a situation from the library.")
        self.names = ttk.Frame(self)
        self.names.grid(row=0, column=0, sticky="ew")
        ttk.Label(self.names, textvariable=self.title, style="Title.TLabel").grid(row=0, column=0, sticky="w")
        ttk.Label(self.names, textvariable=self.subtitle, style="Dim.TLabel").grid(row=1, column=0, sticky="w")

        self.version_ids = []
        self.bar = ttk.Frame(self)
        self.bar.columnconfigure(1, weight=1)
        # The first edit reveals the picker and its longer status label.
        # Reserve the natural width of both before either is shown.
        self.label = ttk.Label(self.bar, text="Unsaved · From")
        self.picker = ttk.Combobox(self.bar, state="readonly", width=19)
        self.bar.columnconfigure(0, minsize=self.label.winfo_reqwidth() + 5)
        self.bar.columnconfigure(1, minsize=self.picker.winfo_reqwidth() * 2 // 3)
        self.label.configure(text="Variation")
        self.label.grid(row=0, column=0, sticky="e", padx=(0, 5))
        self.picker.grid(row=0, column=1, sticky="ew")
        self.picker.bind("<<ComboboxSelected>>", self.choose)
        self.picker.bind("<F2>", lambda _: app.rename_open_situation())
        self.pair_button = ttk.Button(self.bar, text="Pair recordings…", command=app.show_recordings)
        self.pair_button.grid(row=0, column=2, padx=(4, 0))
        self.manage_button = ttk.Menubutton(self.bar, text="Manage", width=0)
        self.manage_button.grid(row=0, column=3, padx=(4, 0))
        self.manage_menu = tk.Menu(self.manage_button, tearoff=False, postcommand=self.fill_menu)
        self.manage_button.configure(menu=self.manage_menu)
        self.bar.rowconfigure(0, minsize=max(w.winfo_reqheight() for w in (
            self.picker, self.pair_button, self.manage_button)))
        self.bind("<Configure>", lambda _: self.fit())

    def fit(self):
        """Put the variations beside the name when both fit, otherwise on their own row."""
        if not self.version_ids:
            return
        wanted = (self.bar.columnconfigure(0, "minsize") + self.picker.winfo_reqwidth()
                  + self.pair_button.winfo_reqwidth() + self.manage_button.winfo_reqwidth() + 8)
        beside = self.winfo_width() >= self.names.winfo_reqwidth() + wanted + 18
        self.columnconfigure(1, minsize=wanted + 12 if beside else 0)
        self.bar.grid(row=0 if beside else 1, column=int(beside), sticky="ew",
                      padx=(12 if beside else 0, 0), pady=(0 if beside else 3, 0))

    def choose(self, _event=None):
        index = self.picker.current()
        if 0 <= index < len(self.version_ids):
            self.app.choose_version(self.version_ids[index])

    def fill_menu(self):
        app, menu, item = self.app, self.manage_menu, self.app.selected
        kind = item.get("kind")
        busy = bool(app.transition or app.pending_selection or app.form)
        menu.delete(0, "end")

        def add(label, command, enabled=True):
            menu.add_command(label=label, command=command, state="normal" if enabled and not busy else "disabled")

        add(rename_label(item), app.rename_open_situation)
        add("Copy to a new situation…", app.practice.copy_situation, app.practice.ready)
        if kind in DELETE_LABELS:
            menu.add_separator()
            add(DELETE_LABELS[kind], app.delete)

    def display(self, row, root, family):
        self.title.set(situation_name(root) if root else "Melee Training Lab")
        self.subtitle.set(describe_match(root) or "Select a situation from the library.")
        self.display_versions(row, family)

    def display_versions(self, row, family):
        variation = row.get("kind") == "version"
        self.version_ids = [v["id"] for v in family]
        if not family:
            self.bar.grid_remove()
            self.columnconfigure(1, minsize=0)
            return
        engine = self.app.state.get("engine") or {}
        dirty = row.get("id") == engine.get("situation_id") and engine.get("modified_attempt")
        label = ("Unsaved · In" if variation else "Unsaved · From") if dirty else "Variation"
        if self.label.cget("text") != label:
            self.label.configure(text=label)
        for widget in (self.label, self.picker):
            if len(family) > 1 or variation or dirty:
                widget.grid()
            else:
                widget.grid_remove()
        enable(self.pair_button, len(family) > 1 or row.get("path") or row.get("asset"))
        names = version_names(family)
        if tuple(self.picker["values"]) != tuple(names):
            self.picker.configure(values=names)
        if row.get("id") in self.version_ids:
            self.picker.current(self.version_ids.index(row["id"]))
        self.fit()


# Bookmarks come from the replay, so they can only be hidden. Drills are built in.
DELETE_LABELS = {"version": "Delete variation…", "custom": "Delete situation…", "replay": "Remove replay…"}


def rename_label(row):
    if row.get("kind") == "version":
        return "Rename variation…"
    return "Edit title…" if row.get("title") else "Add title…"


def version_names(family):
    """Indent responses below the recording they came from and number repeated names."""
    names = []
    for version in family:
        label = "Original" if version["id"] == version["root_id"] else version["title"]
        if version["depth"] > 1:
            label = "  " * (version["depth"] - 1) + "↳ " + label
        name, suffix = label, 1
        while name in names:
            suffix += 1
            name = f"{label} ({suffix})"
        names.append(name)
    return names


def describe_match(row):
    """Matchup, stage and players, leaving out whatever the title already says."""
    players = " vs. ".join(replay_player_names(row))
    fighters = matchup(row)
    parts = (fighters if fighters != situation_name(row) else "", row.get("stage"), players)
    if not row.get("title"):
        parts += (row.get("file_name"), (row.get("date") or "")[:10] if row.get("kind") == "bookmark" else "")
    return "  ·  ".join(part for part in parts if part)
