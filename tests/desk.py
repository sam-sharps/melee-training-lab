"""The real desktop window over an empty library, with the session's commands captured instead of run."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

try:
    import _tkinter
    import tkinter as tk
    from trainer_ui import TrainerApp
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None

from session import LabSession


@unittest.skipUnless(tk, "Python/Tk unavailable")
class DeskTestCase(unittest.TestCase):
    SIZE = "825x640"  # The smallest the window allows.

    @classmethod
    def setUpClass(cls):
        # Creating and mapping a native window takes far longer than filling it.
        try:
            cls.window = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(str(exc)) from exc
        cls.addClassCleanup(cls.window.destroy)
        cls.window.withdraw()
        cls.window.attributes("-alpha", 0)

    def setUp(self):
        self.failures = []
        self.window.report_callback_exception = self.callback_failed
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.profile = Path(folder.name)
        self.lab = LabSession(self.profile, scan=False)
        self.addCleanup(self.lab.close)
        self.addCleanup(self.clear_window)
        send = Mock()
        with patch("trainer_ui.SessionWorker.start"), patch.object(TrainerApp, "send", send):
            self.app = TrainerApp(self.window, self.lab)
        self.app.send = send
        self.window.after_cancel(self.app.tick_job)
        self.app.tick_job = None
        self.app.input_overlay.close()
        self.window.minsize(1, 1)
        self.resize(self.SIZE)
        self.window.deiconify()
        self.pump()

    def clear_window(self):
        self.app.player.close()
        self.window.withdraw()
        for job in self.window.tk.splitlist(self.window.tk.call("after", "info")):
            self.window.after_cancel(job)
        for child in self.window.winfo_children():
            child.destroy()

    def callback_failed(self, kind, error, trace):
        self.failures.append(error)

    def tearDown(self):
        if self.failures:
            raise self.failures[0]

    def resize(self, size):
        self.window.geometry(f"{size}+15000+15000")

    def pump(self):
        self.window.update_idletasks()
        # Alternate geometry and native window events. Aqua Tk produces
        # continuous paint events for a transparent test window.
        for _ in range(40):
            idle = self.window.tk.dooneevent(_tkinter.IDLE_EVENTS | _tkinter.DONT_WAIT)
            window = self.window.tk.dooneevent(_tkinter.WINDOW_EVENTS | _tkinter.DONT_WAIT)
            if not (idle or window):
                break

    def sent(self):
        """Every captured command as (action, parameters)."""
        return [(call.args[0], call.kwargs) for call in self.app.send.call_args_list]

    def visible_across(self, widget, parent):
        self.assertTrue(widget.winfo_ismapped(), str(widget))
        x = widget.winfo_rootx() - parent.winfo_rootx()
        self.assertGreaterEqual(x, 0, str(widget))
        self.assertLessEqual(x + widget.winfo_width(), parent.winfo_width(), str(widget))

    @staticmethod
    def labels(menu):
        end = menu.index("end")
        return [] if end is None else [menu.entrycget(i, "label") for i in range(end + 1)
                                       if menu.type(i) != "separator"]


class PracticeTestCase(DeskTestCase):
    """A replay open in the practice pane. `show` draws the next state the engine might publish."""

    def setUp(self):
        super().setUp()
        self.pane, self.tools = self.app.practice, self.app.practice.tools
        self.pane.grid(row=1, column=0, sticky="ew")
        self.row = dict(id="recorded", path="original.slp", marker=900, first_frame=-123, last_frame=3000,
                        kind="bookmark", title="Ledge trap", notes="Watch the jump.")
        self.app.selected = self.row
        self.engine = dict(running=True, ready=True, seeking=False, presentation_ready=True, frame=550,
                           participants=[dict(port=0, character="Captain Falcon"),
                                         dict(port=3, character="Ice Climbers")])
        self.state = dict(settings=dict(port=0, lead_seconds=6, takeover_offset=-3, end_offset=3,
                                        lookback_seconds=30, loop=False), catalog={}, slots=[])
        self.show()

    def show(self, **engine):
        self.app.selected = self.row
        self.app.state = dict(self.state, engine=dict(self.engine, situation=self.row,
                                                      situation_id=self.row["id"], **engine))
        self.pane.display(self.app.state)
        self.pump()

    def open_tool(self, key, page=None):
        self.app.show_panel("tools")
        self.tools.show(key)
        if page:
            self.tools.opponent.show_page(page)
        self.pump()
