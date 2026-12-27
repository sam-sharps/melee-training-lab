"""The sidebar's practice tools."""

from desk import PracticeTestCase, tk


class PracticeToolsTests(PracticeTestCase):
    def test_all_tools_returns_to_visible_controls_with_and_without_a_scrollbar(self):
        self.app.show_panel("tools")
        for height in (910, 520):
            self.resize(f"825x{height}")
            self.pump()
            for key in self.tools.links:
                with self.subTest(height=height, tool=key):
                    self.tools.show(key)
                    self.pump()
                    self.assertTrue(self.tools.back.winfo_viewable())
                    self.tools.back.invoke()
                    self.pump()
                    self.assertTrue(self.tools.input_buttons[0].winfo_viewable())
                    self.assertTrue(self.tools.pages["home"].canvas.winfo_viewable())

    def test_drill_feedback_and_recorded_tools_follow_the_selected_situation(self):
        p, tools = self.pane, self.tools
        game_size = (p.screen.winfo_width(), p.screen.winfo_height())
        self.assertGreater(game_size[1], 1)
        self.app.show_panel("tools")
        self.pump()
        self.assertEqual((p.screen.winfo_width(), p.screen.winfo_height()), game_size)
        self.assertEqual(tools.current, "home")
        self.assertEqual(set(tools.links), {"opponent", "timing", "setup", "live"})
        for toggle in tools.overlays.winfo_children():
            self.visible_across(toggle, tools.pages["home"].canvas)
        tools.links["timing"][0].event_generate("<Button-1>")
        self.pump()
        self.assertEqual(tools.current, "timing")
        self.assertEqual(tools.heading["text"], "Takeover timing")
        self.assertTrue(tools.timing.takeover.winfo_ismapped())
        self.assertFalse(tools.timing.drill.winfo_ismapped())
        self.row = dict(self.row, id="drill", kind="drill", path=None)
        self.show(drill_feedback="3 consecutive dash reversals")
        self.assertTrue(p.feedback.winfo_ismapped())
        self.assertIn("3 consecutive", p.feedback.cget("text"))
        self.assertEqual(tools.heading["text"], "Drill loop")
        self.assertEqual(tools.links["timing"][1]["text"], "Drill loop")
        self.assertFalse(tools.timing.takeover.winfo_ismapped())
        self.assertTrue(tools.timing.length_field.instate(["disabled"]))
        self.state["settings"]["loop"] = True
        self.show()
        self.assertTrue(tools.timing.length_field.instate(["!disabled"]))
        for key, widget in (("timing", lambda: tools.timing.length_button),
                            ("opponent", lambda: tools.opponent.reset_reactions),
                            ("setup", lambda: tools.setup.rows[3][2])):
            tools.show(key)
            self.pump()
            self.visible_across(widget(), tools.pages[key].canvas)
        self.open_tool("opponent", "loops")
        loops = tools.opponent.loops
        for button in (loops.record_button, loops.clear_button, *loops.choices.values()):
            self.visible_across(button, tools.pages["opponent"].canvas)

    def test_a_short_sidebar_scrolls_independently_of_the_game(self):
        self.resize("825x400")
        self.open_tool("opponent", "loops")
        canvas = self.tools.pages["opponent"].canvas
        self.tools.opponent.loops.weight_button.event_generate("<MouseWheel>", delta=-120)
        self.pump()
        wheel = canvas.yview()[0]
        self.assertGreater(wheel, 0)
        if tk.TkVersion >= 9:
            # A trackpad is a separate event in Tk 9. Its delta packs −20 vertical pixels.
            self.tools.opponent.loops.weight_button.event_generate("<TouchpadScroll>", delta=0xffec)
            self.pump()
            self.assertGreater(canvas.yview()[0], wheel)

    def test_fighter_data_labels_each_fighter_the_same_way_as_the_controls(self):
        self.open_tool("live")
        self.assertEqual(self.tools.heading["text"], "Fighter data")
        self.show(fighters=[dict(port=0), dict(port=3)])
        table = self.tools.live.table
        self.assertEqual([table.grid_slaves(row=0, column=c)[0]["text"] for c in (1, 2)],
                         ["Captain Falcon · P1", "Ice Climbers · P4"])

    def test_damage_starts_from_the_match_and_keeps_a_number_being_typed(self):
        self.open_tool("setup")
        self.show(fighters=[dict(port=0, percent="34"), dict(port=3, percent="112.6")])
        rows = self.tools.setup.rows
        self.assertEqual([rows[port][0].get() for port in (0, 3)], ["34", "112"])
        rows[3][0].set("60")
        self.show(fighters=[dict(port=0, percent="41"), dict(port=3, percent="120")])
        self.assertEqual([rows[port][0].get() for port in (0, 3)], ["41", "60"])
        rows[3][2].invoke()
        self.app.send.assert_called_once_with("percent", port=3, value=60)
        rows[0][0].set("1200")
        rows[0][2].invoke()
        self.assertEqual(self.app.send.call_count, 1)
        self.assertIn("0 to 999", self.app.status.get())
        # Leaving the page drops what was typed but never set.
        self.tools.back.invoke()
        self.tools.show("setup")
        self.assertEqual(rows[0][0].get(), "41")

    def test_choose_either_fighter_for_editing_without_controller_overlay(self):
        overlay = self.app.input_overlay
        overlay.enabled.set(False)
        opened = []
        overlay.open_editor = opened.append
        self.app.show_panel("tools")
        self.pump()
        for button, (port, name) in zip(self.tools.input_buttons, self.pane.fighter_labels):
            self.visible_across(button, self.tools.pages["home"].canvas)
            self.assertIn(name, button["text"])
            button.invoke()
        self.assertEqual(opened, [0, 3])
        self.show(seeking=True)
        self.assertTrue(all(b.instate(["disabled"]) for b in self.tools.input_buttons))

    def test_takeover_points_move_by_exact_frames_from_the_playhead(self):
        timing = self.tools.timing
        self.show(pid=24, paused=True)
        self.open_tool("timing")
        self.pane.clip_timeline.set_position(583)
        target = dict(id="recorded", pid=24)
        timing.points["input_unlock"][1][1].invoke()
        self.app.send.assert_called_with("input_window", point="input_unlock", frame=583, **target)
        timing.lock_here.invoke()
        self.app.send.assert_called_with("input_window", point="both", frame=583, **target)
        self.state["settings"].update(input_unlock=583, force_at=583)
        self.show(pid=24, paused=True)
        self.assertEqual(timing.points["force_at"][0]["text"], "−5.28 s  ·  Frame 583")
        self.assertEqual(timing.summary["text"], "Replay until −5.28 s, then you play.")
        timing.points["force_at"][1][2].invoke()
        self.app.send.assert_called_with("input_window", point="force_at", delta=1, **target)
        timing.points["input_unlock"][1][3].invoke()
        self.app.send.assert_called_with("input_window", point="input_unlock", frame=None, **target)

    def test_recorded_responses_show_duration_and_skip_zero_weight_slots(self):
        opponent, loops = self.tools.opponent, self.tools.opponent.loops
        self.state.update(slots=[2], slot_frames={2: 60}, weights={"2": 0})
        self.state["settings"].update(slot=2)
        self.show(pid=24)
        self.open_tool("opponent", "loops")
        self.assertIn("60f", loops.summary["text"])
        self.assertTrue(loops.choices["random"].instate(["disabled"]))
        self.assertTrue(loops.choices["recorded"].instate(["!disabled"]))
        opponent.show_page("behavior")
        opponent.mode_box.set("Repeat a random loop")
        opponent.choose_mode()
        self.app.send.assert_not_called()
        self.assertEqual(opponent.page.get(), "loops")  # Take the player to where the loop is recorded.
        self.assertEqual(opponent.mode_box.get(), "Keep base inputs")
        self.state["weights"]["2"] = 1
        self.show(pid=24)
        loops.choices["random"].invoke()
        self.app.send.assert_called_once_with("settings", opponent_mode="random")

    def test_opponent_recordings_are_deduplicated_by_port_identity(self):
        opponent = self.tools.opponent
        self.state["versions"] = [
            dict(id="recorded", title="Original"),
            dict(id="solution", title="Solution"),
            dict(id="cover", title="Low recovery"),
        ]
        self.show(pid=24)
        self.open_tool("opponent")
        self.show(pid=24)
        self.app.send.assert_called_once_with("opponent_matrix", id="recorded")
        self.state["recording_matrix"] = dict(id="recorded", root_id="recorded", versions=[
            dict(entry, recordings={"0": player * 64, "3": other * 64})
            for entry, (player, other) in zip(self.state["versions"], (("a", "b"), ("c", "b"), ("c", "d")))
        ])
        self.show(pid=24)
        checks = opponent.track_checks
        self.assertEqual(list(checks), ["b" * 64, "d" * 64])
        self.assertTrue(checks["b" * 64][0].get())
        label = checks["b" * 64][1].master.grid_slaves(row=0, column=1)[0]
        self.assertEqual(label["text"], "Original  ·  Solution")
        self.assertGreater(label.winfo_width(), 130)
        self.assertEqual(opponent.heading["text"], "Ice Climbers · P4")
        checks["d" * 64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=["b" * 64, "d" * 64])
        checks["b" * 64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=["d" * 64])
        checks["d" * 64][1].invoke()
        self.app.send.assert_called_with("settings", opponent_tracks=[])
        self.assertTrue(checks["b" * 64][0].get())
        self.state.update(slots=[3])
        self.show(pid=24, opponent_active=True, response_slot=3, opponent_track_title="Low recovery")
        self.assertIn("Low recovery", opponent.status["text"])
        self.assertIn("Loop 3 active", opponent.status["text"])
        self.state.update(slots=[])
        self.show(pid=24, opponent_active=True, response_slot=3, opponent_track_title="Low recovery")
        self.assertIn("Slot 3 is empty", opponent.status["text"])
        self.state["settings"]["port"] = 3
        self.show(pid=24)
        self.assertEqual(list(opponent.track_checks), ["a" * 64, "c" * 64])
        self.assertEqual(opponent.heading["text"], "Captain Falcon · P1")

    def test_start_reaction_at_exact_displayed_frame_independent_of_takeover_gate(self):
        opponent = self.tools.opponent
        self.show(pid=24, paused=True)
        self.open_tool("opponent")
        self.assertEqual(opponent.start_box.get(), "On my first input")
        self.assertFalse(opponent.frame_row.winfo_ismapped())

        def choose(label):
            opponent.start_box.set(label)
            opponent.start_box.event_generate("<<ComboboxSelected>>")

        self.pane.clip_timeline.set_position(583)
        choose("At selected frame")
        self.app.send.assert_called_with("settings", opponent_start="frame", opponent_frame=583)
        self.state["settings"].update(opponent_start="frame", opponent_frame=583)
        self.show(pid=24, paused=True, frame=600)
        self.assertEqual(opponent.frame_readout["text"], "−5.28 s")
        opponent.frame_trigger.invoke()
        self.app.send.assert_called_with("settings", opponent_start="frame", opponent_frame=600)
        choose("At clip start")
        self.app.send.assert_called_with("settings", opponent_start="clip")
        self.assertEqual(self.state["settings"]["takeover_offset"], -3)

    def test_clear_and_cancel_short_loops_are_distinct_and_guarded(self):
        loops = self.tools.opponent.loops
        self.state.update(slots=[2], slot_frames={2: 60})
        self.state["settings"].update(slot=2)
        self.show(pid=24, paused=True)
        self.open_tool("opponent", "loops")
        loops.clear_button.invoke()
        self.app.send.assert_not_called()
        self.app.form.submit_button.invoke()
        self.app.send.assert_called_once_with("clear_slot", slot=2, id="recorded", pid=24)
        self.show(pid=24, recording=True, slot=2)
        self.assertFalse(loops.clear_button.winfo_ismapped())
        self.visible_across(loops.cancel_button, self.tools.pages["opponent"].canvas)
        loops.cancel_button.invoke()
        self.app.send.assert_called_with("cancel_record")

    def test_debug_accuracy_only_warns_about_a_verified_unmodified_frame(self):
        p, tool = self.pane, self.tools.accuracy
        self.show(pid=24, paused=True)
        self.app.show_replay_accuracy()
        self.assertEqual(self.tools.current, "sync")
        self.assertNotIn("sync", self.tools.links)
        self.assertTrue(tool.resync.get())
        mismatch = dict(frame=543, port=3, field="x", expected=23, actual=24)
        options = dict(fidelity_report=dict(status="diverged", first_divergence=mismatch), paused=True,
                       source_fighters=[dict(port=3, x=23, y=2)], fighters=[dict(port=3, x=24, y=2)])
        self.show(**options)
        self.assertIn("543", p.feedback["text"])
        self.assertIn("P4", tool.summary["text"])
        for overrides in (dict(modified_attempt=True), dict(opponent_active=True), dict(frame=541),
                          dict(source_fighters=[]), dict(takeover=0), dict(replay_muted=1),
                          dict(fidelity_report=dict(status="incomplete"))):
            self.show(**{**options, **overrides})
            self.assertFalse(p.feedback.winfo_ismapped())
        self.state["settings"]["resync"] = False
        self.show(pid=24, paused=True, resync_active=True, assisted=True, corrections=2)
        self.assertIn("2 fighter adjustments", tool.detail["text"])
        self.assertTrue(tool.reload_button.winfo_ismapped())
        tool.reload_button.invoke()
        self.app.send.assert_called_with("reload_corrections", id="recorded", pid=24)
