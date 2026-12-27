"""Forms shown over the game."""

from pathlib import Path
import tkinter as tk
from tkinter import filedialog, ttk

from frame_inputs import BUTTONS
from replay_store import DEFAULT_SEQUENCE
from ui_theme import FONT, text_colors


class Dialog(ttk.Frame):
    """An in-window form. The game behind it waits, and carries on unless the form opened something else."""

    WIDTH = 560

    def __init__(self, desk, title):
        self.desk = desk
        if desk.form is not None:
            desk.form.destroy()
        super().__init__(desk.workspace)
        desk.form = self
        self.held = desk.hold_playback()
        desk.practice.screen.conceal()
        self.grid(row=0, column=0, rowspan=5, sticky="nsew")
        self.tkraise()
        self.card = ttk.Frame(self, style="Card.TFrame", padding=(24, 20))
        self.card.place(relx=.5, rely=.4, anchor="center", width=self.WIDTH)
        self.bind("<Configure>", self.fit_card)
        self.card.columnconfigure(0, weight=1)
        ttk.Label(self.card, text=title, style="Library.TLabel").grid(row=0, column=0, sticky="w")
        self.body = ttk.Frame(self.card, style="Card.TFrame")
        self.body.grid(row=1, column=0, sticky="ew", pady=(14, 0))
        self.body.columnconfigure(1, weight=1)
        self.error = tk.StringVar(self)
        ttk.Label(self.card, style="Card.TLabel", foreground="#9d3522", textvariable=self.error).grid(
            row=2, column=0, sticky="w", pady=(8, 0))
        self.buttons = ttk.Frame(self.card, style="Card.TFrame")
        self.buttons.grid(row=3, column=0, sticky="e", pady=(8, 0))
        self.variables, self.optional = {}, set()
        self.first = self.note_widget = None

    def fit_card(self, event):
        if event.widget is self:
            self.card.place_configure(width=max(1, min(self.WIDTH, event.width - 32)))

    def destroy(self):
        if self.desk.form is self:
            self.desk.form = None
        super().destroy()

    def cancel(self):
        self.destroy()
        self.desk.release_playback(self.held)

    def message(self, text):
        label = ttk.Label(self.body, text=text, style="Card.TLabel", justify="left")
        label.grid(row=self.body.grid_size()[1], column=0, columnspan=2, sticky="ew", pady=(0, 8))
        self.body.bind("<Configure>", lambda e: label.configure(wraplength=max(1, e.width - 4)), add="+")
        return label

    def field(self, key, label, value, choices=None, *, optional=False):
        row = self.body.grid_size()[1]
        ttk.Label(self.body, text=label, style="Card.TLabel").grid(
            row=row, column=0, sticky="w", pady=5, padx=(0, 12))
        var = self.variables[key] = tk.StringVar(self, value=value)
        if optional:
            self.optional.add(key)
        if choices:
            field = ttk.Combobox(self.body, textvariable=var, values=choices, state="readonly", width=31)
        else:
            field = ttk.Entry(self.body, textvariable=var, width=36)
            field.bind("<Return>", lambda _: self.submit())
        field.grid(row=row, column=1, sticky="ew", pady=5)
        self.first = self.first or field
        return field

    def notes(self, value=""):
        row = self.body.grid_size()[1]
        ttk.Label(self.body, text="Notes", style="Card.TLabel").grid(row=row, column=0, sticky="nw", pady=8)
        self.note_widget = tk.Text(self.body, height=4, width=36, wrap="word", font=FONT, padx=7, pady=5,
                                   **text_colors())
        self.note_widget.insert("1.0", value or "")
        self.note_widget.grid(row=row, column=1, sticky="ew", pady=5)

    def finish(self, label, callback):
        self.callback = callback
        self.cancel_button = ttk.Button(self.buttons, text="Cancel", command=self.cancel)
        self.cancel_button.pack(side="left", padx=6)
        self.submit_button = ttk.Button(self.buttons, text=label, command=self.submit, style="Accent.TButton")
        self.submit_button.pack(side="left")
        self.update_idletasks()
        (self.first or self.cancel_button).focus_set()

    def submit(self):
        values = {key: var.get().strip() for key, var in self.variables.items()}
        if not all(value or key in self.optional for key, value in values.items()):
            self.error.set("Fill in every field." if len(values) > 1 else "Enter a name.")
            return
        if self.note_widget is not None:
            values["notes"] = self.note_widget.get("1.0", "end-1c").strip()
        self.callback(values)
        self.cancel()


class BookmarkButtonsDialog(Dialog):
    def __init__(self, desk):
        super().__init__(desk, "Bookmark buttons")
        sequence = desk.state.get("settings", {}).get("bookmark_sequence", DEFAULT_SEQUENCE)
        labels = {name: f"D-pad {name}" if name in ("Up", "Down", "Left", "Right") else name
                  for name in BUTTONS}
        buttons = [labels[name] for name in ("Down", "Left", "Right", "Up", "A", "B", "X", "Y", "Z", "L", "R", "Start")]
        self.message("Press these in order within one second during a match. The final press marks the situation.")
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
            desk.send("scan", bookmark_sequence=selected)

        self.finish("Save and scan", save)


class ReplayFoldersDialog(Dialog):
    WIDTH = 680

    def __init__(self, desk):
        super().__init__(desk, "Replay folders")
        settings = desk.state.get("settings", {})
        paths = [p for p in [settings.get("replay_dir"), *settings.get("replay_dirs", [])] if p]
        self.folders = [(p, p) for p in paths]  # Original and chosen location, in search order.
        self.missing = set(desk.state.get("scan", {}).get("missing_folders", []))

        group = ttk.Frame(self.body, style="Card.TFrame")
        group.grid(row=0, column=0, columnspan=2, sticky="ew")
        group.columnconfigure(0, weight=1)
        self.listbox = tk.Listbox(group, height=5, width=30, exportselection=False, font=FONT, activestyle="none",
                                  **text_colors())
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
        self.desk.send("scan", replay_dir=paths[0] if paths else "", replay_dirs=paths[1:],
                       folder_replacements=replacements)


class NameDialog(Dialog):
    """Name a folder or a library row. New folders can also take the selected situation."""

    def __init__(self, desk, title, button, callback, *, label="Name", initial="", optional=False,
                 other_names=(), move_title=None):
        super().__init__(desk, title)
        self.other_names = {name.casefold() for name in other_names}
        self.move = tk.BooleanVar(self, value=move_title is not None)
        entry = self.field("name", label, initial, optional=optional)
        entry.selection_range(0, "end")
        if move_title is not None:
            short = move_title if len(move_title) <= 32 else move_title[:31] + "…"
            ttk.Checkbutton(self.body, text=f"Move “{short}” into this folder", variable=self.move,
                            style="Card.TCheckbutton").grid(row=1, column=1, sticky="w", pady=5)
        self.finish(button, lambda values: callback(values["name"]))

    def submit(self):
        if self.variables["name"].get().strip().casefold() in self.other_names:
            self.error.set("A folder already has that name.")
        else:
            super().submit()


class ConfirmDialog(Dialog):
    def __init__(self, desk, title, prompt, button, accept):
        super().__init__(desk, title)
        self.message(prompt)
        self.finish(button, lambda _: accept())
