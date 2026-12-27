"""The title and notes of the open situation, saved while the player types."""

import tkinter as tk
from tkinter import ttk

from ui_theme import FONT, text_colors


class SavedField:
    """Hold edits to one value per situation until the library confirms them.

    A save can be acknowledged while a newer selection hides its snapshot, so a
    draft stays until that row's own saved value catches up.
    """

    def __init__(self, root, status, *, delay, submit):
        self.root, self.status, self.delay, self.submit = root, status, delay, submit
        self.identity = self.timer = None
        self.baseline = ""
        self.queued, self.drafts = {}, {}

    # The widget. Subclasses read and replace its text.

    def text(self):
        raise NotImplementedError

    def show(self, text):
        raise NotImplementedError

    def valid(self, value, leaving):
        return True

    def edited(self):
        if self.identity is None:
            return
        self.cancel_timer()
        self.status.set("Editing…")
        self.timer = self.root.after(self.delay, self.save)

    def cancel_timer(self):
        if self.timer is not None:
            self.root.after_cancel(self.timer)
            self.timer = None

    def save(self, leaving=False):
        self.cancel_timer()
        identity, value = self.identity, self.text()
        if identity is None or not self.valid(value, leaving):
            return
        if value != self.latest():
            self.queued[identity] = self.drafts[identity] = value
            self.status.set("Saving…")
            self.submit(identity, value)
        elif identity not in self.queued:
            self.status.set("")

    def latest(self):
        return self.queued.get(self.identity, self.baseline)

    def display(self, identity, saved):
        if identity not in self.queued and self.drafts.get(identity) == saved:
            del self.drafts[identity]
        if identity == self.identity:
            if (saved == self.baseline or identity in self.queued or self.timer is not None
                    or self.text() != self.baseline):
                return
        else:
            self.save(leaving=True)
        self.identity, self.baseline = identity, saved
        self.show(self.drafts.get(identity, saved))
        self.status.set("Saving…" if identity in self.queued else "")

    def saved(self, identity, value, error):
        """The session finished one save. Ignore it if a newer one is already queued."""
        if self.queued.get(identity) != value:
            return
        del self.queued[identity]
        if identity == self.identity:
            if not error:
                self.baseline = value
            if self.text() == value:
                self.status.set("Could not save" if error else "Saved")

    def forget(self, identity):
        self.drafts.pop(identity, None)


class TitleField(SavedField):
    def __init__(self, parent, font, submit):
        super().__init__(parent, tk.StringVar(parent), delay=550, submit=submit)
        self.required = False
        self.caption = tk.StringVar(parent, value="Situation title")
        self.value = tk.StringVar(parent)
        ttk.Label(parent, textvariable=self.caption, style="Card.TLabel").grid(row=0, column=0, sticky="w")
        ttk.Label(parent, textvariable=self.status, style="CardDim.TLabel").grid(row=0, column=1, sticky="e")
        self.widget = ttk.Entry(parent, textvariable=self.value, font=font, width=1, state="disabled")
        self.widget.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(3, 0))
        self.filling = False
        self.value.trace_add("write", lambda *_: None if self.filling else self.edited())
        self.widget.bind("<FocusOut>", lambda _: self.save(leaving=True))
        self.widget.bind("<Escape>", self.revert)

    def text(self):
        return self.value.get().strip()

    def show(self, text):
        self.filling = True
        self.value.set(text)
        self.filling = False
        self.widget.configure(state="normal" if self.identity else "disabled")
        self.widget.xview_moveto(0)

    def valid(self, value, leaving):
        missing = self.required and not value
        if missing and leaving:
            self.revert()
        elif missing:
            # Leave the field empty while the player is typing a replacement.
            self.status.set("Enter a title")
        elif leaving and self.value.get() != value:
            self.show(value)
        return not missing

    def revert(self, _event=None):
        self.cancel_timer()
        self.show(self.latest())
        self.status.set("Saving…" if self.identity in self.queued else "")
        return "break"


class NotesField(SavedField):
    def __init__(self, parent, submit):
        super().__init__(parent, tk.StringVar(parent), delay=450, submit=submit)
        ttk.Label(parent, text="Notes", style="Card.TLabel").grid(row=2, column=0, sticky="w", pady=(6, 3))
        ttk.Label(parent, textvariable=self.status, style="CardDim.TLabel").grid(row=2, column=1, sticky="e")
        self.widget = tk.Text(parent, height=3, width=1, wrap="word", undo=True, font=FONT, padx=9, pady=6,
                              **text_colors())
        self.widget.grid(row=3, column=0, columnspan=2, sticky="ew")
        self.widget.configure(state="disabled")
        self.widget.bind("<<Modified>>", self.modified)
        self.widget.bind("<FocusOut>", lambda _: self.save())
        self.widget.bind("<Tab>", self.next_focus)

    def text(self):
        return self.widget.get("1.0", "end-1c")

    def show(self, text):
        self.widget.configure(state="normal")
        self.widget.delete("1.0", "end")
        self.widget.insert("1.0", text)
        self.widget.edit_reset()
        self.widget.edit_modified(False)
        self.widget.configure(state="normal" if self.identity else "disabled")

    def modified(self, _event=None):
        if self.widget.edit_modified():
            self.widget.edit_modified(False)
            self.edited()

    def next_focus(self, event):
        event.widget.tk_focusNext().focus_set()
        return "break"


class DetailsEditor(ttk.Frame):
    def __init__(self, parent, heading_font, send):
        super().__init__(parent, style="Card.TFrame")
        self.columnconfigure(0, weight=1)
        self.title = TitleField(self, heading_font, lambda identity, text: send(
            "rename_situation", id=identity, title=text, inline=True))
        self.notes = NotesField(self, lambda identity, text: send("notes", id=identity, text=text))
        self.title.widget.bind("<Return>", self.save)
        save_keys = ["<Control-s>"]
        if self.tk.call("tk", "windowingsystem") == "aqua":
            save_keys.append("<Command-s>")
        for key in save_keys:
            for field in (self.title, self.notes):
                field.widget.bind(key, self.save)

    def display(self, row, notes):
        identity = row.get("id")
        self.title.display(identity, row.get("title", ""))
        self.title.required = row.get("kind") == "version"
        self.title.caption.set("Variation title" if self.title.required else "Situation title")
        self.notes.display(identity, notes)

    def save(self, _event=None):
        """Submit anything still being typed."""
        self.title.save(leaving=True)
        self.notes.save()
        return "break"

    def edit_title(self):
        self.title.widget.focus_set()
        self.title.widget.selection_range(0, "end")

    def saved(self, action, params, error):
        if action == "rename_situation" and params.get("inline"):
            self.title.saved(params["id"], params["title"], error)
        elif action == "notes":
            self.notes.saved(params["id"], params["text"], error)

    def forget(self, identity):
        self.title.forget(identity)
        self.notes.forget(identity)
