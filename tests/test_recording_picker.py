from pathlib import Path
import sqlite3
from tempfile import TemporaryDirectory
from time import monotonic, sleep
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

try:
    import _tkinter
    import tkinter as tk
    from tkinter import ttk
    from recording_picker import RecordingPicker, track_numbers
    from ui_theme import apply_theme
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None


def matrix():
    def row(key, title, marth, falco):
        return dict(id=key, title=title, recordings={"1": marth, "3": falco}, reason="")
    return dict(id="actual", root_id="actual", ports=[dict(port=1, character="Marth"), dict(port=3, character="Falco")],
                versions=[row("actual", "Marth vs. Falco", "base1", "base2"),
                          row("solution", "Solution", "response", "base2"),
                          row("expected", "What I covered", "response", "alternative"),
                          row("later", "Two frames later", "later-response", "alternative")])


@unittest.skipUnless(tk, "Tk unavailable")
class RecordingPickerTests(unittest.TestCase):
    def setUp(self):
        try:
            self.window = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(self.window.destroy)
        self.window.withdraw()
        self.window.attributes("-alpha", 0)
        self.window.geometry("470x570+32+32")
        self.window.columnconfigure(0, weight=1)
        self.window.rowconfigure(0, weight=1)
        self.temp = TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.ui = SimpleNamespace(root=self.window, workspace=self.window, state={}, selected={"id": "actual"},
                                  session=SimpleNamespace(data=Path(self.temp.name)), form=None, practice=Mock(),
                                  choose_situation=Mock(), send=Mock(), transition=None, pending_selection=None,
                                  input_overlay=Mock(), hold_playback=Mock(return_value=None), release_playback=Mock(),
                                  header=SimpleNamespace(pair_button=ttk.Button(self.window)), library=Mock(),
                                  notify=Mock())
        self.window.deiconify()
        apply_theme(self.window)
        self.sheet = RecordingPicker(self.ui)

    def wait_for_layout(self, ready):
        deadline = monotonic() + 10
        while monotonic() < deadline:
            self.window.update_idletasks()
            for _ in range(100):
                if not self.window.tk.dooneevent(_tkinter.DONT_WAIT):
                    break
            if ready():
                return
            sleep(.005)
        p = self.sheet
        self.fail(f"Picker layout did not settle: window {self.window.winfo_geometry()}, "
                  f"sheet {p.winfo_geometry()}, canvas {p.canvas.winfo_geometry()}, "
                  f"table {p.table.winfo_reqheight()}px, form {p.actions.winfo_geometry()}.")

    def test_shared_inputs_highlight_together_and_pair_uses_actual_ports(self):
        p = self.sheet
        p.populate(matrix())
        p.buttons["solution"][1].invoke()
        p.buttons["expected"][3].invoke()
        self.assertEqual(p.buttons["solution"][1].cget("text"), "✓  Take 1")
        self.assertEqual(p.buttons["expected"][1].cget("text"), "=  Take 1")
        self.assertEqual(p.buttons["later"][1].cget("text"), "Take 2")
        self.assertEqual(p.buttons["actual"][1].cget("text"), "Original")
        self.assertEqual(p.buttons["later"][3].cget("text"), "=  Take 1")
        self.assertNotEqual(p.buttons["expected"][1].cget("background"), p.buttons["expected"][3].cget("background"))
        self.assertIn("Marth · P2 from Solution", p.summary.get())
        self.assertIn("Falco · P4 from What I covered", p.summary.get())
        self.assertIn("Current", p.open_buttons["actual"].cget("text"))
        for port, source in ((1, "solution"), (3, "expected")):
            checked = [key for key, cells in p.buttons.items() if cells[port].cget("text").startswith("✓")]
            self.assertEqual(checked, [source])
        p.buttons["expected"][1].invoke()
        self.assertIn("Marth · P2 from What I covered", p.summary.get())
        self.assertEqual(p.buttons["solution"][1].cget("text"), "=  Take 1")
        p.buttons["solution"][1].invoke()
        p.name.insert(0, "Cover both")
        p.save_button.invoke()
        self.ui.send.assert_called_once_with("pair_recordings", id="actual", title="Cover both",
                                             sources={"1": "solution", "3": "expected"})
        p.buttons["later"][1].invoke()
        self.assertEqual(p.donors[1], "solution")
        self.assertTrue(p.save_button.instate(["disabled"]))
        p.failed("Recording unavailable")
        self.assertTrue(p.save_button.instate(["!disabled"]))
        self.assertEqual(p.name.get(), "Cover both")
        self.assertEqual(p.message.get(), "Recording unavailable")

    def test_numbering_survives_reorder_rename_removed_donors_and_a_new_view(self):
        m = matrix()
        p = Path(self.temp.name)
        initial = track_numbers(p, m)
        m["versions"] = [m["versions"][0], m["versions"][-1]]
        m["versions"][-1]["title"] = "Renamed"
        numbers = track_numbers(p, m)
        self.assertEqual(numbers[1, "later-response"], initial[1, "later-response"])
        self.assertEqual(numbers[3, "alternative"], initial[3, "alternative"])
        m["versions"][-1]["recordings"] = {"1": "fresh", "3": "new-falco"}
        unique = track_numbers(p, m)
        self.assertGreater(unique[1, "fresh"], initial[1, "later-response"])
        self.assertGreater(unique[3, "new-falco"], initial[3, "alternative"])

    def test_failed_label_cache_can_retry_and_does_not_leave_the_tick(self):
        with patch("recording_picker.track_numbers", side_effect=sqlite3.OperationalError("locked")):
            self.sheet.populate(matrix())
        self.assertIn("locked", self.sheet.message.get())
        self.assertTrue(self.sheet.retry_button.winfo_manager())
        self.sheet.retry_button.invoke()
        self.ui.send.assert_called_once_with("recording_matrix", id="actual")
        self.sheet.populate(matrix())
        self.assertTrue(self.sheet.buttons["actual"][1].cget("text").startswith("✓"))

    def test_rejected_custom_source_remains_browsable_and_closes_back_to_library(self):
        m = dict(matrix(), ports=[], versions=[dict(id="actual", title="Custom", reason="No saved inputs", recordings={})])
        self.sheet.populate(m)
        self.assertFalse(self.sheet.footer.winfo_manager())
        self.sheet.open_buttons["actual"].invoke()
        self.assertIsNone(self.ui.form)
        self.ui.library.rows.focus_set.assert_called_once()
        self.ui.send.assert_not_called()

    def test_open_row_navigates_and_blank_name_keeps_selections(self):
        p = self.sheet
        p.populate(matrix())
        p.title.set(" ")
        p.submit()
        self.assertFalse(p.saving)
        self.ui.send.assert_not_called()
        p.open_buttons["solution"].invoke()
        self.ui.choose_situation.assert_called_once_with("solution", version=True)

    def test_small_window_fits_controls_and_arrow_keys_traverse_grid(self):
        p = self.sheet
        p.populate(matrix())
        self.wait_for_layout(lambda: p.save_button.winfo_viewable() and p.canvas.winfo_height() == p.table.winfo_reqheight())
        for widget in (*p.open_buttons.values(), *p.buttons["actual"].values(), p.name, p.save_button):
            self.assertGreater(widget.winfo_width(), 1)
            self.assertGreaterEqual(widget.winfo_rootx(), self.window.winfo_rootx())
            self.assertLessEqual(widget.winfo_rootx() + widget.winfo_width(), self.window.winfo_rootx() + 470)
        last = p.open_buttons["later"]
        self.assertLess(p.footer.winfo_rooty() - (last.winfo_rooty() + last.winfo_height()), 24)
        self.assertFalse(p.bar.winfo_ismapped())
        self.assertTrue(p.buttons["solution"][3].bind("<Down>"))
        with patch.object(p.buttons["expected"][3], "focus_set") as focus:
            p.move_focus([[p.buttons[k][3]] for k in ("solution", "expected")], 0, 0, 1, 0)
            focus.assert_called_once()

    def test_opening_a_long_list_reveals_current_and_keeps_headers_and_form_visible(self):
        p = self.sheet
        m = matrix()
        for n in range(30):
            m["versions"].append(dict(m["versions"][1], id=f"pair-{n}", title=f"Pair {n}"))
        m["id"] = p.identity = "pair-26"
        p.populate(m)
        current = p.open_buttons[p.identity]
        self.wait_for_layout(lambda: p.bar.winfo_ismapped() and 0 < current.winfo_rooty() - p.canvas.winfo_rooty()
                             < p.canvas.winfo_height() - current.winfo_height())
        top = p.canvas.winfo_rooty()
        bottom = top + p.canvas.winfo_height()
        self.assertTrue(p.bar.winfo_ismapped())
        self.assertGreaterEqual(current.winfo_rooty(), top)
        self.assertLessEqual(current.winfo_rooty() + current.winfo_height(), bottom)
        self.assertLessEqual(p.columns.winfo_rooty() + p.columns.winfo_height(), top)
        self.assertGreaterEqual(p.footer.winfo_rooty(), bottom)
        self.assertLessEqual(p.save_button.winfo_rooty() + p.save_button.winfo_height(),
                             self.window.winfo_rooty() + self.window.winfo_height())
        self.assertEqual(m["versions"][-4]["id"], p.identity)
        header_y, footer_y = p.columns.winfo_rooty(), p.footer.winfo_rooty()
        p.canvas.yview_moveto(0)
        self.wait_for_layout(lambda: current.winfo_rooty() > bottom)
        self.assertEqual((p.columns.winfo_rooty(), p.footer.winfo_rooty()), (header_y, footer_y))
        self.assertGreater(current.winfo_rooty(), bottom)

    def test_long_fighter_names_wrap_in_a_narrow_window(self):
        m = matrix()
        m["ports"][0]["character"] = "Mr. Game & Watch"
        p = self.sheet
        p.populate(m)
        heading = p.columns.winfo_children()[1]
        self.wait_for_layout(lambda: heading.winfo_viewable() and heading.winfo_pixels(heading.cget("wraplength")) > 1
                             and heading.winfo_height() >= heading.winfo_reqheight()
                             and p.canvas.winfo_rooty() >= heading.winfo_rooty() + heading.winfo_height())
        self.assertLessEqual(heading.winfo_pixels(heading.cget("wraplength")), heading.winfo_width())
        self.assertGreater(heading.winfo_height(), p.columns.winfo_children()[0].winfo_reqheight())
        self.assertGreaterEqual(p.canvas.winfo_rooty(), heading.winfo_rooty() + heading.winfo_height())

    def test_rapid_window_restore_keeps_the_picker_rows_and_save_button_in_bounds(self):
        p = self.sheet
        p.populate(matrix())
        self.window.geometry("1920x989")
        self.wait_for_layout(lambda: p.canvas.winfo_width() == 880 and p.save_button.winfo_viewable())
        self.window.geometry("1040x820")
        self.window.tk.dooneevent(_tkinter.DONT_WAIT)
        self.window.geometry("470x570")

        def fits():
            right = p.winfo_rootx() + p.winfo_width()
            return (p.winfo_width() == 470 and p.canvas.winfo_height() >= p.table.winfo_reqheight()
                    and p.save_button.winfo_rootx() + p.save_button.winfo_width() <= right
                    and p.columns.winfo_children()[-1].winfo_rootx()
                    + p.columns.winfo_children()[-1].winfo_width() <= right)
        self.wait_for_layout(fits)
        self.assertFalse(p.bar.winfo_ismapped())
        self.assertLessEqual(p.footer.winfo_rooty() - p.canvas.winfo_rooty() - p.canvas.winfo_height(), 16)

    def test_chosen_row_stays_visible_when_long_donor_name_wraps_the_summary(self):
        p = self.sheet
        m = matrix()
        self.window.geometry("420x450+32+32")
        self.wait_for_layout(lambda: p.winfo_viewable() and p.winfo_width() == 420)
        for n in range(12):
            m["versions"].append(dict(m["versions"][1], id=f"pair-{n}", title=f"Pair {n}"))
        m["versions"][-1]["title"] = ("A delayed landing covering jumps and short hops from the ledge, "
                                      "with time to react to Falco’s early side-B and double jump")
        p.populate(m)
        last = p.buttons["pair-11"][1]
        self.wait_for_layout(lambda: p.bar.winfo_ismapped() and p.save_button.winfo_viewable())
        p.canvas.yview_moveto(1)

        def chosen_fits():
            bottom = p.canvas.winfo_rooty() + p.canvas.winfo_height()
            return (p.canvas.winfo_rooty() <= last.winfo_rooty()
                    and last.winfo_rooty() + last.winfo_height() <= bottom)
        self.wait_for_layout(chosen_fits)
        old_height = p.canvas.winfo_height()
        last.invoke()
        self.wait_for_layout(lambda: p.canvas.winfo_height() < old_height and chosen_fits())
        self.assertIn("delayed landing", p.summary.get())

    def test_single_original_explains_how_to_add_an_option(self):
        m = matrix()
        m["versions"] = m["versions"][:1]
        self.sheet.populate(m)
        self.assertIn("Save an edited take", self.sheet.help_text.cget("text"))
        self.ui.state["has_practice_attempt"] = True
        self.sheet.populate(m)
        self.assertEqual(self.sheet.help_text.cget("text").count("Save"), 1)


if __name__ == "__main__":
    unittest.main()
