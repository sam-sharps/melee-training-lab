import unittest
from unittest.mock import Mock

try:
    import _tkinter
    import tkinter as tk
    from tkinter import ttk
    from trainer_ui import PracticePane, TrainerApp
except ModuleNotFoundError as exc:
    if exc.name not in ("tkinter", "_tkinter"):
        raise
    tk = None


@unittest.skipUnless(tk, "Python/Tk unavailable")
class PracticeControlsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(str(exc)) from exc
        cls.root.withdraw()
        cls.root.attributes("-alpha", 0)
        cls.root.geometry("772x520+15000+15000")
        cls.root.deiconify()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def setUp(self):
        self.app = Mock(root=self.root, font=("Segoe UI", 10), pending=0,
                        transition=None, pending_selection=None)
        TrainerApp.style(self.app)
        stage = ttk.Frame(self.root)
        stage.place(x=0, y=0, relheight=1, width=462)
        self.addCleanup(stage.destroy)
        self.app.sidebar = ttk.Frame(self.root)
        self.app.sidebar.place(x=462, y=0, relheight=1, width=310)
        self.addCleanup(self.app.sidebar.destroy)
        TrainerApp.build_sidebar(self.app)
        self.app.show_panel.side_effect = lambda name: TrainerApp.show_panel(self.app, name)
        screen = tk.Canvas(stage, width=1, height=1)
        screen.pack(fill="both", expand=True)
        self.pane = self.app.practice = PracticePane(stage, self.app, screen, self.app.panel_pages["tools"])
        self.pane.pack(fill="x")
        self.app.show_panel("library")
        self.row = dict(id="recorded", path="original.slp", marker=900, first_frame=-123,
                        last_frame=3000, kind="bookmark", notes="Watch the jump.")
        self.engine = dict(running=True, ready=True, seeking=False, presentation_ready=True,
                           frame=550, participants=[dict(port=0, character="Captain Falcon"),
                                                   dict(port=3, character="Ice Climbers")])
        self.state = dict(settings=dict(port=0, lead_seconds=6, takeover_offset=-3, end_offset=3,
                                        lookback_seconds=30, loop=False), catalog={}, slots=[])
        self.show()

    def test_all_tools_returns_to_visible_controls_with_and_without_a_scrollbar(self):
        self.addCleanup(self.root.geometry, self.root.geometry())
        self.app.show_panel("tools")
        p = self.pane
        for height in (910, 520):
            self.root.geometry(f"772x{height}+15000+15000")
            self.pump()
            for key in p.tool_links:
                with self.subTest(height=height, tool=key):
                    p.show_tool(key)
                    self.pump()
                    self.assertTrue(p.back_to_tools.winfo_viewable())
                    p.back_to_tools.invoke()
                    self.pump()
                    self.assertTrue(p.input_buttons[0].winfo_viewable())
                    self.assertTrue(p.tool_pages["home"][1].winfo_viewable())

    def pump(self):
        self.root.update_idletasks()
        # Alternate geometry and native window events. Older Aqua Tk produces
        # continuous paint events for our transparent test window.
        for _ in range(40):
            idle = self.root.tk.dooneevent(_tkinter.IDLE_EVENTS | _tkinter.DONT_WAIT)
            window = self.root.tk.dooneevent(_tkinter.WINDOW_EVENTS | _tkinter.DONT_WAIT)
            if not (idle or window):
                break

    def test_paused_stats_do_not_take_height_from_the_match(self):
        self.show(paused=False)
        playing_height = self.pane.screen.winfo_height()
        self.show(paused=True, frame_mode=True, fighters=[dict(port=0), dict(port=3)])
        self.assertEqual(self.pane.screen.winfo_height(), playing_height)
        self.assertFalse(self.pane.feedback.winfo_ismapped())

    def test_play_pause_takeover_and_edits_preserve_viewport_and_button_bounds(self):
        pane = self.pane
        transport = pane.pause_button.master
        shortcuts = pane.frame_button.master
        fighters = [dict(port=0), dict(port=3)]
        buttons = (pane.pause_button, pane.speed_button, pane.edits_button, pane.set_start_button,
                   pane.set_end_button, pane.back_button, pane.step_button, pane.frame_button,
                   pane.retry_button, *pane.fighters.values(), pane.replay_button, pane.fork_button)

        def bounds():
            return [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height())
                    for w in (pane.screen, pane.clip_timeline, *buttons)]

        # Find the natural width of an unwrapped transport, including its padding.
        clock = transport.grid_slaves(row=1, column=2)[0]
        primary_width = (transport.columnconfigure(0, "minsize") + pane.clip_options.winfo_reqwidth()
                         + clock.winfo_reqwidth() + 5)
        wrap_at = primary_width + shortcuts.winfo_reqwidth() + 5
        self.addCleanup(self.root.geometry, self.root.geometry())
        for width, shortcut_row in ((primary_width - 1, 3), (primary_width + 1, 2),
                                    (wrap_at - 1, 2), (wrap_at + 1, 1), (wrap_at + 300, 1)):
            self.root.geometry(f"{width + 310}x520+15000+15000")
            pane.screen.master.place_configure(width=width)
            self.app.sidebar.place_configure(x=width)
            self.show(paused=True, armed_port=0, fighters=fighters)
            expected = bounds()
            with self.subTest(width=width):
                self.assertEqual(pane.screen.winfo_width(), width)
                self.assertEqual(shortcuts.grid_info()["row"], shortcut_row)
            for changes in (dict(armed_port=0), dict(paused=True, frame_mode=True),
                            dict(paused=True, frame_mode=True, takeover=3, modified_attempt=True),
                            dict(armed_port=3, replay_muted=8), dict(replay_muted=9),
                            dict(paused=True, armed_port=0)):
                with self.subTest(width=width, changes=changes):
                    self.show(fighters=fighters, **changes)
                    self.assertEqual(bounds(), expected)
                    for button in buttons:
                        self.visible_across(button)

    def test_start_icon_always_identifies_the_physical_start_action(self):
        p = self.pane
        for paused, frozen, target in ((False, False, p.frame_button), (True, True, p.frame_button),
                                       (True, False, p.pause_button)):
            self.show(paused=paused, frame_mode=frozen)
            self.assertEqual(target.tk.splitlist(target.cget("image")), (str(p.shortcut_icons["start"]),))
            other = p.frame_button if target is p.pause_button else p.pause_button
            self.assertFalse(other.tk.splitlist(other.cget("image")))
            self.assertNotIn("↑", str(p.frame_button.cget("text")))

    def test_refresh_during_a_frame_mode_click_keeps_the_pointer_press(self):
        button = self.pane.frame_button
        self.show(paused=True, frame_mode=False)
        button.state(["pressed"])
        self.show(paused=True, frame_mode=False)
        self.assertTrue(button.instate(["pressed", "!selected"]))
        button.state(["!pressed"])
        self.show(paused=True, frame_mode=True)
        self.assertTrue(button.instate(["!pressed", "selected"]))

    def test_fighter_selector_arms_the_displayed_game_only(self):
        p = self.pane
        self.app.state = self.state.copy()
        self.row.update(port=3, player="Ice Climbers", opponent_port=0, opponent="Captain Falcon")
        self.app.transition = ("enter", self.row["id"])
        p.prepare_selection(self.row, self.state["settings"], self.row["first_frame"], 550)
        self.assertEqual([0, 3], list(p.fighters))
        self.assertTrue(p.fighters[3].instate(["disabled"]))
        p.choose_control(3)
        self.app.send.assert_not_called()
        self.app.transition = None
        self.show(armed_port=0, paused=True)
        p.fighters[3].invoke()
        self.app.send.assert_called_once_with("control", port=3)

    def test_replay_inputs_menu_targets_each_port_at_the_current_situation(self):
        p = self.pane
        self.show(pid=71, armed_port=3, paused=True, replay_muted=0)
        self.assertTrue(p.replay_button.instate(["!disabled"]))
        self.assertEqual([p.replay_menu.entrycget(i, "label") for i in (0, 1)],
                         ["Captain Falcon · P1", "Ice Climbers · P4"])
        self.assertTrue(all(v.get() for v in p.replay_inputs.values()))
        self.show(pid=71, armed_port=-1, takeover=3, paused=True, replay_muted=0)
        self.assertFalse(p.replay_inputs[3].get())
        self.assertTrue(p.replay_inputs[0].get())
        self.show(pid=71, armed_port=3, paused=True, replay_muted=0)
        p.replay_menu.invoke(1)
        self.app.send.assert_called_once_with("replay_input", id="recorded", pid=71, port=3, enabled=False)
        self.show(pid=71, armed_port=3, paused=True, replay_muted=8)
        self.assertEqual(p.replay_button.cget("text"), "P4 replay off")
        self.assertTrue(p.replay_inputs[0].get())
        self.assertFalse(p.replay_inputs[3].get())
        self.visible_across(p.replay_button)
        p.replay_menu.invoke(1)
        self.app.send.assert_called_with("replay_input", id="recorded", pid=71, port=3, enabled=True)
        self.show(pid=71, replay_muted=9)
        self.assertIn("Both replays off", p.replay_button.cget("text"))
        self.assertTrue(p.fighters[0].instate(["!disabled"]))
        self.show(pid=71, seeking=True, replay_muted=0)
        self.assertTrue(p.replay_button.instate(["disabled"]))
        self.show(pid=71, recording=True, replay_muted=0)
        self.assertTrue(p.replay_button.instate(["disabled"]))
        self.row = dict(id="drill", kind="drill", marker=0)
        self.show(pid=71, replay_muted=0)
        self.assertFalse(p.replay_button.winfo_ismapped())

    def show(self, **engine):
        self.pane.display(dict(self.state, engine=dict(self.engine, situation=self.row, **engine)))
        self.pump()

    def visible_across(self, widget, parent=None):
        parent = parent or self.pane
        self.assertTrue(widget.winfo_ismapped(), str(widget))
        x = widget.winfo_rootx() - parent.winfo_rootx()
        self.assertGreaterEqual(x, 0, str(widget))
        self.assertLessEqual(x + widget.winfo_width(), parent.winfo_width(), str(widget))

    def test_narrow_window_wraps_frame_controls_before_clip_controls_overlap(self):
        pane = self.pane
        self.pump()
        self.assertGreaterEqual(pane.step_button.winfo_rooty(),
                                pane.set_start_button.winfo_rooty() + pane.set_start_button.winfo_height())
        for widget in (pane.pause_button, pane.speed_button, pane.set_start_button, pane.set_end_button, pane.back_button,
                       pane.step_button, pane.frame_button, pane.retry_button):
            self.visible_across(widget)

    def test_only_named_variations_offer_an_in_place_save(self):
        pane = self.pane
        self.app.form = None
        self.show(modified_attempt=True, situation_id=self.row["id"], pid=12)
        self.assertFalse(pane.save_changes_button.winfo_ismapped())
        self.visible_across(pane.fork_button)
        self.row = dict(self.row, id="jump", asset="jump-tape", kind="version")
        self.show(modified_attempt=False, situation_id="jump", pid=12)
        self.visible_across(pane.save_changes_button)
        self.visible_across(pane.fork_button)
        self.assertTrue(pane.save_changes_button.instate(["disabled"]))
        self.show(modified_attempt=True, situation_id="jump", pid=12)
        pane.save_changes_button.invoke()
        pane.save_changes()
        self.app.send.assert_called_once_with("save_changes", target="game", id="jump", asset="jump-tape", pid=12)

    def test_start_here_uses_the_displayed_frame_without_a_seek(self):
        pane = self.pane
        self.show(paused=True, frame_mode=True)
        pane.clip_timeline.set_position(551)
        end = pane.clip_timeline.end
        pane.set_start_button.invoke()
        self.app.send.assert_called_once_with("clip_range", id="recorded", target="game", start=551, end=end)
        self.assertEqual((pane.clip_timeline.frame, pane.clip_timeline.start), (551, 551))
        self.app.send.reset_mock()
        pane.set_start_button.invoke()
        self.app.send.assert_not_called()
        self.show(frame=self.row["last_frame"] + 1, paused=True)
        self.assertTrue(pane.set_start_button.instate(["disabled"]))

    def test_watch_arm_and_takeover_show_actual_state_and_guard_duplicate_commands(self):
        p = self.pane
        self.assertEqual(-1, p.control_choice.get())
        p.choose_control(None)
        self.app.send.assert_not_called()
        p.fighters[3].invoke()
        self.app.send.assert_called_once_with("control", port=3)
        self.show(armed_port=3, paused=True)
        self.assertTrue(p.fighters[3].instate(["selected"]))
        self.assertIn("Resume", p.feedback.cget("text"))
        p.fighters[3].invoke()
        self.assertEqual(self.app.send.call_count, 1)
        self.show(takeover=3)
        self.assertIn("Playing", p.fighters[3].cget("text"))
        self.assertFalse(p.feedback.winfo_ismapped())
        for button in (*p.fighters.values(), p.fork_button):
            self.visible_across(button)
        self.visible_across(p.tools_toggle, self.app.sidebar)
        self.show(seeking=True)
        self.assertTrue(all(b.instate(["disabled"]) for b in (*p.fighters.values(),
                                                              p.retry_button, p.step_button)))
        self.show(recording=True, slot=2)
        self.assertIn("slot 2", p.feedback.cget("text"))
        self.assertEqual(-2, p.control_choice.get())
        p.toggle_tools()
        p.show_tool("opponent")
        p.opponent_page.set("loops")
        p.switch_opponent_page()
        self.assertTrue(p.slot_box.instate(["disabled"]))
        p.choose_control(None)
        self.app.send.assert_called_with("control", port=None)

    def test_drill_feedback_and_recorded_tools_follow_the_selected_situation(self):
        p = self.pane
        for _ in range(20):
            self.pump()
            if p.screen.winfo_height() > 1:
                break
        self.assertGreater(p.screen.winfo_height(), 1)
        game_size = (p.screen.winfo_width(), p.screen.winfo_height())
        p.toggle_tools()
        self.pump()
        self.app.show_panel.assert_called_with("tools")
        self.assertEqual((p.screen.winfo_width(), p.screen.winfo_height()), game_size)
        self.assertEqual(p.tool, "home")
        self.assertEqual(set(p.tool_links), {"opponent", "timing", "setup", "live"})
        self.visible_across(p.box_toggle, p.tool_pages["home"][1])
        p.tool_links["timing"][0].event_generate("<Button-1>")
        self.pump()
        self.assertEqual(p.tool, "timing")
        self.assertTrue(p.timing_widgets["lookback_seconds"][1].winfo_ismapped())
        self.assertFalse(p.timing_widgets["end_offset"][1].winfo_ismapped())
        self.row = dict(self.row, id="drill", kind="drill", path=None)
        self.show(drill_feedback="3 consecutive dash reversals")
        self.assertTrue(p.feedback.winfo_ismapped())
        self.assertIn("3 consecutive", p.feedback.cget("text"))
        self.assertEqual(p.takeover_label.cget("text"), "Drill timing")
        self.assertFalse(p.timing_widgets["lookback_seconds"][1].winfo_ismapped())
        self.assertTrue(p.timing_widgets["end_offset"][1].instate(["disabled"]))
        self.state["settings"]["loop"] = True
        self.show()
        self.assertTrue(p.timing_widgets["end_offset"][1].instate(["!disabled"]))
        for key, widget in (("timing", p.timed_btn), ("opponent", p.reset_reactions), ("setup", p.damage_btn)):
            p.show_tool(key)
            self.pump()
            self.visible_across(widget, p.tool_pages[key][1])
        p.back_to_tools.invoke()
        self.pump()
        self.assertEqual(p.tool, "home")
        p.show_tool("opponent")
        p.opponent_page.set("loops")
        p.switch_opponent_page()
        self.pump()
        for button in (p.rec_btn, p.clear_slot_btn, p.play_slot_btn):
            self.visible_across(button, p.tool_pages["opponent"][1])
        # A short inspector scrolls independently from the game.
        self.app.sidebar.place_configure(height=200, relheight=0)
        self.pump()
        canvas = p.tool_pages["opponent"][1]
        p.weight_btn.event_generate("<MouseWheel>", delta=-120)
        self.pump()
        self.assertGreater(canvas.yview()[0], 0)
        p.show_tool("live")
        self.pump()
        self.assertEqual(p.tool_title.cget("text"), "Fighter data")
        self.show(fighters=[dict(port=0), dict(port=3)])
        self.assertEqual(p.live.grid_slaves(row=0, column=1)[0].cget("text"), "Captain Falcon · P1")
        self.assertEqual(p.live.grid_slaves(row=0, column=2)[0].cget("text"), "Ice Climbers · P4")
        p.show_tool("setup")
        self.pump()
        self.assertFalse(p.del_btn.winfo_ismapped())
        p.edit_notes()
        self.app.show_panel.assert_called_with("library")
        self.app.note_editor.focus_set.assert_called_once()

    def test_choose_either_fighter_for_editing_without_controller_overlay(self):
        p = self.pane
        self.app.input_overlay.enabled.get.return_value = False
        p.toggle_tools()
        self.pump()
        for button, (port, name) in zip(p.input_buttons, p.fighter_labels):
            self.visible_across(button, p.tool_pages["home"][1])
            self.assertIn(name, button["text"])
            button.invoke()
            self.app.input_overlay.open_editor.assert_called_with(port)
        self.app.input_overlay.open_editor.assert_called_with(3)
        self.show(seeking=True)
        self.assertTrue(all(b.instate(["disabled"]) for b in p.input_buttons))

    def test_rapid_toggles_alternate_until_the_game_acknowledges_them(self):
        p = self.pane
        self.show(paused=True, ack=37, issued=37)
        self.app.send.reset_mock()
        p.transport("toggle_pause")
        p.transport("toggle_pause")
        p.transport("toggle_pause")
        self.app.pending = 0
        self.show(paused=True, ack=37, issued=40)
        self.assertFalse(p.paused())
        p.transport("toggle_pause")
        self.show(paused=False, ack=40, issued=41)
        self.assertTrue(p.paused())
        self.show(paused=True, ack=41, issued=41)
        self.assertIsNone(p.play_intent)
        self.assertEqual([c.args[0] for c in self.app.send.call_args_list], ["resume", "pause"] * 2)

    def test_play_immediately_after_scrubbing_uses_the_new_target(self):
        p = self.pane
        self.show(paused=False)
        self.app.send.reset_mock()
        p.clip_scrub(732, "begin")
        p.clip_scrub(742, "commit")
        self.assertTrue(p.paused())
        p.transport("toggle_pause")
        self.assertFalse(p.paused())
        actions = [(c.args[0], c.kwargs.get("frame")) for c in self.app.send.call_args_list]
        self.assertEqual(actions, [("pause", None), ("seek", 742), ("resume", None)])
        p.transport("toggle_pause")
        self.app.send.assert_called_with("pause")

    def test_timed_restart_uses_exact_playhead_and_confirms_discarding_edits(self):
        p = self.pane
        self.show(pid=24, paused=True)
        p.toggle_tools()
        p.show_tool("timing")
        p.clip_timeline.set_position(583)
        p.point_controls["input_unlock"][1][1].invoke()
        self.app.send.assert_called_with("input_window", id="recorded", pid=24, point="input_unlock", frame=583)
        p.lock_here.invoke()
        self.app.send.assert_called_with("input_window", id="recorded", pid=24, point="both", frame=583)
        self.state["settings"].update(input_unlock=583, force_at=583)
        self.show(pid=24, paused=True)
        p.point_controls["force_at"][1][2].invoke()
        self.app.send.assert_called_with("input_window", id="recorded", pid=24, point="force_at", delta=1)
        p.point_controls["input_unlock"][1][3].invoke()
        self.app.send.assert_called_with("input_window", id="recorded", pid=24, point="input_unlock", frame=None)
        self.app.send.reset_mock()
        self.show(pid=24, paused=True, modified_attempt=True)
        p.timed_btn.invoke()
        self.app.send.assert_not_called()
        self.app.confirm.call_args.args[-1]()
        self.app.send.assert_called_once_with("practice", target="game", id="recorded", pid=24)

    def test_recorded_responses_show_duration_and_skip_zero_weight_slots(self):
        p = self.pane
        self.state.update(slots=[2], slot_frames={2: 60}, weights={"2": 0})
        self.state["settings"].update(slot=2)
        self.show(pid=24)
        p.toggle_tools()
        p.show_tool("opponent")
        p.opponent_page.set("loops")
        p.switch_opponent_page()
        self.assertIn("60f", p.slot_summary.cget("text"))
        self.assertTrue(p.random_btn.instate(["disabled"]))
        self.assertTrue(p.play_slot_btn.instate(["!disabled"]))
        p.mode.set("Repeat a random loop")
        p.choose_mode(None)
        self.app.send.assert_not_called()
        self.state["weights"]["2"] = 1
        self.show(pid=24)
        self.assertTrue(p.random_btn.instate(["!disabled"]))
        p.random_btn.invoke()
        self.assertEqual(self.app.send.call_args_list[-2].kwargs, {"opponent_mode": "random"})
        self.app.send.assert_called_with("practice", target="game", id="recorded", pid=24)

    def test_opponent_recordings_are_deduplicated_by_port_identity_and_retry_draws_again(self):
        p = self.pane
        self.state["versions"] = [
            dict(id="recorded", title="Original"),
            dict(id="solution", title="Solution"),
            dict(id="cover", title="Low recovery"),
        ]
        self.show(pid=24)
        p.toggle_tools()
        p.show_tool("opponent")
        self.show(pid=24)
        self.app.send.assert_called_once_with("opponent_matrix", id="recorded")
        self.state["recording_matrix"] = dict(id="recorded", versions=[
            dict(entry, recordings={"0": player * 64, "3": opponent * 64})
            for entry, (player, opponent) in zip(self.state["versions"], (("a", "b"), ("c", "b"), ("c", "d")))
        ])
        self.show(pid=24)
        self.assertEqual(list(p.track_checks), ["b" * 64, "d" * 64])
        self.assertTrue(p.track_checks["b"*64][0].get())
        row = p.track_checks["b"*64][1].master
        label = row.grid_slaves(row=0, column=1)[0]
        self.assertIn("Original", label["text"])
        self.assertIn("Solution", label["text"])
        self.assertGreater(label.winfo_width(), 130)
        self.assertIn("Ice Climbers", p.opponent_label.cget("text"))
        self.assertIn("Captain Falcon", p.opponent_restart.cget("text"))
        p.track_checks["d"*64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=["b"*64, "d"*64])
        p.track_checks["b"*64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=["d"*64])
        p.track_checks["d"*64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=[])
        self.assertTrue(p.track_checks["b"*64][0].get())
        p.opponent_restart.invoke()
        self.app.send.assert_called_with("practice", target="game", id="recorded", pid=24)
        self.state.update(slots=[3])
        self.show(pid=24, opponent_active=True, response_slot=3, opponent_track_title="Low recovery")
        self.assertIn("Low recovery", p.opponent_status.cget("text"))
        self.assertIn("Loop 3 active", p.opponent_status.cget("text"))
        self.state.update(slots=[])
        self.show(pid=24, opponent_active=True, response_slot=3, opponent_track_title="Low recovery")
        self.assertIn("Slot 3 is empty", p.opponent_status.cget("text"))
        self.state["settings"]["port"] = 3
        self.show(pid=24)
        self.assertEqual(list(p.track_checks), ["a" * 64, "c" * 64])
        self.assertIn("Captain Falcon", p.opponent_label.cget("text"))

    def test_start_reaction_at_exact_displayed_frame_independent_of_takeover_gate(self):
        p = self.pane
        self.show(pid=24, paused=True)
        p.toggle_tools()
        p.show_tool("opponent")
        self.pump()
        self.assertEqual(p.start_box.current(), 0)
        p.clip_timeline.set_position(583)
        p.frame_trigger.invoke()
        self.app.send.assert_called_with("settings", opponent_start="frame", opponent_frame=583)
        p.start_box.current(1)
        p.start_box.event_generate("<<ComboboxSelected>>")
        self.app.send.assert_called_with("settings", opponent_start="clip")
        p.start_box.current(0)
        p.start_box.event_generate("<<ComboboxSelected>>")
        self.app.send.assert_called_with("settings", opponent_start="input")
        self.assertEqual(self.state["settings"]["takeover_offset"], -3)

    def test_clear_and_cancel_short_loops_are_distinct_and_guarded(self):
        p = self.pane
        self.state.update(slots=[2], slot_frames={2: 60})
        self.state["settings"].update(slot=2)
        self.show(pid=24)
        p.toggle_tools()
        p.show_tool("opponent")
        p.opponent_page.set("loops")
        p.switch_opponent_page()
        self.pump()
        p.clear_slot_btn.invoke()
        self.app.send.assert_not_called()
        self.app.confirm.call_args.args[-1]()
        self.app.send.assert_called_once_with("clear_slot", slot=2, id="recorded", pid=24)
        self.show(pid=24, recording=True, slot=2)
        self.assertFalse(p.clear_slot_btn.winfo_ismapped())
        self.visible_across(p.cancel_record_btn, p.tool_pages["opponent"][1])
        p.cancel_record_btn.invoke()
        self.app.send.assert_called_with("cancel_record")

    def test_debug_accuracy_only_warns_about_a_verified_unmodified_frame(self):
        p = self.pane
        self.app.mode = "practice"
        self.app.input_overlay.visible = False
        self.show(pid=24, paused=True)
        TrainerApp.show_replay_accuracy(self.app)
        self.assertEqual(p.tool, "sync")
        self.assertNotIn("sync", p.tool_links)
        self.assertTrue(p.resync.get())
        mismatch = dict(frame=543, port=3, field="x", expected=23, actual=24)
        source = [dict(port=3, x=23, y=2)]
        options = dict(fidelity_report=dict(status="diverged", first_divergence=mismatch),
                       paused=True, source_fighters=source, fighters=[dict(port=3, x=24, y=2)])
        self.show(**options)
        self.assertIn("543", p.feedback["text"])
        self.assertIn("P4", p.accuracy_hint["text"])
        for overrides in (dict(modified_attempt=True), dict(opponent_active=True), dict(frame=541),
                          dict(source_fighters=[]), dict(takeover=0), dict(replay_muted=1),
                          dict(fidelity_report=dict(status="incomplete"))):
            self.show(**{**options, **overrides})
            self.assertFalse(p.feedback.winfo_ismapped())
        self.state["settings"]["resync"] = False
        self.show(pid=24, paused=True, resync_active=True, assisted=True, corrections=2)
        self.assertIn("2 fighter adjustments", p.diag["text"])
        self.assertTrue(p.reload_btn.winfo_ismapped())
        p.reload_btn.invoke()
        self.app.send.assert_called_with("reload_corrections", id="recorded", pid=24)
