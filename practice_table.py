"""Compact read-only comparisons for the scrollable practice sidebar."""

import tkinter as tk


class PracticeTable(tk.Frame):
    _pad = 4

    def __init__(self, parent):
        super().__init__(parent, background="#ffffff")
        for column in range(3):
            self.columnconfigure(column, weight=1, uniform="field")
        self._cells = []
        self._values = ()
        self._wrap = 0
        self._heights = {}
        self.bind("<Configure>", self._resize)

    def _resize(self, event):
        if event.widget is not self:
            return
        wrap = event.width // 3 - 2 * self._pad
        if wrap > 0 and wrap != self._wrap:
            self._wrap = wrap
            self._heights.clear()
            for i, row in enumerate(self._cells):
                for label in row:
                    label.configure(wraplength=wrap)
                self._fit(i, row)

    def _fit(self, i, labels):
        # Keep the rows below a long action still when a short action replaces it.
        if self._wrap:
            height = max(label.winfo_reqheight() for label in labels)
            if height > self._heights.get(i, 0):
                self.rowconfigure(i, minsize=height)
                self._heights[i] = height

    def _label(self, row, column, text):
        background = "#ffffff" if row % 2 else "#f4f6f6"
        foreground = "#16283b" if column else "#495e6e"
        label = tk.Label(
            self, text=text, anchor="w", justify="left", borderwidth=0, highlightthickness=0,
            width=1, wraplength=self._wrap, padx=self._pad, pady=3,
            font=("Segoe UI", 9, "normal" if row else "bold"),
            bg=background if row else "#e0f2ef", fg=foreground if row else "#006f69",
        )
        # Rows can appear after the surrounding page has bound its wheel handler.
        label.bindtags((str(label), str(self), *label.bindtags()[1:]))
        label.grid(row=row, column=column, sticky="nsew")
        return label

    def set_rows(self, headers, rows):
        """Refresh only changed cells. The game's frame counter can update at 60 Hz."""
        values = (tuple(headers), *(tuple(row) for row in rows))
        if values == self._values:
            return
        if any(len(row) != 3 for row in values):
            raise ValueError("PracticeTable needs three columns")
        if len(values) != len(self._cells):
            self._heights.clear()
        while len(self._cells) > len(values):
            self.rowconfigure(len(self._cells) - 1, minsize=0)
            for label in self._cells.pop():
                label.destroy()
        for i, row in enumerate(values):
            changed = []
            if i == len(self._cells):
                self._cells.append([self._label(i, j, value) for j, value in enumerate(row)])
            elif row != self._values[i]:
                for j, value in enumerate(row):
                    if value != self._values[i][j]:
                        label = self._cells[i][j]
                        label.configure(text=value)
                        changed.append(label)
            if i not in self._heights:
                self._fit(i, self._cells[i])
            elif changed:
                self._fit(i, changed)
        self._values = values
