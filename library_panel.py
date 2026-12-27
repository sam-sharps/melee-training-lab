"""The situation library: search, filters, folders and the list of rows."""

from collections import defaultdict
import re
import tkinter as tk
from tkinter import ttk

from dialogs import NameDialog
from library_labels import fit_row_pair, library_labels, situation_name
from library_list import LibraryList
from match_header import DELETE_LABELS, rename_label
from ui_theme import list_fonts

KINDS = {
    "All situations": "",
    "Titled": "titled",
    "Untitled": "untitled",
    "Has variations": "family",
    "Match bookmarks": "bookmark",
    "Opened replays": "replay",
    "My situations": "custom",
    "Saved variations": "version",
    "Training drills": "drill",
    "Hidden": "hidden",
}
ALL_FOLDERS = ""
SEARCHED = ("title", "player", "opponent", "player_name", "opponent_name", "connect_code", "opponent_code",
            "notes", "opponent_character", "stage", "date", "kind", "path", "file_name")
LISTED = ("title", "folder_id", "hidden", "parent_id", "root_id", "kind", "stage", "date", "notes",
          "player_name", "opponent_name", "connect_code", "opponent_code", "player", "opponent")


class LibraryPanel(ttk.Frame):
    """Show the library. The app owns its rows and what happens when one is chosen."""

    def __init__(self, parent, app, *, kind="All situations", folder=ALL_FOLDERS):
        super().__init__(parent, style="Card.TFrame")
        self.app = app
        self.items = {}
        self.catalog_key = self.drawn_filters = None
        self.folder_id = folder
        self.folder_names = {}
        self.folder_ids = [ALL_FOLDERS, None]
        self.font, self.heading_font = list_fonts(self)
        self.name_width = 230
        self.columnconfigure(0, weight=1)
        self.rowconfigure(3, weight=1)
        self.build_heading()
        self.build_filters(kind if kind in KINDS else "All situations")
        self.build_list()
        self.build_footer()

    def build_heading(self):
        heading = ttk.Frame(self, style="Card.TFrame")
        heading.grid(row=0, column=0, sticky="ew", pady=(0, 9))
        heading.columnconfigure(0, weight=1)
        title = ttk.Label(heading, text="Library", style="Library.TLabel")
        title.grid(row=0, column=0, sticky="w")
        opener = ttk.Button(heading, text="Open replay…", command=self.app.open_replay)
        opener.grid(row=0, column=1, sticky="e")

        def fit_heading(event):
            narrow = title.winfo_reqwidth() + opener.winfo_reqwidth() + 5 > event.width
            opener.grid(row=int(narrow), column=0 if narrow else 1, sticky="w" if narrow else "e")

        heading.bind("<Configure>", fit_heading)

    def build_filters(self, kind):
        search_row = ttk.Frame(self, style="Card.TFrame")
        search_row.grid(row=1, column=0, sticky="ew", pady=(0, 6))
        ttk.Label(search_row, text="Find", style="Card.TLabel").pack(side="left", padx=(0, 7))
        self.search = tk.StringVar(self)
        self.search_entry = ttk.Entry(search_row, textvariable=self.search, width=18)
        self.search_entry.pack(side="left", fill="x", expand=True)
        self.search_entry.bind("<Down>", self.focus_results)
        self.search.trace_add("write", lambda *_: self.draw())
        filters = ttk.Frame(self, style="Card.TFrame")
        filters.grid(row=2, column=0, sticky="ew", pady=(0, 8))
        filters.columnconfigure((0, 1), weight=1, uniform="filters")
        self.kind = tk.StringVar(self, value=kind)
        self.kind_picker = ttk.Combobox(filters, textvariable=self.kind, values=list(KINDS), state="readonly", width=10)
        self.kind_picker.grid(row=0, column=0, sticky="ew", padx=(0, 3))
        self.kind_picker.bind("<<ComboboxSelected>>", lambda _: self.draw())
        self.folder_picker = ttk.Combobox(filters, state="readonly", width=10, values=("All folders", "Unfiled"),
                                          postcommand=self.update_folder_picker)
        self.folder_picker.grid(row=0, column=1, sticky="ew", padx=(3, 0))
        self.folder_picker.current(0)
        self.folder_picker.bind("<<ComboboxSelected>>", self.choose_folder)
        for widget in (self.search_entry, self.kind_picker, self.folder_picker):
            widget.bind("<Escape>", self.clear_filters)

    def build_list(self):
        frame = ttk.Frame(self, style="Card.TFrame")
        frame.grid(row=3, column=0, sticky="nsew")
        frame.rowconfigure(0, weight=1)
        frame.columnconfigure(0, weight=1)
        rows = self.rows = LibraryList(frame, font=self.font, heading_font=self.heading_font)
        rows.grid(row=0, column=0, sticky="nsew")
        bar = ttk.Scrollbar(frame, orient="vertical", command=rows.yview)
        rows.configure(yscrollcommand=bar.set)
        bar.grid(row=0, column=1, sticky="ns")
        self.empty = ttk.Frame(frame, style="Card.TFrame", padding=8)
        self.empty_text = tk.StringVar(self, value="No matching situations")
        ttk.Label(self.empty, textvariable=self.empty_text, style="Card.TLabel").pack()
        ttk.Button(self.empty, text="Show all situations", command=self.clear_filters).pack(pady=(7, 0))
        rows.bind("<Configure>", self.fit_names, add="+")
        rows.bind("<Escape>", self.clear_filters)
        rows.bind("<<TreeviewSelect>>", self.choose)
        rows.bind("<Double-1>", self.play_row)
        rows.bind("<F2>", lambda _: self.rename(self.picked()))
        context = ["<Button-3>", "<Shift-F10>", "<Menu>"]
        if self.tk.call("tk", "windowingsystem") == "aqua":
            context += ["<Button-2>", "<Control-Button-1>"]
        for event in context:
            rows.bind(event, self.show_context_menu)

    def build_footer(self):
        self.count = tk.StringVar(self)
        footer = ttk.Frame(self, style="Card.TFrame")
        footer.grid(row=4, column=0, sticky="ew", pady=(6, 2))
        footer.columnconfigure(0, weight=1)
        ttk.Label(footer, textvariable=self.count, style="CardDim.TLabel").grid(row=0, column=0, sticky="w")
        self.organize_button = ttk.Menubutton(footer, text="Organize", width=0)
        self.organize_button.grid(row=0, column=1, sticky="e")
        self.organize_menu = tk.Menu(self.organize_button, tearoff=False,
                                     postcommand=lambda: self.fill_menu(self.organize_menu, self.picked()))
        self.organize_button.configure(menu=self.organize_menu)
        self.context_menu = tk.Menu(self.rows, tearoff=False)
        self.scan_text = tk.StringVar(self)
        self.scan_label = ttk.Label(self, textvariable=self.scan_text, style="CardDim.TLabel", wraplength=230)
        self.scan_label.grid(row=5, column=0, sticky="w", pady=(6, 0))
        self.scan_label.grid_remove()
        self.repair_folders = ttk.Button(self, text="Locate missing replay folder…", command=self.app.source)
        self.repair_folders.grid(row=6, column=0, sticky="w", pady=(6, 0))
        self.repair_folders.grid_remove()

    # Contents

    def display(self, items, folders, scan):
        self.items = items
        self.display_scan(scan)
        key = tuple((identity, *(row.get(k) for k in LISTED)) for identity, row in items.items())
        if key != self.catalog_key or folders != self.folder_names:
            self.catalog_key, self.folder_names = key, folders
            self.update_folder_picker()
            self.draw()

    def display_scan(self, scan):
        missing = scan.get("missing_folders", [])
        message = scan.get("message", "") if scan.get("running") or scan.get("errors", 0) > len(missing) else ""
        if self.scan_text.get() != message:
            self.scan_text.set(message)
            self.scan_label.grid() if message else self.scan_label.grid_remove()
        if missing:
            self.repair_folders.configure(text="Locate missing replay folder…" if len(missing) == 1
                                          else f"Locate {len(missing)} missing replay folders…")
            self.repair_folders.grid()
        else:
            self.repair_folders.grid_remove()

    def families(self):
        """Every saved variation, grouped by the situation it belongs to."""
        families = defaultdict(list)
        for row in self.items.values():
            if row.get("kind") != "version":
                continue
            root = row.get("root_id")
            if root not in self.items:
                root, seen = row.get("parent_id"), {row["id"]}
                while root in self.items and self.items[root].get("kind") == "version" and root not in seen:
                    seen.add(root)
                    root = self.items[root].get("parent_id")
            if root in self.items:
                families[root].append(row)
        return families

    def visible_rows(self, labels):
        needle, kind = self.needle, KINDS[self.kind.get()]
        terms = re.findall(r"\bmark \d+\b|\S+", " ".join(needle.split()))
        families = self.families()

        def matches(row):
            folder = self.folder_names.get(row["folder_id"], "") if row.get("folder_id") else ""
            text = " ".join((labels[row["id"]], folder, *(str(row.get(k, "")) for k in SEARCHED))).casefold()
            return all(re.search(r"\b" + re.escape(term) + r"\b", text) if term.startswith("mark ") else term in text
                       for term in terms)

        def family_matches(row):
            return matches(row) or any(matches(child) for child in families.get(row["id"], ()))

        def visible(row):
            if self.folder_id != ALL_FOLDERS and row.get("folder_id") != self.folder_id:
                return False
            nested = row.get("parent_id") in self.items
            if kind == "hidden":
                return bool(row.get("hidden")) and not nested and family_matches(row)
            if row.get("hidden"):
                return False
            if kind == "family":
                return row["id"] in families and family_matches(row)
            if kind in ("titled", "untitled"):
                # Drills come with their names, so they aren't among the situations someone titled.
                return (row.get("kind") not in ("version", "drill") and bool(row.get("title")) == (kind == "titled")
                        and family_matches(row))
            if kind:
                return row.get("kind") == kind and matches(row)
            # Without a search, a situation stands in for its variations.
            return matches(row) if needle else row.get("kind") != "version" or not nested

        return [row for row in self.items.values() if visible(row)]

    @property
    def needle(self):
        return self.search.get().casefold().strip()

    def draw(self):
        needle, kind = self.needle, KINDS[self.kind.get()]
        labels = library_labels(self.items.values(), self.format_names)
        items = self.visible_rows(labels)
        rows = self.rows
        anchor = rows.view_anchor()
        if children := rows.get_children():
            rows.delete(*children)
        for item in items:
            rows.insert("", "end", iid=item["id"], values=(self.filed_label(item, labels[item["id"]]),),
                        tags=("titled",) if item.get("title") else ())
        filters = kind, needle, self.folder_id
        if items or filters == ("", "", ALL_FOLDERS):
            self.empty.grid_remove()
        else:
            self.empty_text.set(
                "No matching situations" if needle else "No situations with variations" if kind == "family"
                else f"No {kind} situations" if kind in ("titled", "untitled")
                else "No hidden bookmarks" if kind == "hidden"
                else "No situations in this folder" if self.folder_id != ALL_FOLDERS and not kind
                else "No matching situations")
            self.empty.grid(row=0, column=0)
            self.empty.tkraise()
        selected = self.visible_ancestor(self.app.current_id())
        if selected and rows.exists(selected):
            rows.selection_set(selected)
        if filters == self.drawn_filters:
            rows.restore_view(anchor)
        else:
            rows.yview_moveto(0)
            if selected and rows.exists(selected):
                rows.see(selected)
        self.drawn_filters = filters
        noun = "result" if needle else {"bookmark": "bookmark", "hidden": "hidden bookmark", "drill": "drill",
                                       "replay": "replay"}.get(kind, "situation")
        self.count.set(f"{len(items):,} {noun}{'' if len(items) == 1 else 's'}")

    def format_names(self, names):
        return fit_row_pair(names, self.name_width, self.font.measure, " vs. ")

    def fit_names(self, event):
        width = max(1, event.width - 20)
        if width != self.name_width:
            self.name_width = width
            labels = library_labels(self.items.values(), self.format_names)
            for identity in self.rows.get_children():
                if identity in labels:
                    self.rows.set(identity, "situation", self.filed_label(self.items[identity], labels[identity]))

    def filed_label(self, row, label):
        folder = self.folder_names.get(row.get("folder_id"))
        if self.folder_id != ALL_FOLDERS or not folder:
            return label
        # The library has three lines. Share the mark/date or title line
        # when present, keeping the names and matchup on their own lines.
        lines = label.split("\n")
        if len(lines) < 3:
            lines.append("")
        index = 0 if lines[2] and row.get("title") else 2
        separator = "  [" if lines[index] else "["
        measure = (self.heading_font if index == 0 else self.font).measure
        lines[index] = fit_row_pair((lines[index], folder), self.name_width - measure("]"), measure, separator) + "]"
        return "\n".join(lines)

    # Selection

    def visible_ancestor(self, identity):
        """The row that stands for a situation: a variation's nearest listed relative."""
        item = self.items.get(identity, {})
        while item.get("kind") == "version" and not self.lists_variation(item):
            parent = self.items.get(item.get("parent_id"))
            if not parent:
                break
            item = parent
        return item.get("id", identity)

    def lists_variation(self, item):
        kind = self.kind.get()
        separate = kind == "Saved variations" or (self.needle and kind != "Has variations")
        return bool(separate and self.rows.exists(item["id"]))

    def show_selected(self, identity):
        row = self.visible_ancestor(identity)
        if row and self.rows.exists(row):
            self.rows.selection_set(row)
            self.rows.see(row)
        elif selection := self.rows.selection():
            self.rows.selection_remove(*selection)

    def picked(self):
        selection = self.rows.selection()
        return self.items.get(selection[0]) if selection else None

    def choose(self, _event=None):
        if (row := self.picked()) and row["id"] != self.visible_ancestor(self.app.current_id()):
            self.app.choose_situation(row["id"])

    def play_row(self, event):
        if self.rows.identify_row(event.y) in self.rows.selection():
            self.app.toggle_playback()
        return "break"

    def focus_results(self, _event=None):
        if results := self.rows.get_children():
            first = (self.rows.selection() or results)[0]
            self.rows.focus_set()
            self.rows.selection_set(first)
            self.rows.see(first)
            self.choose()
        return "break"

    # Filters and folders

    def clear_filters(self, _event=None):
        self.show_everything()
        self.search_entry.focus_set()
        return "break"

    def show_everything(self):
        self.kind.set("All situations")
        self.folder_id = ALL_FOLDERS
        self.folder_picker.current(0)
        if self.search.get():
            self.search.set("")
        else:
            self.draw()

    def update_folder_picker(self):
        self.folder_ids = [ALL_FOLDERS, None, *self.folder_names]
        if self.folder_id not in self.folder_ids:
            self.folder_id = ALL_FOLDERS
        names = [f"Folder “{name}”" if name.casefold() in {"all folders", "unfiled"} else name
                 for name in self.folder_names.values()]
        if self.folder_id == ALL_FOLDERS:
            assigned = (self.picked() or {}).get("folder_id")
            if assigned in self.folder_names:
                index = self.folder_ids.index(assigned) - 2
                names[index] = "✓ " + names[index]
        self.folder_picker.configure(values=("All folders", "Unfiled", *names))
        self.folder_picker.current(self.folder_ids.index(self.folder_id))

    def choose_folder(self, _event=None):
        index = self.folder_picker.current()
        if 0 <= index < len(self.folder_ids):
            self.show_folder(self.folder_ids[index])

    def show_folder(self, identity):
        self.folder_id = identity
        self.update_folder_picker()
        self.draw()

    # Row and folder actions

    def fill_menu(self, menu, item):
        app = self.app
        menu.delete(0, "end")
        for child in menu.winfo_children():
            child.destroy()
        if item:
            menu.add_command(label=rename_label(item),
                             accelerator="F2", command=lambda: self.rename(item))
            if item.get("path") or item.get("asset"):
                menu.add_command(label="Share situation…", command=lambda: app.share_situation(item))
            if item["kind"] == "bookmark" or item.get("hidden"):
                hide = not item.get("hidden")
                menu.add_command(label="Hide bookmark" if hide else "Restore bookmark",
                                 command=lambda: app.send("set_bookmark_hidden", id=item["id"], hidden=hide))
            if self.folder_names:
                move = tk.Menu(menu, tearoff=False)
                for identity, name in (*self.folder_names.items(), (None, "Unfiled")):
                    if identity is None:
                        move.add_separator()
                    move.add_command(
                        label=name, state="disabled" if identity == item.get("folder_id") else "normal",
                        command=lambda i=identity: app.send("move_situation", id=item["id"], folder_id=i))
                menu.add_cascade(label="Move to folder", menu=move)
            if item["kind"] in DELETE_LABELS:
                menu.add_command(label=DELETE_LABELS[item["kind"]], command=lambda: app.delete(item))
            menu.add_separator()
        menu.add_command(label="New folder…", command=lambda: self.new_folder(item))
        if (folder := self.folder_id) in self.folder_names:
            menu.add_command(label="Rename folder…", command=lambda: self.rename_folder(folder))
            menu.add_command(label="Delete folder…", command=lambda: self.delete_folder(folder))

    def show_context_menu(self, event):
        if event.type == tk.EventType.ButtonPress:
            item = self.items.get(self.rows.identify_row(event.y))
            x, y = event.x_root, event.y_root
        else:
            item = self.picked()
            bounds = self.rows.bbox(item["id"]) if item else ()
            x = self.rows.winfo_rootx() + 12
            y = self.rows.winfo_rooty() + (bounds[1] + bounds[3] if bounds else 12)
        self.fill_menu(self.context_menu, item)
        self.context_menu.tk_popup(x, y)
        return "break"

    def rename(self, item):
        if item:
            variation = item["kind"] == "version"
            NameDialog(self.app, "Rename variation" if variation else "Situation title", "Save",
                       lambda name: self.app.send("rename_situation", id=item["id"], title=name),
                       label="Name" if variation else "Title", initial=item.get("title", ""), optional=not variation)
        return "break"

    def new_folder(self, item):
        family = self.items.get(item.get("root_id"), item) if item else None

        def create(name):
            self.app.send("create_folder", name=name, situation_id=item["id"] if item and box.move.get() else None)

        box = NameDialog(self.app, "New folder", "Create folder", create, other_names=self.folder_names.values(),
                         move_title=situation_name(family) if family else None)

    def rename_folder(self, identity):
        NameDialog(self.app, "Rename folder", "Rename",
                   lambda name: self.app.send("rename_folder", id=identity, name=name),
                   initial=self.folder_names[identity],
                   other_names=(v for k, v in self.folder_names.items() if k != identity))

    def delete_folder(self, identity):
        self.app.confirm("Delete folder", f"Delete “{self.folder_names[identity]}”? "
                         "Its situations stay in the library under Unfiled.", "Delete folder",
                         lambda: self.app.send("delete_folder", id=identity))
