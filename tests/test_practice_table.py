import unittest
from unittest.mock import Mock, patch

try:
    import tkinter as tk
    from practice_table import PracticeTable
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None


@unittest.skipUnless(tk, "Python/Tk unavailable")
class PracticeTableTests(unittest.TestCase):
    headers = ("Data", "Captain Falcon · P1", "Ice Climbers · P2")
    rows = (("Action", "LandingFallSpecial (43)", "DamageFlyHi (66)"),
            ("Frame", "5271", "5271"))

    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(str(exc)) from exc
        cls.root.withdraw()
        cls.root.attributes("-alpha", 0)
        cls.root.geometry("360x750+15000+15000")
        cls.root.deiconify()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def setUp(self):
        self.table = PracticeTable(self.root)
        self.addCleanup(self.table.destroy)
        self.table.place(x=0, y=0, width=288)

    def cell(self, row, column):
        return self.table.grid_slaves(row=row, column=column)[0]

    def test_compact_table_wraps_long_actions_and_headings_within_sidebar(self):
        self.table.set_rows(self.headers, self.rows)
        for width in (228, 288, 360, 239):
            with self.subTest(width=width):
                self.table.place_configure(width=width)
                self.root.update()
                self.assertEqual(self.table.winfo_width(), width)
                for i, row in enumerate((self.headers, *self.rows)):
                    for j, text in enumerate(row):
                        cell = self.cell(i, j)
                        self.assertEqual(cell["text"], text)
                        self.assertLessEqual(cell.winfo_x() + cell.winfo_width(), width)
                        self.assertLessEqual(cell.winfo_y() + cell.winfo_height(), self.table.winfo_height())
                        self.assertLessEqual(int(cell["wraplength"]) + 2 * int(cell["padx"]),
                                             cell.winfo_width())
                        self.assertGreaterEqual(cell.winfo_height(), cell.winfo_reqheight())
                        self.assertEqual(cell.winfo_x(), self.cell(0, j).winfo_x())
                if width == 228:
                    self.assertGreater(self.cell(1, 1).winfo_height(), self.cell(2, 1).winfo_height())

    def test_refresh_reuses_labels_and_only_changes_different_values(self):
        self.table.set_rows(self.headers, self.rows)
        self.root.update()
        labels = self.table.winfo_children()
        with patch.object(tk.Label, "configure", autospec=True) as configure:
            self.table.set_rows(list(self.headers), [list(row) for row in self.rows])
            configure.assert_not_called()
            self.table.set_rows(self.headers, (self.rows[0], ("Frame", "5272", "5271")))
            configure.assert_called_once_with(self.cell(2, 1), text="5272")
        self.assertEqual(self.table.winfo_children(), labels)

    def test_changing_action_does_not_move_map_or_rows_below_it(self):
        self.table.place_configure(width=1)
        self.table.set_rows(self.headers, self.rows)
        self.root.update()
        self.table.place_configure(width=228)
        self.root.update()
        short = [("Action", "Wait", "Wait"), self.rows[1]]
        y = self.cell(2, 0).winfo_y()
        self.table.set_rows(self.headers, short)
        self.root.update()
        self.assertEqual(self.cell(2, 0).winfo_y(), y)
        self.table.set_rows(self.headers, [("Action", "Wait", "DamageFlyHi " * 8), self.rows[1]])
        self.root.update()
        taller = self.cell(2, 0).winfo_y()
        self.assertGreater(taller, y)
        self.table.set_rows(self.headers, short)
        self.root.update()
        self.assertEqual(self.cell(2, 0).winfo_y(), taller)
        self.table.place_configure(width=360)
        self.root.update()
        self.assertLess(self.cell(2, 0).winfo_y(), y)

    def test_rows_can_disappear_and_return_with_outer_scroll_binding(self):
        self.table.set_rows(self.headers, self.rows)
        self.table.set_rows(("Action", "Game", "Replay"), [])
        self.assertEqual(len(self.table.winfo_children()), 3)
        self.assertEqual(self.cell(0, 2)["text"], "Replay")
        scroll = Mock()
        self.table.bind("<MouseWheel>", scroll)
        self.table.set_rows(self.headers, self.rows)
        self.root.update()
        self.cell(1, 2).event_generate("<MouseWheel>", delta=-120)
        scroll.assert_called_once()
