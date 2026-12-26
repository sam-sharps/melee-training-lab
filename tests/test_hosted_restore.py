import unittest
import threading
from unittest.mock import Mock, patch
from pathlib import Path
from session import CHECKPOINT_BUSY, LabSession


class HostedRestore(unittest.TestCase):
    def setUp(self):
        self.lab = object.__new__(LabSession)
        self.lab.hosted = True
        self.lab.arrival = None
        self.lab.presentation_ack = 0
        self.lab.restore_request = self.lab.failed_restore = None
        self.lab.engine = Mock(directory=Path("private"))
        self.lab.engine.command.side_effect = iter(range(1, 100))

    def state(self, ack, error="", **values):
        return dict(ready=True, loop=True, ack=ack, error=error, **values)

    def test_explicit_seek_retries_its_original_target(self):
        self.lab.request_restore("seek", 5414)
        with patch("session.time.monotonic", return_value=15):
            covered = self.lab.recover_restore(self.state(1, CHECKPOINT_BUSY))
        self.assertTrue(covered["seeking"])
        self.assertEqual(covered["error"], "")
        self.lab.engine.command.assert_called_with("seek", 5414)
        at_target = self.state(2, seeking=False, frame=5414)
        self.assertEqual(self.lab.recover_restore(at_target), at_target)
        self.assertIsNone(self.lab.restore_request)

    def test_busy_seek_with_followup_commands_keeps_target_and_play_intent(self):
        self.lab.request_restore("seek", 5414)
        self.lab.restore_request["resume"] = True
        self.lab.engine.command("speed", 50)
        with patch("session.time.monotonic", return_value=15):
            state = self.lab.recover_restore(self.state(2, CHECKPOINT_BUSY))
        self.assertTrue(state["seeking"])
        calls = [c.args for c in self.lab.engine.command.call_args_list]
        self.assertEqual(calls[-2:], [("seek", 5414), ("play",)])
        self.assertEqual(self.lab.presentation_ack, 4)

    def test_automatic_loop_recovers_its_cue_and_duplicate_errors_are_bounded(self):
        with patch("session.time.monotonic", return_value=2):
            self.assertTrue(
                self.lab.recover_restore(self.state(0, CHECKPOINT_BUSY))["seeking"]
            )
            self.assertTrue(
                self.lab.recover_restore(self.state(1, CHECKPOINT_BUSY))["seeking"]
            )
        with patch("session.time.monotonic", return_value=8):
            failed = self.state(2, CHECKPOINT_BUSY)
            self.assertEqual(self.lab.recover_restore(failed), failed)
            self.assertEqual(self.lab.recover_restore(failed), failed)
        self.assertEqual(self.lab.engine.command.call_count, 2)
        self.lab.engine.command.assert_called_with("repeat", None)

    def test_nontransient_failure_is_returned_without_retry(self):
        self.lab.request_restore("retry")
        failed = self.state(1, "The replay could not be restored")
        self.assertEqual(self.lab.recover_restore(failed), failed)
        self.assertEqual(self.lab.engine.command.call_count, 1)

    def test_recorded_adapter_retry_retries_discarding_edits_after_a_busy_restore(self):
        self.lab.active = ({"asset": "saved-variation"},)
        self.assertTrue(self.lab.recover_restore(self.state(0, CHECKPOINT_BUSY))["seeking"])
        self.lab.engine.command.assert_called_once_with("retry", None)

    def test_hidden_arrival_ignores_previous_situations_transport(self):
        self.lab.lock = threading.RLock()
        self.lab.snapshot = Mock()
        self.lab.arrival = {"frame": 5311, "paused": True}
        for action in ("retry", "seek", "step", "backstep", "framemode", "pause", "resume"):
            self.lab.command(action, frame=4954)
        self.lab.engine.command.assert_not_called()
        self.assertEqual(self.lab.arrival["frame"], 5311)


class ClipPractice(unittest.TestCase):
    def setUp(self):
        self.lab = object.__new__(LabSession)
        self.lab.settings = dict(
            lead_seconds=1, end_offset=0, takeover_offset=2, loop=False
        )
        self.row = dict(
            marker=1000, first_frame=-123, last_frame=1234, path="source.slp"
        )

    def test_recorded_clip_loop_ignores_legacy_disabled_checkbox(self):
        self.assertTrue(self.lab.practice_loop(self.row))
        self.assertTrue(self.lab.practice_loop({"asset": "version"}))
        self.assertFalse(self.lab.practice_loop({}))
        self.lab.settings["loop"] = True
        self.assertTrue(self.lab.practice_loop({}))

    def test_bounds_keep_selected_end_and_allow_single_frame(self):
        self.assertEqual(self.lab.bounds(self.row), (940, 1000, 1000))
        self.lab.settings["lead_seconds"] = 0
        self.assertEqual(self.lab.bounds(self.row), (1000, 1000, 1000))
        self.lab.settings["end_offset"] = -1
        self.assertEqual(self.lab.bounds(self.row), (940, 940, 940))

    def test_retimed_parked_attempt_rewinds_only_untouched_outside_position(self):
        saved = dict(
            frame=1100,
            loop_range=[700, 1200],
            control=None,
            armed_port=1,
            handoff=1040,
            armed_from=1040,
        )
        restored = self.lab.resume_in_range(self.row, saved)
        self.assertEqual(
            (restored["frame"], restored["armed_port"], restored["armed_from"]),
            (940, 1, 1000),
        )
        saved["branch"] = "captured"
        self.assertEqual(self.lab.resume_in_range(self.row, saved), saved)
        self.assertEqual(
            self.lab.resume_in_range(self.row, {"settings": {}}), {"settings": {}}
        )

    def test_parked_game_receives_edited_range_before_it_is_shown(self):
        row = dict(self.row, id="game")
        self.lab.settings["resync"] = True
        self.lab.all_rows = Mock(return_value={"game": row})
        self.lab.personal = {}
        self.lab.workspace = Mock()
        self.lab.workspace.get.return_value = {}
        self.lab.park_current = self.lab.use_settings = self.lab.save_prefs = Mock()
        self.lab.trim_parked = Mock()
        self.lab.engine = Mock()
        self.lab.engine.running.return_value = False
        saved = dict(
            frame=1100,
            loop_range=[700, 1200],
            control=None,
            armed_port=1,
            armed_from=1040,
            handoff=1040,
            paused=False,
        )
        parked = Mock(seq=8)
        parked.poll.return_value = dict(loop_start=700, end=1200, loop=False, replay_muted=10)
        self.lab.parked = {
            "game": dict(
                engine=parked,
                active=(row, None, None, 1040, {}),
                reference={},
                feedback=None,
                fidelity="",
                report=None,
                modified=False,
                from_branch=False,
                origin=None,
                damage={},
                saved=saved,
            )
        }
        self.lab.enter("game")
        parked.command_batch.assert_called_once_with(
            [
                ("park", 0),
                ("replayinput", 1, 1),
                ("replayinput", 3, 1),
                ("anchor", 940),
                ("end", 1000),
                ("loop", 1),
                ("seek", 940),
                ("arm_at", 1, 1000),
            ]
        )
        self.assertTrue(self.lab.play_on_show)
