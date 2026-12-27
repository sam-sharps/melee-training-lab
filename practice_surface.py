"""The canvas that hosts the native game window."""

import threading
import time
import tkinter as tk

from embedded_game import NativeViewport
from ui_theme import WHITE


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
