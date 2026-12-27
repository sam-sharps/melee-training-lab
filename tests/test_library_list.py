"""Exercise the library as a keyboard, mouse and scrollbar user would."""

import unittest

try:
    import tkinter as tk
    from tkinter import font, ttk
    from library_list import LibraryList
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None


@unittest.skipUnless(tk, "Tk is unavailable")
class LibraryListTests(unittest.TestCase):
    def setUp(self):
        try:
            window = self.window = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(window.destroy)
        window.withdraw()
        window.attributes("-alpha", 0)
        normal = font.Font(root=window, family="Segoe UI", size=10)
        heading = normal.copy()
        heading.configure(weight="bold")
        rows = self.rows = LibraryList(window, font=normal, heading_font=heading)
        bar = self.bar = ttk.Scrollbar(window, orient="vertical", command=rows.yview)
        rows.configure(yscrollcommand=bar.set)
        bar.pack(side="right", fill="y")
        rows.pack(fill="both", expand=True)
        self.resize(320, 4)
        for i in range(250):
            rows.insert("", "end", iid=f"row{i}", values=(f"Situation {i}\nPlayer A vs. B\nBattlefield",),
                        tags=("titled",))
        self.picks = []
        rows.bind("<<TreeviewSelect>>", lambda _: self.picks.append(rows.selection()))
        window.deiconify()
        self.pump()

    def pump(self):
        # Win32 posts initial mapping, focus and resize as window events.
        # Legacy Aqua can repaint a transparent window indefinitely.
        if self.window.tk.call("tk", "windowingsystem") == "aqua":
            self.window.update_idletasks()
        else:
            self.window.update()

    def resize(self, width, count):
        self.window.geometry(f"{width}x{self.rows.row_height * count}+15000+15000")
        self.pump()

    def test_only_visible_rows_draw_and_heading_and_details_use_distinct_fonts(self):
        rows = self.rows
        headings = rows.find_withtag("heading")
        details = rows.find_withtag("detail")
        self.assertEqual(len(headings), 4)
        self.assertEqual(len(details), 8)
        self.assertEqual(rows.itemcget(headings[0], "font"), str(rows.heading_font))
        self.assertEqual(rows.itemcget(details[0], "font"), str(rows.font))
        self.assertNotEqual(rows.itemcget(headings[0], "fill"), rows.itemcget(details[0], "fill"))
        rows.see("row150")
        self.pump()
        self.assertFalse(rows.bbox("row0"))
        self.assertEqual(rows.itemcget(rows.find_withtag("heading")[-1], "text"), "Situation 150")
        self.assertEqual(rows.identify_row(rows.bbox("row150")[1] + 5), "row150")
        self.assertEqual(rows.yview(), self.bar.get())

    def test_narrowing_the_window_does_not_replace_the_original_label(self):
        rows = self.rows
        label = "Early shield breaker from the ledge"
        rows.set("row0", "situation", label)
        for width, clipped in ((180, True), (610, False)):
            self.resize(width, 4)
            text = rows.itemcget(rows.find_withtag("heading")[0], "text")
            self.assertEqual(text.endswith("…"), clipped)
            self.assertLessEqual(rows.heading_font.measure(text), rows.winfo_width() - 20)
            self.assertEqual(rows.set("row0", "situation"), label)

    def test_mouse_and_key_picks_emit_once_while_refresh_and_cancel_stay_quiet(self):
        rows = self.rows
        rows.selection_set("row0")
        rows.focus_force()
        self.pump()
        rows.event_generate("<ButtonPress-1>", x=14, y=rows.row_height + 4)
        rows.event_generate("<ButtonRelease-1>", x=14, y=rows.row_height + 4)
        rows.event_generate("<Down>")
        rows.event_generate("<Up>")
        self.pump()
        self.assertEqual(self.picks, [("row1",), ("row2",), ("row1",)])
        self.assertEqual(rows.focus(), "row1")
        self.assertTrue(rows.find_withtag("focus"))
        self.assertTrue(rows.find_withtag("selected"))
        rows.selection_set("row1")
        rows.selection_remove("row1")
        self.pump()
        self.assertFalse(rows.selection())
        self.assertFalse(rows.find_withtag("selected"))
        self.assertEqual(len(self.picks), 3)

    def test_page_keys_and_resize_keep_selected_row_visible_until_scrolled_away(self):
        rows = self.rows
        rows.focus_force()
        self.pump()
        rows.event_generate("<End>")
        self.assertEqual(rows.selection(), ("row249",))
        self.assertEqual(rows.yview()[1], 1.)
        rows.event_generate("<Prior>")
        self.assertEqual(rows.selection(), ("row246",))
        rows.event_generate("<Home>")
        rows.event_generate("<Next>")
        self.assertEqual(rows.selection(), ("row3",))
        self.resize(280, 2)
        self.assertEqual(rows.bbox("row3")[1], rows.row_height)
        rows.yview_moveto(0.5)
        self.resize(270, 4)
        self.assertEqual(rows.yview()[0], 0.5)
        self.assertFalse(rows.bbox("row3"))

    def test_scroll_and_rebuild_preserve_position_without_selecting_another_situation(self):
        rows = self.rows
        rows.selection_set("row3")
        rows.event_generate("<MouseWheel>", delta=-120)
        self.assertEqual(rows.identify_row(0), "row3")
        rows.yview("scroll", "1", "units")
        self.assertEqual(rows.identify_row(0), "row4")
        if tk.TkVersion >= 9:
            rows.event_generate("<TouchpadScroll>", delta=5)
            self.assertEqual(rows.canvasy(0), 4 * rows.row_height - 5)
        offset = rows.yview()[0]
        ids = rows.get_children()
        rows.delete(*ids)
        for row in ids:
            rows.insert("", "end", iid=row, values=(row,))
        rows.yview_moveto(offset)
        self.pump()
        self.assertEqual(rows.yview()[0], offset)
        rows.delete(*ids)
        self.pump()
        self.assertEqual(rows.identify_row(0), "")
        self.assertEqual(rows.yview(), (0., 1.))
        self.assertFalse(rows.get_children() or rows.selection() or self.picks)
