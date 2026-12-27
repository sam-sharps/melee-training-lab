from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch
import unittest

from engine_session import Engine, write_json
from game_states import describe, runtime_digest, state_directory
from session import LabSession


class StateBindings(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.tape = self.root / "source"
        self.tape.mkdir()
        self.exe, self.disc = self.root / "melee.exe", self.root / "game.iso"
        self.exe.write_bytes(b"engine")
        self.disc.write_bytes(b"1.02")
        self.setup = dict(first_frame=-123, players=[dict(port=1, character_id=20)], stage_id=31, seed=17)
        (self.tape / "timeline.bin").write_bytes(b"inputs")

    def binding(self, identity="original", assist=True):
        return describe(self.root, identity, self.tape, self.setup, assist, self.exe, self.disc)

    def test_compatible_forks_share_a_world_but_keep_their_exact_input_identity(self):
        world, base = self.binding()
        _, other = self.binding("what I covered")
        self.assertNotEqual(base.parent, other.parent)
        for name in ("timeline.bin", "processed.bin", "prestate.bin", "seeds.bin", "limits.bin", "stage-events.bin"):
            with self.subTest(name=name):
                path = self.tape / name
                before = self.binding()
                path.write_bytes(b"new controller or world event")
                after = self.binding()
                self.assertEqual(world, after[0])
                self.assertNotEqual(before[1], after[1])

    def test_build_world_rules_and_assist_separate_snapshots(self):
        previous = self.binding()
        for path in (self.tape / "spawn.bin", self.tape / "game-info.bin", self.tape / "ucf.bin",
                     self.tape / "settings.bin", self.exe):
            path.write_bytes(b"new image")
            current = self.binding()
            self.assertNotEqual(previous[0], current[0])
            self.assertNotEqual(previous[1], current[1])
            previous = current
        self.assertNotEqual(self.binding(), self.binding(assist=False))
        self.assertNotEqual(self.binding()[0], self.binding_after_new_fighter())

    def binding_after_new_fighter(self):
        self.setup["players"][0]["character_id"] = 1
        return self.binding()[0]

    def test_later_process_skips_hashing_a_previously_verified_engine(self):
        original = runtime_digest(self.root, self.exe, None)
        with patch("game_states._content", side_effect=AssertionError("Re-read executable")):
            self.assertEqual(runtime_digest(self.root, self.exe, None), original)
        self.exe.write_bytes(b"replacement executable")
        replacement = runtime_digest(self.root, self.exe, None)
        self.assertNotEqual(replacement, original)

    def test_old_draft_prefixes_are_bounded_and_cannot_evict_original(self):
        _, original = self.binding()
        original.write_bytes(b"original state")
        drafts = original.parent / "drafts"
        drafts.mkdir()
        for n in range(5):
            (drafts / (f"{n:064x}" + ".state.warm")).touch()
        _, cursor = describe(self.root, "original", self.tape, self.setup, True, self.exe, self.disc, draft=True)
        self.assertEqual(cursor.parent, drafts)
        self.assertEqual(len(list(drafts.glob("*.state.warm"))), 2)
        self.assertEqual(original.read_bytes(), b"original state")

    def test_host_stages_distinct_slots_and_content_bound_descriptors(self):
        e = Engine(self.root)
        w, path = self.binding()
        slots = self.root / "slots"
        slots.mkdir()
        (slots / "slot1.pad").write_bytes(b"fighter")
        setup = dict(self.setup, state_files=(w, path), branch_points=(4, 15))
        outgoing = e.stage_tape(self.tape, slots, setup, 1, 4, 62, True)
        (slots / "slot1.pad").write_bytes(b"response")
        incoming = e.stage_tape(self.tape, slots, setup, 1, 15, 62, True)
        self.assertEqual((outgoing / "slot1.pad").read_bytes(), b"fighter")
        self.assertEqual((incoming / "slot1.pad").read_bytes(), b"response")
        self.assertEqual((incoming / "state-world.txt").read_text().strip(), w)
        self.assertEqual(Path((incoming / "state-cache.txt").read_text().strip()), path.resolve())
        self.assertEqual((incoming / "branch-points.txt").read_text().splitlines(), ["4", "15"])
        self.assertTrue((incoming / "timeline.bin").samefile(outgoing / "timeline.bin"))
        self.assertEqual(path.parent, state_directory(self.root, "original"))


class HostTapeSwitch(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        data = Path(temporary.name)
        self.lab = LabSession(data, scan=False)
        self.parent = self.lab.make_row("original", "Original", "Marth", "Falco", "Battlefield", "")
        self.parent.update(first_frame=-123, last_frame=2100, marker=600, asset="original")
        self.child = dict(self.parent, id="child", asset="child", root_id="original", parent_id="original")
        self.lab.personal = {row["id"]: row for row in (self.parent, self.child)}
        self.lab.hosted = True
        setup = dict(stage_id=31, players=[dict(port=0, character_id=9), dict(port=1, character_id=20)],
                     first_frame=-123, last_frame=2100)
        exe, disc = data / "melee.exe", data / "melee.iso"
        exe.touch()
        disc.touch()
        native = patch.object(Engine, "runtime", return_value=(exe, disc))
        native.start()
        self.addCleanup(native.stop)
        for row in (self.parent, self.child):
            tape = data / "authored" / row["id"]
            tape.mkdir(parents=True)
            write_json(tape / "setup.json", setup)
            (tape / "timeline.bin").write_bytes(row["id"].encode())
        self.engine = self.lab.engine
        self.engine.directory = data / "active"
        self.engine.directory.mkdir()
        state = dict(state_protocol=1, ready=True, paused=True, frame=560, takeover=-1, state_saved_frame=560)
        self.engine.poll = Mock(return_value=state)
        self.engine.wait_ack = Mock(return_value=state)
        self.engine.poll_ack = Mock(return_value=None)
        self.engine.stop = Mock()
        self.engine.running = Mock(return_value=True)
        self.engine.launch = Mock()
        self.engine.command_batch = Mock(return_value=15)
        self.lab.active = (self.parent, data, data / "reference.csv", 601, dict(setup, adapter=True))
        self.lab.use_settings(self.parent)
        self.engine.state_world = self.engine.state_files("original", data / "authored" / "original", setup, True)[0]
        self.lab.workspace.update(self.child, "practice", dict(frame=591, paused=True, armed_port=1,
                                                              armed_from=455, loop_range=[240, 780]))

    def test_exact_sibling_arrival_arms_once_and_keeps_the_same_game(self):
        self.engine.switch_tape = Mock(return_value=dict(frame=591, ready=True, paused=True))
        self.lab.enter("child")
        self.engine.stop.assert_not_called()
        self.engine.launch.assert_not_called()
        self.assertEqual(self.engine.switch_tape.call_args.args[0], "child")
        self.assertEqual(self.lab.active[0], self.child)
        self.assertEqual(self.lab.workspace.get(self.parent, "practice")["frame"], 560)
        lists = [c.args[0] for c in self.engine.command_batch.call_args_list]
        self.assertEqual(lists[0], [("holdtape", 1)])
        self.assertIn(("arm_at", 1, 455), lists[-1])
        self.engine.poll_ack.assert_called_once_with(self.lab.presentation_ack, .045)
        self.assertIsNone(self.lab.arrival)

    def test_timing_changes_do_not_rearm_a_fighter_or_lose_nudges(self):
        lab = self.lab
        lab.manual = True
        self.engine.poll.return_value.update(takeover=0, modified_attempt=True)
        lab.change_input_window(dict(point="both", frame=240))
        self.assertEqual(lab.input_limits(self.parent), (241, 241))
        for _ in range(4):
            lab.change_input_window(dict(point="input_unlock", delta=1))
        lab.change_input_window(dict(point="force_at", delta=1))
        self.assertEqual(lab.input_limits(self.parent), (245, 246))
        self.assertEqual(self.engine.command_batch.call_args.args[0], [("inputfrom", 245), ("forceat", 246)])
        lab.change_input_window(dict(point="both", frame=None))
        self.assertEqual(lab.input_limits(self.parent), (-123, 2147483647))
        for arguments in self.engine.command_batch.call_args_list:
            self.assertFalse(any(c[0] in ("arm", "arm_at", "seek") for c in arguments.args[0]))
        with self.assertRaises(ValueError):
            lab.change_input_window(dict(id="other", point="both", frame=300))
        with self.assertRaises(ValueError):
            lab.change_input_window(dict(point="both", frame=900))

    def test_retry_of_an_edited_attempt_arms_second_fighter_at_exact_frame_and_keeps_engine(self):
        lab = self.lab
        lab.manual = True
        lab.settings["port"] = 1
        lab.edit_settings(dict(opponent_mode="recorded", slot=2, takeover_offset=-29/60))
        self.assertEqual(lab.settings["port"], 1)
        lab.snapshot = Mock()
        self.engine.switch_tape = Mock(return_value=dict(frame=240, ready=True, paused=True))
        lab.finish_recorded_retry(dict(retry_event=1, retry_from_draft=True, retry_resume=True, armed_port=1,
                                       armed_from=571))
        self.engine.stop.assert_not_called()
        self.assertEqual(self.engine.switch_tape.call_args.args[4:6], (1, 240))
        commands = self.engine.command_batch.call_args.args[0]
        self.assertEqual([c for c in commands if c[0] in ("arm", "arm_at")], [("arm_at", 1, 571)])
        self.assertIn(("slot", 2), commands)
        self.assertIn(("opponent", 5), commands)
        self.assertEqual(lab.active[3], 571)
        self.assertTrue(lab.play_on_show)
        self.assertFalse(lab.workspace.get(self.parent, "practice").get("branch"))

    def test_a_late_click_cannot_change_another_game_or_an_active_recording(self):
        self.engine.proc = Mock(pid=77)
        for params in ({"id": "gone"}, {"pid": 78}):
            with self.subTest(params=params), self.assertRaisesRegex(ValueError, "changed"):
                self.lab.command("clear_slot", slot=2, **params)
        self.engine.poll.return_value.update(recording=True)
        with self.assertRaisesRegex(ValueError, "Finish"):
            self.lab.command("clear_slot", slot=2)
        self.engine.stop.assert_not_called()
        self.engine.command_batch.assert_not_called()

    def test_ending_a_slot_restores_the_player_and_gate_and_reports_actual_length(self):
        self.lab.manual = True
        self.lab.settings["port"] = 1
        self.engine.proc = Mock(pid=77)
        state = self.engine.poll.return_value
        state.update(armed_port=-1, armed_from=455, ack=15, recording=True)
        capture = self.lab.command("record", port=0)
        self.assertEqual(capture["engine"]["recording_port"], 0)
        self.engine.slot_dir = self.lab.slots_dir(self.parent)
        (self.engine.directory / "slot1.pad").write_bytes(b"MLABSLO1" + (40).to_bytes(4, "little") + bytes(320))
        state.update(recording=False)
        finished = self.lab.command("finish_record")
        self.assertEqual(finished["slots"], [1])
        self.assertEqual(finished["slot_frames"], {1: 40})
        self.assertIsNone(self.lab.recording_port)
        self.assertEqual(self.engine.command_batch.call_args.args[0], [("arm_at", 1, 455)])

    def test_loop_toggle_alone_changes_the_native_drill_end(self):
        drill = self.lab.builtins["drill-laser-powershield"]
        self.lab.use_settings(drill)
        self.lab.active = (drill, *self.lab.active[1:])
        self.lab.edit_settings(dict(end_offset=4))
        for enabled, end in ((True, 240), (False, drill["last_frame"])):
            self.lab.edit_settings(dict(loop=enabled))
            self.assertIn(("end", end), self.engine.command_batch.call_args.args[0])

    def test_switch_restores_each_saved_cursor_within_its_own_trim(self):
        lab = self.lab
        lab.store_settings(self.parent, {"lead_seconds": 2, "end_offset": 0})
        lab.store_settings(self.child, {"lead_seconds": -2, "end_offset": 4})
        initial = lab.source_position(self.child, 790, None, 1)
        self.assertEqual(initial["loop_range"], [720, 840])
        lab.workspace.update(self.child, "practice", initial)
        self.engine.wait_ack.side_effect = lambda *args: self.engine.poll()

        def switch(identity, tape, slots, setup, port, frame, end, assist):
            self.engine.poll.return_value = dict(
                state_protocol=1, frame=frame, paused=True, ready=True, takeover=-1, state_saved_frame=frame)
            return self.engine.poll()

        self.engine.switch_tape = Mock(side_effect=switch)
        for row, frame in ((self.child, 790), (self.parent, 560), (self.child, 790)):
            self.assertEqual(lab.opening_position(row).get("frame", frame), frame)
            lab.enter(row["id"])
            self.assertEqual(self.engine.switch_tape.call_args.args[5], frame)

    def test_unsettled_sibling_continues_arriving_without_waiting_on_the_worker(self):
        self.engine.switch_tape = Mock(return_value=dict(frame=590, ready=True, paused=True, seeking=True))
        self.lab.enter("child")
        self.engine.poll_ack.assert_not_called()
        self.assertEqual(self.lab.arrival["frame"], 591)

    def test_separate_bookmark_from_the_same_match_can_also_reuse_the_game(self):
        del self.child["parent_id"], self.child["root_id"]
        self.engine.switch_tape = Mock(return_value=dict(frame=591, ready=True, paused=True))
        self.lab.enter("child")
        self.engine.switch_tape.assert_called_once()
        self.engine.launch.assert_not_called()
        self.engine.stop.assert_not_called()

    def test_departing_edit_saves_under_its_private_tape_then_opens_the_sibling(self):
        parent_source = self.lab.data / "authored" / "original"
        original_inputs = (parent_source / "timeline.bin").read_bytes()
        self.engine.poll.return_value.update(fork_frame=557, fork_port=0, takeover=0)
        self.lab.branch_modified = True

        def capture(run, source, frame):
            draft = self.lab.workspace.root / "attempt"
            draft.mkdir(parents=True)
            (draft / "timeline.bin").write_bytes(b"edited")
            return "attempt"

        restored = []
        def switch(row_id, tape, slots, setup, port, frame, end, assist):
            restored.append((row_id, (tape / "timeline.bin").read_bytes(), setup["state_files"][1]))
            return dict(frame=frame, ready=True, paused=True)

        self.lab.workspace.capture = Mock(side_effect=capture)
        self.engine.switch_tape = Mock(side_effect=switch)
        self.lab.enter("child")
        self.assertEqual([r[0] for r in restored], ["original", "child"])
        self.assertEqual(restored[0][1], b"edited")
        self.assertEqual(restored[0][2].parent.name, "drafts")
        self.assertNotEqual(restored[0][2], restored[1][2])
        self.assertEqual((parent_source / "timeline.bin").read_bytes(), original_inputs)
        self.assertEqual(self.lab.workspace.get(self.parent, "practice")["branch"], "attempt")
        self.engine.stop.assert_not_called()

    def test_failed_save_releases_the_controller_and_keeps_the_active_game(self):
        self.engine.command = Mock(return_value=20)
        self.lab.workspace.capture_into = Mock(side_effect=OSError("Disk write failed"))
        with self.assertRaisesRegex(OSError, "Disk write failed"):
            self.lab.save_version(self.parent, "new response")
        self.assertIn(("holdtape", 0), [call.args for call in self.engine.command.call_args_list])
        self.assertEqual(self.lab.active[0], self.parent)
        self.engine.stop.assert_not_called()

    def test_a_switch_refusal_reopens_only_after_preserving_the_departure(self):
        self.engine.switch_tape = Mock(side_effect=ValueError("incompatible game state"))
        self.lab.enter("child")
        self.engine.stop.assert_called_once()
        self.assertEqual(self.engine.launch.call_args.args[0], "child")
        self.assertEqual(self.lab.arrival["frame"], 591)
        self.assertEqual(self.lab.workspace.get(self.parent, "practice")["frame"], 560)
