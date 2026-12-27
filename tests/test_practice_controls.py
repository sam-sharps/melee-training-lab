"""Playback controls and fighter choice under the game."""

from desk import PracticeTestCase, tk


class PracticeControlsTests(PracticeTestCase):
    def test_paused_stats_do_not_take_height_from_the_match(self):
        self.show(paused=False)
        playing_height = self.pane.screen.winfo_height()
        self.show(paused=True, frame_mode=True, fighters=[dict(port=0), dict(port=3)])
        self.assertEqual(self.pane.screen.winfo_height(), playing_height)
        self.assertFalse(self.pane.feedback.winfo_ismapped())

    def test_play_pause_takeover_and_edits_preserve_viewport_and_button_bounds(self):
        pane = self.pane
        fighters = [dict(port=0), dict(port=3)]
        buttons = (pane.pause_button, pane.speed_button, pane.edits_button, pane.set_start_button,
                   pane.set_end_button, pane.back_button, pane.step_button, pane.retry_button,
                   *pane.fighters.values(), pane.replay_button, pane.fork_button)

        def bounds():
            return [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height())
                    for w in (pane.screen, pane.clip_timeline, *buttons)]

        # Find the natural width of an unwrapped transport, including its padding.
        primary = pane.pause_button.winfo_reqwidth() + 8 + sum(
            w.winfo_reqwidth() + 5 for w in (pane.clip_options, pane.clock)) - 5
        wrap_at = primary + pane.shortcuts.winfo_reqwidth() + 5
        window = self.window.winfo_width() - pane.winfo_width()
        self.app.sidebar_width = self.app.body.winfo_width() - self.app.body.sashpos(0)
        for width, shortcut_row in ((primary + 1, 2), (wrap_at - 1, 2), (wrap_at + 1, 1), (wrap_at + 300, 1)):
            self.resize(f"{width + window}x520")
            self.pump()
            self.show(paused=True, armed_port=0, fighters=fighters)
            expected = bounds()
            with self.subTest(width=width):
                self.assertEqual(pane.winfo_width(), width)
                self.assertEqual(pane.shortcuts.grid_info()["row"], shortcut_row)
            for changes in (dict(armed_port=0), dict(paused=True, frame_mode=True),
                            dict(paused=True, frame_mode=True, takeover=3, modified_attempt=True),
                            dict(armed_port=3, replay_muted=8), dict(replay_muted=9),
                            dict(paused=True, armed_port=0)):
                with self.subTest(width=width, changes=changes):
                    self.show(fighters=fighters, **changes)
                    self.assertEqual(bounds(), expected)
                    for button in buttons:
                        self.visible_across(button, pane)

    def test_the_start_icon_stays_on_the_one_button_the_controller_start_mirrors(self):
        button = self.pane.pause_button
        for paused, label in ((False, "Pause"), (True, "Play")):
            self.show(paused=paused, frame_mode=paused)
            self.assertEqual(button["text"], label)
            self.assertEqual(button.tk.splitlist(button.cget("image")), (str(self.pane.shortcut_icons["start"]),))

    def test_fighter_selector_arms_the_displayed_game_only(self):
        p = self.pane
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
        self.assertEqual(self.labels(p.replay_menu), ["Captain Falcon · P1", "Ice Climbers · P4"])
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
        self.visible_across(p.replay_button, p)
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

    def test_narrow_window_wraps_frame_controls_before_clip_controls_overlap(self):
        pane = self.pane
        self.assertGreaterEqual(pane.set_start_button.winfo_rooty(),
                                pane.step_button.winfo_rooty() + pane.step_button.winfo_height())
        for widget in (pane.pause_button, pane.speed_button, pane.set_start_button, pane.set_end_button,
                       pane.back_button, pane.step_button, pane.retry_button):
            self.visible_across(widget, pane)

    def test_only_named_variations_offer_an_in_place_save(self):
        pane = self.pane
        self.show(modified_attempt=True, pid=12)
        self.assertFalse(pane.save_changes_button.winfo_ismapped())
        self.visible_across(pane.fork_button, pane)
        self.row = dict(self.row, id="jump", asset="jump-tape", kind="version")
        self.show(modified_attempt=False, pid=12)
        self.visible_across(pane.save_changes_button, pane)
        self.visible_across(pane.fork_button, pane)
        self.assertTrue(pane.save_changes_button.instate(["disabled"]))
        self.show(modified_attempt=True, pid=12)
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
            self.visible_across(button, p)
        self.show(seeking=True)
        self.assertTrue(all(b.instate(["disabled"]) for b in (*p.fighters.values(), p.retry_button, p.step_button)))
        self.show(recording=True, slot=2)
        self.assertIn("slot 2", p.feedback.cget("text"))
        self.assertEqual(-2, p.control_choice.get())
        self.open_tool("opponent", "loops")
        self.assertTrue(self.tools.opponent.loops.slot_box.instate(["disabled"]))
        p.choose_control(None)
        self.app.send.assert_called_with("control", port=None)

    def test_rapid_toggles_alternate_until_the_game_acknowledges_them(self):
        p = self.pane
        self.show(paused=True, ack=37, issued=37)
        for _ in range(3):
            p.transport("toggle_pause")
        self.show(paused=True, ack=37, issued=40)
        self.assertFalse(p.paused())
        p.transport("toggle_pause")
        self.show(paused=False, ack=40, issued=41)
        self.assertTrue(p.paused())
        self.show(paused=True, ack=41, issued=41)
        self.assertIsNone(p.play_intent)
        self.assertEqual([action for action, _ in self.sent()], ["resume", "pause"] * 2)

    def test_play_immediately_after_scrubbing_uses_the_new_target(self):
        p = self.pane
        self.show(paused=False)
        p.clip_scrub(732, "begin")
        p.clip_scrub(742, "commit")
        self.assertTrue(p.paused())
        p.transport("toggle_pause")
        self.assertFalse(p.paused())
        self.assertEqual([(action, params.get("frame")) for action, params in self.sent()],
                         [("pause", None), ("seek", 742), ("resume", None)])
        p.transport("toggle_pause")
        self.app.send.assert_called_with("pause")

    def test_arrow_keys_step_from_the_game_but_leave_typing_and_a_backlog_alone(self):
        self.show(paused=True, frame_mode=True)
        event = tk.Event()
        event.state = 0
        event.widget = self.app.library.search_entry
        self.assertIsNone(self.app.step_key(event, "step"))
        event.widget = self.app.player.canvas
        self.assertEqual(self.app.step_key(event, "step"), "break")
        self.assertEqual(self.app.step_key(event, "backstep"), "break")
        event.state = 0x1
        self.app.step_key(event, "step")
        event.state, self.app.pending = 0, 3
        self.app.step_key(event, "step")
        self.assertEqual([action for action, _ in self.sent()], ["step", "backstep"])

    def test_messages_never_cover_a_control_or_move_the_game(self):
        self.resize("1120x760")
        self.pump()
        controls = (self.pane, self.app.details.notes.widget, self.app.library.organize_button)
        bounds = [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height()) for w in controls]
        self.app.notify("Saved “Early aerial”")
        self.pump()
        strip = self.app.status_strip
        self.assertTrue(strip.winfo_ismapped())
        self.assertEqual(bounds, [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height())
                                  for w in controls])
        self.assertGreaterEqual(strip.winfo_rootx(), self.pane.winfo_rootx() + self.pane.winfo_width())
        for widget in controls[1:]:
            self.assertLessEqual(widget.winfo_rooty() + widget.winfo_height(), strip.winfo_rooty())

    def test_a_single_step_never_looks_like_playback(self):
        for engine in (dict(paused=True, frame_mode=True), dict(paused=False, frame_mode=True, seeking=True)):
            self.pane.state = dict(self.pane.state, engine=dict(self.pane.state.get("engine", {}), **engine))
            self.assertTrue(self.pane.paused())
        self.pane.state = dict(self.pane.state, engine=dict(self.pane.state["engine"], paused=False, frame_mode=False))
        self.assertFalse(self.pane.paused())
