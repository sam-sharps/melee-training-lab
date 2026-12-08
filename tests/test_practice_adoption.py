"""A settled preview can change roles without rebuilding its native match."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

from engine_session import Engine
from session import FighterReference, LabSession, PreviewHandoff


class PreviewPracticeTransfer(unittest.TestCase):
    def setUp(self):
        profile = TemporaryDirectory()
        self.addCleanup(profile.cleanup)
        self.lab = LabSession(profile.name, scan=False)
        self.row = self.lab.make_row("fox-falco", "Test match", "Fox", "Falco", "Battlefield", "")
        self.row.update(marker=1200, first_frame=-123, last_frame=2000, asset="recorded", port=2)
        self.lab.personal[self.row["id"]] = self.row
        self.lab.selected_id = self.row["id"]
        source_dir = Path(profile.name) / "source"
        source_dir.mkdir()
        setup = dict(first_frame=-123, last_frame=2000, players=[dict(port=1), dict(port=2)])
        self.engine = Mock(spec=Engine)
        self.engine.seq = 78
        self.engine.key = self.row["id"]
        self.engine.directory = Path(profile.name) / "active-preview"
        self.engine.running.return_value = True
        self.state = dict(ready=True, promotable=True, seeking=False, paused=False, frame=940)
        self.engine.poll.return_value = self.state
        self.engine.promote.return_value = dict(ack=78, promotion_frame=941)
        self.engine.command.return_value = 79
        self.handoff = PreviewHandoff(self.engine, (source_dir, setup), True)
        self.lab.prepare = Mock(side_effect=AssertionError("A warm handoff prepared the match again"))
        self.lab.open = Mock(side_effect=AssertionError("A warm handoff launched another engine"))

    def enter(self, frame=None, paused=False):
        self.lab.enter(self.row["id"], frame, paused, preview=self.handoff)
        return self.engine.promote.call_args.args[-1]

    def test_playing_adopts_atomic_transport_and_settings_over_old_watch(self):
        self.lab.workspace.update(self.row, "practice", dict(frame=984, paused=True, control=None))
        self.lab.prefs["weights"] = {self.row["id"]: {"3": 17}}
        self.lab.store_settings(self.row, {"speed": 50, "slot": 3, "boxes": True})
        self.assertFalse(self.lab.snapshot()["has_practice_attempt"])
        commands = self.enter()
        self.assertIs(self.lab.engine, self.engine)
        self.assertEqual(self.lab.active[0], self.row)
        self.assertEqual(self.engine.promote.call_args.args[:3],
                         (self.row["id"], self.lab.slots_dir(self.row), True))
        for command in (("human", 1), ("loop", 1), ("anchor", 840), ("end", 1380),
                        ("speed", 50), ("weight", "3", 17), ("slot", 3), ("boxes", 1),
                        ("arm", 1), ("opponent", 0)):
            self.assertIn(command, commands)
        self.assertEqual(commands[-1], ("play",))
        self.assertFalse(self.lab.play_on_show)
        self.assertFalse(self.lab.from_branch)
        self.assertTrue(self.lab.manual)
        self.assertTrue(self.lab.hosted)
        self.assertEqual(self.lab.presentation_ack, 78)
        self.engine.command.assert_not_called()
        self.engine.stop.assert_not_called()

    def test_paused_preview_keeps_its_exact_frame_on_admission(self):
        self.state.update(paused=True)
        self.assertEqual(self.enter(frame=940, paused=True)[-1], ("pause",))
        self.engine.command.assert_not_called()
        self.assertIsNone(self.lab.arrival)
        self.assertFalse(self.lab.play_on_show)

    def test_idle_preview_plays_immediately(self):
        self.state.update(paused=True)
        self.assertEqual(self.enter()[-1], ("play",))
        self.engine.command.assert_not_called()

    def test_different_trim_target_seeks_without_relaunching_or_revealing_transit(self):
        self.assertEqual(self.enter(frame=840)[-1], ("pause",))
        self.engine.command.assert_called_once_with("inspectframe", 840)
        self.assertEqual(self.lab.restore_request["frame"], 840)
        self.assertTrue(self.lab.play_on_show)
        self.assertEqual(self.lab.presentation_ack, 79)

    def test_out_of_range_preview_uses_current_clip_start(self):
        self.state.update(frame=1820, paused=True)
        self.enter(paused=True)
        self.engine.command.assert_called_once_with("inspectframe", 840)
        self.assertFalse(self.lab.play_on_show)

    def test_a_rejected_promotion_can_cold_start_at_last_visible_cursor(self):
        self.engine.promote.side_effect = ValueError("closed between check and handoff")
        self.lab.open.side_effect = None
        self.lab.enter(self.row["id"], paused=True, preview=self.handoff)
        self.lab.open.assert_called_once_with(False, self.row, hosted=True,
                                              saved=dict(frame=940, paused=True))
        self.engine.stop.assert_called_once()
        self.assertIsNot(self.lab.engine, self.engine)

    def test_an_unready_preview_cannot_replace_a_saved_attempt(self):
        saved = dict(frame=1123, branch="private-attempt", control=1, paused=True)
        self.lab.workspace.update(self.row, "practice", saved)
        self.assertTrue(self.lab.snapshot()["has_practice_attempt"])
        self.state.update(ready=False, seeking=True, frame=-100)
        self.lab.open.side_effect = None
        self.lab.enter(self.row["id"], preview=self.handoff)
        self.lab.open.assert_called_once_with(False, self.row, hosted=True, saved=saved)
        self.engine.promote.assert_not_called()
        self.engine.stop.assert_called_once()

    def test_wrong_situation_retires_donor_without_using_its_cursor(self):
        self.engine.key = "other"
        self.lab.open.side_effect = None
        self.lab.enter(self.row["id"], preview=self.handoff)
        self.assertEqual(self.lab.open.call_args.kwargs["saved"]["frame"], 840)
        self.engine.promote.assert_not_called()
        self.engine.stop.assert_called_once()

    def test_armed_neutral_state_has_no_recorded_attempt(self):
        self.lab.workspace.update(self.row, "practice", dict(frame=1123, control=None, armed_port=0))
        self.assertFalse(self.lab.snapshot()["has_practice_attempt"])

    def test_legacy_watch_only_arrival_selects_first_participating_port(self):
        self.lab.engine = self.engine
        setup = dict(first_frame=-123, players=[{"port": 3}, {"port": 1}])
        self.lab.active = (self.row, None, None, 960, setup)
        self.lab.arrival = dict(frame=913, paused=True, control=None, armed_port=-1)
        self.lab.finish_arrival()
        self.assertIn(("arm", 1), self.engine.command_batch.call_args.args[0])
        self.assertEqual(self.lab.settings["port"], 1)
        self.assertFalse(self.lab.play_on_show)

    def test_prior_control_reopens_armed_without_forcing_a_takeover(self):
        self.lab.engine = self.engine
        setup = dict(first_frame=-123, players=[{"port": 1}, {"port": 3}])
        self.lab.active = (self.row, None, None, 960, setup)
        self.lab.arrival = dict(frame=913, paused=True, control=3, armed_port=-1)
        self.lab.finish_arrival()
        commands, = self.engine.command_batch.call_args.args
        self.assertEqual(commands[-2:], [("arm", 3), ("endwarm",)])
        self.assertEqual(self.lab.settings["port"], 3)

    def test_retained_future_reports_a_fork_behind_the_current_cursor(self):
        self.assertEqual(
            self.lab.fork_origin(dict(frame=900, fork_port=-1,
                                      retained_fork_port=3, retained_fork_frame=920)),
            (920, 3),
        )


class FighterReferenceTests(unittest.TestCase):
    def source(self, data):
        profile = TemporaryDirectory()
        self.addCleanup(profile.cleanup)
        path = Path(profile.name) / "reference.csv"
        path.write_bytes(data)
        return FighterReference(path)

    def test_negative_sparse_and_duplicate_rows_including_unterminated_last_record(self):
        reference = self.source(b"frame,port,x\r\n-123,2,4\r\n-123,3,8\r\n10,2,12\r\n10,2,24")
        self.assertEqual([r["port"] for r in reference.get(-123)], ["2", "3"])
        self.assertEqual([r["x"] for r in reference.get(10)], ["12", "24"])
        for frame in [-125, -122, 0, 9, 11]:
            self.assertEqual(reference.get(frame, []), [])

    def test_short_and_malformed_inputs(self):
        for data in [b"", b"frame,port", b"frame,port\n", b"invalid,header\n1,2\n"]:
            self.assertIsNone(self.source(data).get(1))
        reference = self.source(b"frame,port\n-1,0\ninvalid,1\n1,0\n")
        self.assertEqual(reference.get(-1), [dict(frame="-1", port="0")])
        self.assertEqual(reference.get(1), [dict(frame="1", port="0")])
        self.assertIsNone(reference.get(0))
