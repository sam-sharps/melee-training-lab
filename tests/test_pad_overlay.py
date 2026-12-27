from pathlib import Path
from tempfile import TemporaryDirectory
import struct
import unittest
from unittest.mock import Mock

try:
    import _tkinter
    import tkinter as tk
    from pad_overlay import BUTTONS, HELD, NEW_PRESS, NEUTRAL, FighterCard, FreezeBadge, InputOverlay, PadDiagram, PadEditor, ReplayPads, fit_cards, fit_fighter_cards
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None

from fighter_states import PausedFighter, paused_fighters
from replay_store import PAD


@unittest.skipUnless(tk, "Python/Tk unavailable")
class InputViewerTests(unittest.TestCase):
    def test_freeze_badge_tracks_only_the_visible_practice_and_survives_a_frame_seek(self):
        ui, surface, layer = Mock(), Mock(), Mock()
        ui.mode, ui.selected, ui.form = "practice", {"id": "one"}, None
        ui.transition = ui.pending_selection = None
        ui.masked_actions = 0
        surface.visible = True
        surface.current.pid = 101
        surface.winfo_width.return_value, surface.winfo_height.return_value = 600, 360
        engine = dict(ready=True, situation_id="one", pid=101, paused=False, frame_mode=False)
        ui.state = {"engine": engine}
        layer.desk, layer.surface, layer.visible = ui, surface, False
        layer.fighter_cards = [Mock(sample=None), Mock(sample=None)]
        for expected, mode, paused, frame_mode, seeking, transport, pid in (
            (None, "preview", True, True, False, False, 101),
            ("frozen", "practice", True, False, False, False, 101),
            ("frozen", "practice", True, True, False, False, 101),
            ("frozen", "practice", False, True, True, True, 101),
            (None, "practice", False, True, True, False, 101),
            (None, "practice", False, False, False, False, 101),
            (None, "practice", True, True, False, False, 102),
        ):
            ui.mode = mode
            engine.update(paused=paused, frame_mode=frame_mode, seeking=seeking, frame_transport=transport, pid=pid)
            InputOverlay.sync_badge(layer)
            layer.freeze_badge.show.assert_called_with(expected, 600, 360)

    def test_both_cards_fit_inside_the_game_at_common_sizes(self):
        for w, h in ((803, 420), (1300, 300), (505, 480), (330, 180)):
            screen_w = min(w, h * 4 // 3)
            (x, y, cw, ch), (other, _, ow, oh) = fit_cards(w, h)
            self.assertEqual((cw, ch), (ow, oh))
            self.assertGreater(other, x + cw)
            self.assertGreaterEqual(x, (w - screen_w) // 2)
            self.assertLessEqual(other + ow, (w + screen_w) // 2)
            self.assertLess(ch, h // 3)
            self.assertLess(y + ch, h)
        self.assertEqual(fit_cards(4, 4), ())

    def test_paused_stats_require_both_native_samples_from_this_frame(self):
        p1 = dict(port="0", character="18", state="40", action_frame="2", frame="550", hitlag="0", hitstun="0")
        p4 = dict(port="3", character="22", state="200", action_frame="4", frame="550", hitlag="0", hitstun="0")
        engine = dict(paused=True, presentation_ready=True, frame=550, fighters=[p4, p1],
                      participants=[dict(port=0, character="Marth"), dict(port=3, character="Falco")])
        self.assertEqual(paused_fighters(engine), (PausedFighter(0, "Marth", "SquatWait", 2, 0, 0),
                                                   PausedFighter(3, "Falco", "PassiveStandF", 4, 0, 0)))
        p1.update(frame="551", state="88", action_frame="29", hitlag="3", hitstun="12")
        engine.update(frame=551, frame_mode=True)
        self.assertEqual(paused_fighters(engine), ())
        p4.update(frame="551", state="341")
        fighters = paused_fighters(engine)
        self.assertEqual(fighters[0], PausedFighter(0, "Marth", "DamageFlyN", 29, 3, 12))
        self.assertEqual(fighters[1].action, "SpecialNStart")
        for flags in (dict(paused=False), dict(parked=True), dict(seeking=True), dict(play_on_show=True),
                      dict(presentation_ready=False), dict(error="Game closed")):
            self.assertEqual(paused_fighters(dict(engine, **flags)), ())

    def test_cached_picture_reads_inputs_for_its_own_source_and_frame(self):
        with TemporaryDirectory() as temp:
            reader = ReplayPads()
            for k in (1, 2):
                path = Path(temp) / str(k)
                path.mkdir()
                pads = [(k * 16 + idx, idx, -idx, 0, 0, idx, 0) for idx in range(12)]
                (path / "timeline.bin").write_bytes(
                    struct.pack("<8siI", b"MLABPAD1", -123, 3) + b"".join(PAD.pack(*pad) for pad in pads)
                )
                self.assertEqual(reader.read((path, {}), -122)["pads"], pads[4:8])
                self.assertEqual(reader.read((path, {}), -122)["previous_pads"], pads[0:4])
                self.assertEqual(reader.read((path, {}), -123)["previous_pads"], [NEUTRAL] * 4)
                self.assertIsNone(reader.read((path, {}), -100))


@unittest.skipUnless(tk, "Python/Tk unavailable")
class FrameEditorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(str(exc)) from exc
        cls.root.withdraw()
        cls.root.attributes("-alpha", 0)
        cls.root.geometry("550x300+15000+15000")
        cls.root.deiconify()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def pump(self):
        # The macOS Aqua theme can enqueue continuous off-screen paints.
        for _ in range(30):
            if not self.root.tk.dooneevent(_tkinter.DONT_WAIT):
                break

    def setUp(self):
        self.overlay = Mock()
        self.editor = PadEditor(self.root, self.overlay)
        self.editor.pack()
        self.addCleanup(self.editor.destroy)
        self.root.update_idletasks()
        self.pump()
        self.key = ("test-replay", 245, 199, 2)
        self.pad = (BUTTONS["L"], -55, 48, 7, -9, 78, 148)
        self.live = (BUTTONS["B"] | BUTTONS["Right"] | BUTTONS["Start"], -90, 83, 59, -10, 131, 95)
        self.editor.observe(self.key, "Marth", self.pad, NEUTRAL)
        self.pump()

    def test_effective_report_sets_checkmarks_and_tracks_physical_changes(self):
        e = self.editor
        self.assertEqual(e.button_widgets["L"].cget("background"), HELD)
        self.assertNotEqual(e.button_widgets["B"].cget("background"), HELD)
        self.assertEqual(e.current(), self.pad)
        e.observe(self.key, "Marth", self.live, self.pad)
        self.assertEqual(e.button_widgets["B"].cget("background"), HELD)
        self.assertNotEqual(e.button_widgets["L"].cget("background"), HELD)
        self.assertEqual(e.diagram.pad, self.live)
        self.assertEqual([int(x.get()) for x in e.axes], list(self.live[1:]))

    def test_all_buttons_toggle_in_both_directions_and_only_patch_their_bit(self):
        e = self.editor
        for name, mask in BUTTONS.items():
            original = e.current()
            for expected in (original[0] ^ mask, original[0]):
                e.button_widgets[name].invoke()
                command, params = self.overlay.desk.send.call_args
                self.assertEqual(command, ("patch_inputs",))
                self.assertEqual((params["buttons"], params["axes"]), (mask, 0))
                self.assertEqual((params["owner"], params["pid"], params["frame"], params["port"]), self.key)
                self.assertEqual(e.current(), (expected, *original[1:]))
                self.assertEqual("✓" in e.button_widgets[name].cget("text"), bool(expected & mask))
                self.ack(params, e.current())

    def ack(self, params, pad):
        self.editor.result(None, params, dict(situation_id=self.key[0], pid=self.key[1], frame=self.key[2],
                                              pads=[NEUTRAL, NEUTRAL, pad, NEUTRAL]))

    def test_rapid_edits_merge_over_fresh_telemetry_and_follow_new_frame(self):
        e = self.editor
        e.button_widgets["B"].invoke()
        first = self.overlay.desk.send.call_args.kwargs
        e.axes[3].set("-120")
        e.axes[1].set("127")
        e.flush()
        second = self.overlay.desk.send.call_args.kwargs
        self.assertEqual(second["axes"], 10)
        e.observe(self.key, "Marth", self.live, NEUTRAL)
        self.assertEqual(e.current(), (self.live[0], self.live[1], 127, self.live[3], -120, *self.live[5:]))
        self.ack(first, self.live)
        self.assertEqual(e.current()[4], -120)
        other = (*self.key[:2], 200, self.key[3])
        e.observe(other, "Marth", self.pad, self.live)
        self.ack(second, self.live)
        self.assertEqual(e.key, other)
        self.assertEqual(e.current(), self.pad)
        self.assertEqual(e.diagram.previous, self.live)

    def test_release_and_clear_are_immediate_and_work_in_the_narrow_sidebar(self):
        e = self.editor
        self.root.geometry("310x520+15000+15000")
        e.pack_forget()
        e.place(x=0, y=0, width=310)
        self.root.update_idletasks()
        for w in (*e.button_widgets.values(), *e.axis_fields, e.done_button, e.clear_button, e.literal_button):
            self.assertTrue(w.winfo_ismapped())
            x = w.winfo_rootx() - e.winfo_rootx()
            self.assertGreaterEqual(x, 0)
            self.assertLessEqual(x + w.winfo_width(), 310)
        e.release("L")
        self.assertEqual(e.current(), (0, *self.pad[1:]))
        sent = self.overlay.desk.send.call_count
        e.release("L")
        self.assertEqual(self.overlay.desk.send.call_count, sent)
        e.clear_button.invoke()
        self.assertEqual(e.current(), NEUTRAL)
        e.literal_button.invoke()
        self.overlay.desk.send.assert_called_with("literal_pad", owner=self.key[0], pid=245, frame=199, enabled=True)

    def test_illustrated_hits_follow_the_gamecube_face_and_both_sticks(self):
        diagram, editor = self.editor.diagram, self.editor
        editor.clear_button.invoke()
        centers = {"A": (422,151), "B": (370,178), "X": (470,141), "Y": (409,103),
                   "Start": (280,157), "Z": (442,72), "L": (124,68), "R": (412,46),
                   "Up": (202,230), "Down": (202,274), "Left": (182,253), "Right": (225,253)}
        for name, point in (*centers.items(), ("R", (481, 79))):
            x, y = map(round, diagram.xy(*point))
            diagram.event_generate("<ButtonPress-1>", x=x, y=y)
            self.assertEqual(editor.current()[0], BUTTONS[name], name)
            editor.clear_button.invoke()
        for i, point in enumerate(((161,121), (328,272))):
            x, y = map(round, diagram.xy(*point))
            diagram.event_generate("<ButtonPress-1>", x=x, y=y)
            sample = editor.current()[1+2*i:3+2*i]
            if i == 0:
                self.assertTrue(all(axis > 45 for axis in sample), sample)
            else:
                self.assertTrue(all(axis < -45 for axis in sample), sample)

    def test_new_held_and_released_buttons_have_distinct_fills(self):
        diagram = PadDiagram(self.root)
        self.addCleanup(diagram.destroy)
        diagram.layout(Mock(width=139, height=123))
        held = (sum(BUTTONS.values()), *NEUTRAL[1:])
        for current, previous, color in [(held, NEUTRAL, NEW_PRESS), (held, held, HELD), (NEUTRAL, held, "")]:
            diagram.show(0, "Marth", current, previous)
            ring, filled = ("#ffffff" if color else ""), bool(color)
            self.assertEqual([diagram.itemcget(i, "text") for i in diagram.find_all() if diagram.type(i) == "text"],
                             ["P1   Marth"])
            for name, shape in diagram.shapes.items():
                self.assertEqual(diagram.itemcget(shape, "outline"), ring)
                self.assertEqual(diagram.itemcget(shape, "fill"), color)
                self.assertEqual(diagram.itemcget(diagram.rims[name], "state"), "normal" if filled else "hidden")
            for name, shape in diagram.shoulders.items():
                self.assertEqual(diagram.itemcget(shape, "fill"), color)
            self.assertTrue(all(diagram.itemcget(bar, "state") == "hidden" for _, bar in diagram.bars))
            for name in diagram.labels:
                label = diagram.labels[name]
                self.assertEqual(diagram.type(label), "image")
                self.assertEqual(diagram.itemcget(label, "image"), str(diagram.glyphs[name][3 if filled else 2]))
                self.assertEqual(len(diagram.find_withtag("button-" + name)), 2)
        diagram.show(1, "Falco", (BUTTONS["A"] | BUTTONS["B"], *NEUTRAL[1:]), (BUTTONS["B"], *NEUTRAL[1:]))
        self.assertEqual(diagram.itemcget(diagram.shapes["A"], "fill"), NEW_PRESS)
        self.assertEqual(diagram.itemcget(diagram.shapes["B"], "fill"), HELD)
        diagram.show(1, "Falco", (BUTTONS["R"], 0, 0, 0, 0, 120, 0), NEUTRAL)
        self.assertEqual(diagram.itemcget(diagram.shoulders["R"], "fill"), NEW_PRESS)
        self.assertEqual(diagram.itemcget(diagram.shapes["Z"], "fill"), "")
        self.assertEqual(diagram.itemcget(diagram.shoulders["L"], "fill"), "")
        self.assertEqual(diagram.itemcget(diagram.bars[0][1], "state"), "normal")
        self.assertEqual(diagram.itemcget(diagram.bars[1][1], "state"), "hidden")

    def test_button_ink_centers_follow_the_shell_at_every_raster_size(self):
        centers = {"A": (422, 151.5), "B": (370, 178), "X": (471, 141), "Y": (409, 101.5),
                   "Z": (439.7, 69), "L": (68.5, 46), "R": (414, 46)}
        art = self.editor.diagram.art
        for width in art.WIDTHS:
            shell, _, _, marks = art.at(width)
            for name, (cx, cy) in centers.items():
                x, y, _, held = marks[name]
                # Flatten the dark ink onto white to measure the visible pixels
                # after alpha blending, on both legacy GIF and full-color Tk.
                sample = tk.PhotoImage(master=self.root, width=held.width(), height=held.height())
                sample.put("white", to=(0, 0, held.width(), held.height()))
                sample.tk.call(str(sample), "copy", str(held), "-compositingrule", "overlay")
                ink = [(xx, yy) for yy in range(sample.height()) for xx in range(sample.width())
                       if int(self.root.tk.splitlist(sample.get(xx, yy))[0]) < 164]
                self.assertTrue(ink, (name, width))
                xs, ys = zip(*ink)
                ink_x = x + (min(xs) + max(xs) + 1) / 2
                ink_y = y + (min(ys) + max(ys) + 1) / 2
                self.assertAlmostEqual(ink_x, (cx - 40) * width / art.WIDTH, delta=.85, msg=(name, width))
                self.assertAlmostEqual(ink_y, (cy - 36) * shell.height() / art.HEIGHT, delta=.85, msg=(name, width))

    def test_combat_timers_are_independent_and_pinned_to_the_bottom_picture_corners(self):
        cards = [FighterCard(self.root), FighterCard(self.root)]
        for card in cards:
            self.addCleanup(card.destroy)
        sample = PausedFighter(1, "Falco", "DamageFlyHi", 29, 3, 12)
        for width, height in ((1500, 738), (568, 376), (720, 440), (464, 300), (330, 180), (505, 481)):
            geoms = fit_fighter_cards(width, height)
            inputs = fit_cards(width, height)
            game_h = min(height, width * 3 // 4)
            for card, geom in zip(cards, geoms):
                card.show(sample, geom)
                self.root.update_idletasks()
                top = card.winfo_y()
                self.assertGreaterEqual(top, inputs[0][1] + inputs[0][3])
                self.assertEqual(top + card.winfo_height(), (height - game_h) // 2 + game_h - 5)
                if (width, height) == (568, 376):
                    self.assertTrue(geom[3])
                    self.assertLessEqual(card.winfo_height(), 20)
                self.assertEqual(card.itemcget("action", "text"), "DamageFlyHi")
                self.assertIn(card.itemcget("animation", "text"), ("Frame 29", "F29") if geom[3] else ("Frame 29",))
                self.assertEqual(card.itemcget("hitlag", "text"), "Hitlag")
                self.assertEqual(card.itemcget("hitstun", "text"), "Hitstun")
                self.assertIn("3f", card.itemcget("hitlag-remaining", "text"))
                self.assertIn("12f", card.itemcget("hitstun-remaining", "text"))
                for tag in ("action", "animation", "port", "hitlag-remaining", "hitstun-remaining"):
                    x0, y0, x1, y1 = card.bbox(tag)
                    self.assertGreaterEqual(x0, 0, (tag, geom))
                    self.assertLessEqual(x1, card.winfo_width(), (tag, geom))
                    self.assertGreaterEqual(y0, 0, (tag, geom))
                    self.assertLessEqual(y1, card.winfo_height(), (tag, geom))
            left = cards[0].winfo_x()
            self.assertEqual(left, inputs[0][0])
            self.assertEqual(cards[1].winfo_x() + cards[1].winfo_width(), inputs[1][0] + inputs[1][2])
            self.assertLess(cards[0].winfo_x() + cards[0].winfo_width(), cards[1].winfo_x())
        cards[0].show(PausedFighter(0, "Marth", "PassiveStandF", 4, 0, 0), fit_fighter_cards(800, 600)[0])
        self.assertEqual(cards[0].itemcget("tech", "text"), "Tech roll forward")
        self.assertFalse(cards[0].find_withtag("hitstun"))
        self.assertFalse(cards[0].find_withtag("hitlag"))
        for card in cards:
            card.hide()
            self.assertFalse(card.place_info())

    def test_frozen_viewport_badge_fits_between_both_inputs(self):
        badge = FreezeBadge(self.root)
        self.addCleanup(badge.destroy)
        for width, height in ((803, 420), (590, 300), (450, 220), (325, 180)):
            badge.show("frozen", width, height)
            (x, _, w, _), (x2, _, _, _) = fit_cards(width, height)
            placement = badge.place_info()
            self.assertLessEqual(x + w, int(placement["x"]))
            self.assertLessEqual(int(placement["x"]) + int(placement["width"]), x2)
            if height >= 300:
                self.assertIn("Frame frozen", [badge.itemcget(i, "text") for i in badge.find_all() if badge.type(i) == "text"])
        badge.show(None, 803, 420)
        self.assertFalse(badge.place_info())

    def test_action_countdown_fits_beside_both_combat_timers(self):
        card = FighterCard(self.root)
        self.addCleanup(card.destroy)
        sample = PausedFighter(1, "Marth", "DamageFlyTop", 1, 3, 36, state_left=41, animation_left=59)
        for width, height in ((1500, 738), (940, 520), (568, 376), (330, 180)):
            card.show(sample, fit_fighter_cards(width, height)[0])
            self.root.update_idletasks()
            self.assertIn("41f", card.itemcget("state-remaining", "text"))
            self.assertFalse(card.find_withtag("anim-remaining"))
            self.assertGreaterEqual(card.winfo_y(), sum(fit_cards(width, height)[0][1::2]))
            for key in ("state", "hitlag", "hitstun"):
                x0, y0, x1, y1 = card.bbox(key + "-remaining")
                self.assertGreaterEqual(x0, card.bbox(key)[2] - 1)
                self.assertLessEqual(x1, card.winfo_width())
                self.assertLessEqual(y1, card.winfo_height())

    def test_invalid_axis_never_applies_or_pins_the_editor_to_an_old_frame(self):
        e = self.editor
        e.axes[2].set("300")
        self.assertEqual(e.current(), self.pad)
        self.assertEqual(e.axes[2].get(), "300")
        e.finish_axis(2)
        self.assertEqual(e.axes[2].get(), str(self.pad[3]))
        e.axes[2].set("100")
        other = ("test-replay", 245, 200, 2)
        e.observe(other, "Marth", NEUTRAL, self.pad, editable=False)
        e.flush()
        self.overlay.desk.send.assert_not_called()
        self.assertEqual(e.current(), NEUTRAL)
        self.assertTrue(e.clear_button.instate(["disabled"]))
