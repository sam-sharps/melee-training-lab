"""Colors, ttk styles and the small widgets shared by every panel."""

import math
import tkinter as tk
from tkinter import font as tkfont, ttk

INK = "#16283b"
MUTED = "#495e6e"
PAPER = "#f4f6f6"
WHITE = "#ffffff"
TEAL = "#006f69"
TINT = "#e0f2ef"
AMBER = "#ffbd5d"
LINE = "#d4dddd"
EDGE = "#b7c5c7"
BAR = "#172d3d"
FAINT = "#79888c"

FONT = ("Segoe UI", 10)


def apply_theme(root):
    style = ttk.Style(root)
    themes = style.theme_names()
    windows = "vista" in themes
    if windows:
        style.theme_use("vista")
    elif "clam" in themes:
        style.theme_use("clam")
    root.configure(bg=PAPER)
    style.configure(".", font=FONT, background=PAPER, foreground=INK)
    style.configure("TFrame", background=PAPER)
    style.configure("TLabel", background=PAPER)
    style.configure("Card.TFrame", background=WHITE)
    style.configure("Card.TLabel", background=WHITE)
    style.configure("Dim.TLabel", foreground=MUTED)
    style.configure("CardDim.TLabel", background=WHITE, foreground=MUTED)
    style.configure("Section.TLabel", background=WHITE, foreground=TEAL, font=("Segoe UI", 10, "bold"))
    style.configure("Title.TLabel", font=("Segoe UI", 18, "bold"))
    style.configure("Library.TLabel", background=WHITE, font=("Segoe UI", 16, "bold"))
    style.configure("Status.TLabel", background=BAR, foreground="#f3f6f6", font=("Segoe UI", 9))
    style.configure("Panel.Toolbutton", anchor="center", padding=(4, 5))
    style.map("Panel.Toolbutton", foreground=[("selected", TEAL)], background=[("selected", TINT)])
    style.configure("TButton", padding=(9, 5), background=WHITE, foreground=INK, borderwidth=1)
    style.map("TButton", background=[("active", "#e6eeef")], foreground=[("disabled", FAINT)])
    style.configure("Accent.TButton", background=TEAL, foreground=WHITE, bordercolor=TEAL)
    style.map("Accent.TButton",
              background=[("disabled", PAPER), ("pressed", "#004c47"), ("active", "#005954")],
              bordercolor=[("disabled", LINE)],
              foreground=[("disabled", FAINT), ("!disabled", WHITE)])
    style.configure("Card.TCheckbutton", background=WHITE)
    style.configure("Card.TRadiobutton", background=WHITE)
    style.configure("TCombobox", arrowsize=12, padding=(4, 3))
    style.configure("TEntry", padding=(5, 4))
    style.configure("TSpinbox", padding=(4, 3))
    if windows:
        # Windows draws the themed button background itself.
        style.configure("Accent.TButton", foreground=TEAL, font=("Segoe UI", 10, "bold"))
        style.map("Accent.TButton", foreground=[("disabled", FAINT), ("!disabled", TEAL)])
    elif style.theme_use() == "clam":
        flatten_clam(style)


def flatten_clam(style):
    """Replace clam's raised grey controls with the app's flat white ones."""
    flat = dict(bordercolor=EDGE, lightcolor=WHITE, darkcolor=WHITE)
    for name in ("TButton", "TMenubutton"):
        style.configure(name, background=WHITE, arrowcolor=INK, **flat)
        style.map(name, background=[("disabled", PAPER), ("active", "#e6eeef")],
                  lightcolor=[("disabled", PAPER), ("active", "#e6eeef")],
                  darkcolor=[("disabled", PAPER), ("active", "#e6eeef")],
                  bordercolor=[("disabled", LINE), ("focus", TEAL)],
                  foreground=[("disabled", FAINT)], arrowcolor=[("disabled", EDGE)])
    style.configure("TMenubutton", padding=(9, 5), borderwidth=1, arrowsize=4, arrowpadding=3)
    style.configure("Accent.TButton", lightcolor=TEAL, darkcolor=TEAL)
    style.map("Accent.TButton", **{shade: [("disabled", PAPER), ("pressed", "#004c47"), ("active", "#005954")]
                                   for shade in ("lightcolor", "darkcolor")})
    style.configure("Panel.Toolbutton", background=WHITE, borderwidth=1, bordercolor=WHITE,
                    lightcolor=WHITE, darkcolor=WHITE)
    style.map("Panel.Toolbutton", background=[("selected", TINT), ("active", PAPER)],
              **{shade: [("selected", TINT), ("active", PAPER)] for shade in ("lightcolor", "darkcolor", "bordercolor")})
    for name in ("TEntry", "TSpinbox", "TCombobox"):
        style.configure(name, fieldbackground=WHITE, background=WHITE, arrowcolor=INK, **flat)
        style.map(name, fieldbackground=[("disabled", PAPER)], background=[("disabled", PAPER)],
                  bordercolor=[("disabled", LINE), ("focus", TEAL)], lightcolor=[("focus", WHITE)],
                  foreground=[("disabled", FAINT)], arrowcolor=[("disabled", EDGE)])
    style.map("TCombobox", selectbackground=[("readonly", WHITE)], selectforeground=[("readonly", INK)])
    for name in ("TCheckbutton", "TRadiobutton"):
        style.configure(name, indicatorbackground=WHITE, indicatorforeground=WHITE,
                        upperbordercolor=FAINT, lowerbordercolor=FAINT, indicatormargin=(1, 1, 6, 1))
        style.map(name, indicatorbackground=[("disabled", PAPER), ("selected", TEAL)],
                  upperbordercolor=[("disabled", LINE), ("selected", TEAL)],
                  lowerbordercolor=[("disabled", LINE), ("selected", TEAL)],
                  foreground=[("disabled", FAINT)])
        style.map("Card." + name, background=[("active", WHITE)])
    if tk.TkVersion >= 9:
        # Clam fills a checked box with a cross. The default theme draws a check mark.
        mark = "Check.Checkbutton.indicator"
        if mark not in style.element_names():
            style.element_create(mark, "from", "default", "Checkbutton.indicator")
        style.layout("TCheckbutton", [("Checkbutton.padding", {"sticky": "nswe", "children": [
            (mark, {"side": "left", "sticky": ""}),
            ("Checkbutton.focus", {"side": "left", "sticky": "w", "children": [
                ("Checkbutton.label", {"sticky": "nswe"})]})]})])
        style.configure("TCheckbutton", bordercolor=FAINT)
        style.map("TCheckbutton", bordercolor=[("disabled", LINE), ("selected", TEAL)])
    style.configure("Horizontal.TScale", troughcolor="#dfe6e7", background=TEAL, bordercolor=EDGE, lightcolor=TEAL,
                    darkcolor=TEAL, gripcount=0, gripsize=0, sliderlength=14)
    style.map("Horizontal.TScale", background=[("active", "#005954")])
    for side, sticky in (("Vertical", "ns"), ("Horizontal", "ew")):
        name = side + ".TScrollbar"
        style.layout(name, [(side + ".Scrollbar.trough", {"sticky": sticky, "children": [
            (side + ".Scrollbar.thumb", {"expand": True, "sticky": "nswe"})]})])
        style.configure(name, troughcolor=WHITE, background="#c6d1d2", bordercolor=WHITE, lightcolor="#c6d1d2",
                        darkcolor="#c6d1d2", gripcount=0, gripsize=0, arrowsize=10, relief="flat")
        style.map(name, **{shade: [("disabled", WHITE), ("active", FAINT)]
                           for shade in ("background", "lightcolor", "darkcolor")})


class FlatButton(tk.Label):
    """A button that keeps its own colors. Aqua draws classic Tk buttons gray whatever color they are given."""

    def __init__(self, parent, *, command, **options):
        options = {"relief": "flat", "borderwidth": 1, "highlightthickness": 1, "highlightcolor": TEAL,
                   "highlightbackground": WHITE, "cursor": "hand2", "takefocus": True, **options}
        super().__init__(parent, **options)
        self.command = command
        self.bind("<ButtonRelease-1>", self.release)
        for key in ("<Return>", "<space>"):
            self.bind(key, self.press_key)

    def invoke(self):
        if str(self.cget("state")) != "disabled":
            self.command()

    def release(self, event):
        if 0 <= event.x < self.winfo_width() and 0 <= event.y < self.winfo_height():
            self.invoke()

    def press_key(self, _event):
        self.invoke()
        return "break"


def list_fonts(root):
    """The library's regular font, and the one for titles."""
    font = tkfont.Font(root=root, font=FONT)
    heading = font.copy()
    heading.configure(weight="bold", size=font.cget("size") + 1)
    return font, heading


def text_colors():
    """Classic Tk fields follow the system's dark mode unless every color is explicit."""
    return dict(background=WHITE, foreground=INK, selectbackground="#bfe0dc", selectforeground=INK,
                highlightthickness=1, highlightbackground=EDGE, highlightcolor=TEAL, relief="flat", borderwidth=0)


def bind_panel_scrolling(page, canvas, subtree=None):
    def glide(event):
        # Tk 9 on macOS reports a trackpad separately from a mouse wheel.
        _, distance = canvas.tk.call("tk::PreciseScrollDeltas", event.delta)
        if distance and canvas.yview() != (0.0, 1.0):
            canvas.yview_moveto((canvas.canvasy(0) - distance) / max(1, canvas.bbox("all")[3]))
        return "break"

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
            if tk.TkVersion >= 9:
                widget.bind("<TouchpadScroll>", glide, add="+")
        if widget not in (canvas, page):
            widget.bind("<FocusIn>", reveal, add="+")


class ScrollPane(ttk.Frame):
    """A vertically scrolling page. The scrollbar's space stays reserved so its content never shifts."""

    def __init__(self, parent):
        super().__init__(parent, style="Card.TFrame")
        self.rowconfigure(0, weight=1)
        self.columnconfigure(0, weight=1)
        self.canvas = tk.Canvas(self, background=WHITE, borderwidth=0, highlightthickness=0, width=1, height=1)
        self.canvas.grid(row=0, column=0, sticky="nsew")
        self.bar = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview)
        self.columnconfigure(1, minsize=self.bar.winfo_reqwidth())
        self.canvas.configure(yscrollcommand=self.show_position)
        self.body = None

    def show_position(self, first, last):
        self.bar.set(first, last)
        if float(first) <= 0 and float(last) >= 1:
            self.bar.grid_remove()
        else:
            self.bar.grid(row=0, column=1, sticky="ns")

    def embed(self, body):
        """Scroll this widget. Its parent must be the pane's canvas."""
        self.body = body
        window = self.canvas.create_window(0, 0, anchor="nw", window=body)
        self.canvas.bind("<Configure>", lambda e: self.canvas.itemconfigure(window, width=e.width))
        body.bind("<Configure>", lambda _: self.canvas.configure(scrollregion=self.canvas.bbox("all")), add="+")
        return body

    def bind_scrolling(self, subtree=None):
        bind_panel_scrolling(self.body, self.canvas, subtree)


def section(parent, row, title):
    label = ttk.Label(parent, text=title, style="Section.TLabel")
    label.grid(row=row, column=0, sticky="ew", pady=(11 if row else 2, 4))
    return label


def description(parent, row, text=""):
    label = ttk.Label(parent, text=text, width=1, style="CardDim.TLabel", justify="left")
    label.grid(row=row, column=0, sticky="ew", pady=(0, 5))
    label.bind("<Configure>", lambda e: label.configure(wraplength=max(1, e.width - 4)))
    return label


def reserve_button_text(widget, *labels):
    """Keep a themed button wide enough for every label it can display."""
    font = ttk.Style(widget).lookup(widget.winfo_class(), "font") or "TkDefaultFont"

    def measure(label):
        return widget.tk.getint(widget.tk.call("font", "measure", font, "-displayof", widget, label))

    widget.configure(width=math.ceil(max(map(measure, labels)) / max(1, measure("0"))))


def enable(widget, enabled):
    widget.state(["!disabled" if enabled else "disabled"])
