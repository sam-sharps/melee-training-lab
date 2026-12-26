"""Exercise timeline geometry, inclusive trims and native Tk input bindings."""

import unittest
from unittest.mock import patch

try:
    import _tkinter
    import tkinter as tk
    from clip_timeline import ClipTimeline
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None


@unittest.skipUnless(tk, "Python/Tk is unavailable")
class TimelineTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(f"Tk display is unavailable: {exc}") from exc
        cls.root.withdraw()
        cls.root.attributes("-alpha", 0)
        cls.root.geometry("780x90+15000+15000")
        cls.root.deiconify()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def setUp(self):
        self.scrubs, self.trims = [], []

        def scrub(frame, phase):
            self.scrubs.append((frame, phase))
            if phase == "commit":
                self.bar.set_position(frame)

        def trim(edge, frame, phase):
            self.trims.append((edge, frame, phase))
            if phase == "commit":
                start, end = self.bar.start, self.bar.end
                start, end = (frame, max(frame, end)) if edge == "start" else (min(start, frame), frame)
                self.bar.set_range(self.bar.first, self.bar.last, self.bar.marker, start, end,
                                   preload_start=self.bar.preload_start)

        self.bar = ClipTimeline(self.root, on_scrub=scrub, on_trim=trim)
        self.bar.pack(fill="x")
        self.addCleanup(self.bar.destroy)
        self.bar.set_range(-123, 20000, 13000, 12640, 13180, preload_start=11200)
        self.pump()

    def test_full_replay_uses_elapsed_time_and_clicks_the_exact_saved_frame(self):
        b = self.bar
        b.set_range(-123, 28800, -123, -123, 28800, review=True, moments=[3271])
        self.pump()
        labels = [b.itemcget(item, "text") for item in b.find_all() if b.type(item) == "text"]
        self.assertIn("Start 0:00", labels)
        self.assertIn("End 8:02", labels)
        self.assertNotIn("Mark", labels)
        x, y = round(b.frame_x(3271)) + 2, b.scrub_y - 7
        self.assertNotEqual(b.frame_at(x), 3271)
        b.event_generate("<ButtonPress-1>", x=x, y=y)
        b.event_generate("<ButtonRelease-1>", x=x, y=y)
        self.assertEqual(self.scrubs[-1], (3271, "commit"))

    def pump(self):
        # Legacy Aqua Tk continuously offers paint events for transparent
        # windows. Dispatch a bounded turn of the native event loop.
        for _ in range(30):
            if not self.root.tk.dooneevent(_tkinter.DONT_WAIT):
                break

    def event(self, name, x, y):
        self.bar.event_generate(name, x=round(x), y=round(y))
        self.pump()

    def drag(self, edge, delta_pixels):
        x, y = self.bar.handle_point(edge)
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", x + delta_pixels, y)
        self.event("<ButtonRelease-1>", x + delta_pixels, y)

    def test_view_and_scrubbing_are_independent_of_the_saved_clip(self):
        b = self.bar
        self.assertEqual((b.view_first, b.view_last), (11200, 13720))
        b.zoom_button.invoke()
        self.assertEqual((b.view_first, b.view_last), (-123, 20000))
        self.assertEqual(b.zoom_button["text"], "Zoom to clip")
        first, far = b.frame_x(-123), b.frame_x(20000)
        self.event("<ButtonPress-1>", first, b.scrub_y)
        self.event("<B1-Motion>", far, b.scrub_y)
        self.event("<ButtonRelease-1>", far, b.scrub_y)
        self.assertEqual(self.scrubs, [(-123, "begin"), (20000, "drag"), (20000, "commit")])
        self.assertEqual(self.trims, [])
        self.assertEqual((b.start, b.end), (12640, 13180))
        b.zoom_button.invoke()
        self.assertEqual((b.view_first, b.view_last), (11200, 13720))

    def test_zero_length_at_source_edge_can_be_reopened_by_either_handle(self):
        b = self.bar
        for boundary in (b.first, b.last):
            b.set_range(-123, 20000, 13000, boundary, boundary)
            if not b.full_game:
                b.zoom_button.invoke()
            for part in ("start", "end"):
                self.assertEqual(b._part_at(*b.handle_point(part)), part)
            moving, direction = ("end", 12) if boundary == b.first else ("start", -12)
            self.drag(moving, direction)
            self.assertGreater(b.end, b.start)
            self.assertEqual(self.trims[-1][0::2], (moving, "commit"))
        self.assertEqual(self.scrubs, [])

    def test_a_clip_far_before_the_mark_keeps_a_local_lens_until_scrubbed_outside(self):
        b = self.bar
        b.set_range(-123, 20000, 13000, 150, 185, preload_start=-123)
        b.set_position(150)
        self.assertEqual((b.view_first, b.view_last), (-123, 905))
        b._jump("End", whole_game=True)
        self.assertTrue(b.full_game)
        self.assertEqual(b.frame, b.view_last)
        self.assertEqual(b.itemcget("playhead", "state"), "normal")
        b.zoom_button.invoke()
        self.assertEqual(b.frame, 20000)
        self.assertEqual(b.itemcget("playhead", "state"), "hidden")
        self.assertEqual(b.itemcget("playhead_pin", "state"), "normal")
        tip_x, _, back_x, _, _, _ = b.coords("playhead_pin")
        self.assertGreater(tip_x, back_x)

    def test_dragging_across_other_edge_clamps_without_swapping_handles(self):
        b = self.bar
        end = b.end
        self.drag("start", b.winfo_width())
        self.assertEqual((b.start, b.end), (end, end))
        self.assertEqual(self.trims, [("start", 12640, "begin"), ("start", end, "drag"),
                                      ("start", end, "commit")])
        self.drag("end", 20)
        self.assertGreater(b.end, end)

    def test_focused_trim_stays_visible_and_does_not_move_the_handle_on_release(self):
        b = self.bar
        first, last = b.view_first, b.view_last
        x, y = b.handle_point("end")
        outside = b.winfo_width() + 300
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", outside, y)
        self.assertEqual(self.trims[-1], ("end", last, "drag"))
        self.assertEqual(b.itemcget("playhead", "state"), "normal")
        grip = b.coords(b.find_withtag("end_handle")[0])
        self.event("<ButtonRelease-1>", outside, y)
        self.assertEqual((b.view_first, b.view_last, b.end), (first, last, last))
        self.assertEqual(grip, b.coords(b.find_withtag("end_handle")[0]))

    def test_keyboard_and_context_marks_use_exact_frames(self):
        b = self.bar
        b.target = "start"
        self.assertEqual(b._nudge(1), "break")
        self.assertEqual(b.start, 12641)
        b._nudge(60)
        self.assertEqual(b.start, 12701)
        b.menu_frame = 16000
        b.menu.invoke("Set start here")
        self.assertEqual((b.start, b.end), (16000, 16000))
        b.target = "playhead"
        b._jump("End", whole_game=True)
        self.assertEqual(b.frame, 20000)
        b._jump("Home")
        self.assertEqual(b.frame, 16000)

    def test_cancel_or_switch_mid_drag_never_saves_the_draft(self):
        b = self.bar
        x, y = b.handle_point("end")
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", x + 30, y)
        b.cancel_drag(notify=True)
        self.assertEqual(self.trims[-1], ("end", 13180, "cancel"))
        self.assertEqual(b.end, 13180)
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", x + 30, y)
        b.set_range(-123, 15000, 5000, 4600, 5100)
        self.event("<ButtonRelease-1>", x + 30, y)
        self.assertFalse(any(log[-1] == "commit" for log in self.trims))
        self.assertEqual((b.start, b.end), (4600, 5100))

    def test_one_frame_recording_and_empty_state(self):
        b = self.bar
        b.set_range(48, 48, 99, -123, 1000)
        self.assertEqual((b.marker, b.start, b.end), (48, 48, 48))
        for x in (-1, 50, 999):
            self.assertEqual(b.frame_at(x), 48)
        for edge in ("start", "end"):
            self.assertEqual(b._part_at(*b.handle_point(edge)), edge)
        self.assertTrue(b.zoom_button.instate(["disabled"]))
        b.clear()
        self.assertFalse(b.tk.getboolean(b.cget("takefocus")))
        self.event("<ButtonPress-1>", 80, b.scrub_y)
        self.event("<ButtonRelease-1>", 80, b.scrub_y)
        self.assertFalse(self.trims or self.scrubs)

    def test_full_game_preserves_exact_playhead_when_many_frames_share_a_pixel(self):
        b = self.bar
        b.zoom_button.invoke()
        frame = next(f for f in range(5271, 5300) if b.frame_at(round(b.frame_x(f))) != f)
        b.set_position(frame)
        x = round(b.frame_x(frame))
        self.event("<ButtonPress-1>", x, b.scrub_y)
        self.event("<ButtonRelease-1>", x, b.scrub_y)
        self.assertEqual(self.scrubs, [(frame, "begin"), (frame, "commit")])
        self.event("<ButtonPress-1>", x - 3, b.scrub_y - 5)
        self.event("<B1-Motion>", x - 2, b.scrub_y - 5)
        self.assertGreater(b.drag.value, frame)
        self.event("<ButtonRelease-1>", x - 2, b.scrub_y - 5)

    def test_selecting_trim_handle_does_not_seek_and_arrow_keys_adjust_it(self):
        b = self.bar
        b.focus_force()
        self.pump()
        b.set_position(12977)
        self.drag("end", 0)
        self.assertEqual((b.frame, b.target, b.end), (12977, "end", 13180))
        self.assertFalse(self.scrubs or self.trims)
        b.event_generate("<KeyPress-Left>")
        b.event_generate("<Shift-KeyPress-Right>")
        self.assertEqual(self.trims, [("end", 13179, "commit"), ("end", 13239, "commit")])
        x, y = b.handle_point("end")
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", x + 20, y)
        b.event_generate("<KeyPress-Escape>")
        self.event("<ButtonRelease-1>", x + 20, y)
        self.assertEqual(self.trims[-1], ("end", 13239, "cancel"))
        self.assertEqual((b.frame, b.end), (12977, 13239))

    def test_resize_before_release_keeps_the_inspected_frame(self):
        b = self.bar
        original_width = b.winfo_width()
        x, y = round(b.frame_x(12510)), b.scrub_y
        self.event("<ButtonPress-1>", x, y)
        self.event("<B1-Motion>", x + 45, y)
        expected = b.drag.value
        geometry = self.root.geometry()
        try:
            self.root.geometry("1140x100+15000+15000")
            self.root.update_idletasks()
            self.pump()
            self.assertNotEqual(b.winfo_width(), original_width)
            self.event("<ButtonRelease-1>", x + 45, y)
            self.assertEqual(self.scrubs[-1], (expected, "commit"))
        finally:
            self.root.geometry(geometry)
            self.root.update_idletasks()

    def test_fine_scroll_uses_frames_and_wheel_notches_use_seconds(self):
        b = self.bar
        b.set_position(12977)
        b.target = "end"
        for _ in range(20):
            b.event_generate("<MouseWheel>", delta=1)
        self.assertEqual((b.target, b.frame), ("playhead", 12957))
        b.event_generate("<MouseWheel>", delta=-120)
        self.assertEqual(b.frame, 13017)
        if tk.TkVersion >= 9:
            b.event_generate("<TouchpadScroll>", delta=4)
            self.assertEqual(b.frame, 13013)
            b.event_generate("<TouchpadScroll>", delta=-(3 << 16))
            self.assertEqual(b.frame, 13016)
        b.set_position(b.first)
        self.scrubs.clear()
        b.event_generate("<MouseWheel>", delta=120)
        self.assertFalse(self.scrubs or self.trims)

    def test_full_replay_can_zoom_in_immediately_after_first_trim(self):
        b = self.bar
        b.set_range(-123, 28800, -123, -123, 28800, review=True)
        self.assertTrue(b.zoom_button.instate(["disabled"]))
        self.drag("end", -200)
        self.assertEqual((b.view_first, b.view_last), (b.first, b.last))
        self.assertTrue(b.zoom_button.instate(["!disabled"]))
        self.assertEqual(b.zoom_button["text"], "Zoom to clip")
        b.zoom_button.invoke()
        self.assertLess(b.view_last, b.last)

    def test_offscreen_playback_respects_explicit_zoom_until_it_returns(self):
        b = self.bar
        b.set_position(19300)
        self.assertTrue(b.full_game)
        b.zoom_button.invoke()
        b.set_position(19301)
        self.assertFalse(b.full_game)
        self.assertEqual(b.itemcget("playhead", "state"), "hidden")
        b.set_position(13000)
        b.set_position(19000)
        self.assertTrue(b.full_game)

    def test_context_menu_uses_exact_mark_without_scrubbing(self):
        b = self.bar
        x1, y1, x2, y2 = b.bbox("marker_label")
        with patch.object(b.menu, "tk_popup") as popup:
            self.event("<Button-3>", (x1+x2)/2, (y1+y2)/2)
            popup.assert_called_once()
            self.assertEqual(b.menu_frame, b.marker)
            if b.tk.call("tk", "windowingsystem") == "aqua":
                self.event("<Control-Button-1>", 100, b.scrub_y)
                self.assertEqual(popup.call_count, 2)
                self.assertEqual(b.menu_frame, b.frame_at(100))
                self.assertIsNone(b.drag)
        self.assertFalse(self.scrubs or self.trims)

    def test_input_window_marks_share_a_frame_without_overlapping_the_label(self):
        b = self.bar
        height = b.winfo_reqheight()
        b.set_position(b.marker)
        for unlock, force in ((b.marker, b.marker), (b.marker-1, b.marker+1),
                              (b.view_first, b.view_first), (b.view_last, b.view_last)):
            b.set_input_window(unlock, force)
            self.assertEqual(b.winfo_reqheight(), height)
            self.assertAlmostEqual(b.coords("unlock_line")[-2], b.frame_x(unlock))
            self.assertAlmostEqual(b.coords("force_line")[-2], b.frame_x(force))
            self.assertLessEqual(b.bbox("unlock")[2], b.bbox("force")[0])
            start, _, end, _ = b.bbox("marker_label")
            for tag in ("unlock", "force"):
                left, _, right, _ = b.bbox(tag)
                self.assertTrue(right <= start or left >= end, (tag, unlock, force))
        self.assertFalse(self.scrubs or self.trims)

    def test_input_window_hides_outside_current_zoom_and_clears_on_selection_change(self):
        b = self.bar
        b.set_input_window(b.first, b.marker)
        self.assertFalse(b.find_withtag("unlock"))
        self.assertTrue(b.find_withtag("force"))
        b.zoom_button.invoke()
        self.assertTrue(b.find_withtag("unlock"))
        b.set_input_window(b.marker, None)
        self.assertTrue(b.find_withtag("unlock"))
        self.assertFalse(b.find_withtag("force"))
        b.clear()
        b.set_range(-123, 20000, 13000, 12640, 13180)
        self.assertFalse(b.find_withtag("unlock") or b.find_withtag("force"))
        self.assertFalse(self.scrubs or self.trims)
