"""Reopening a situation restores its cursor, fighter and recorded fork."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

from engine_session import Engine
from session import FighterReference, LabSession


class PracticeArrival(unittest.TestCase):
    def setUp(self):
        profile = TemporaryDirectory()
        self.addCleanup(profile.cleanup)
        self.lab = LabSession(profile.name, scan=False)
        self.row = self.lab.make_row("fox-falco", "Test match", "Fox", "Falco", "Battlefield", "")
        self.row.update(marker=1200, first_frame=-123, last_frame=2000, asset="recorded", port=2)
        self.lab.personal[self.row["id"]] = self.row
        self.lab.selected_id = self.row["id"]
        self.engine = self.lab.engine = Mock(spec=Engine)
        self.engine.seq = 78
        self.engine.running.return_value = True
        self.engine.poll.return_value = {}

    def test_armed_neutral_state_has_no_recorded_attempt(self):
        self.lab.workspace.update(self.row, "practice", dict(frame=1123, control=None, armed_port=0))
        self.assertFalse(self.lab.snapshot()["has_practice_attempt"])

    def test_legacy_watch_only_arrival_selects_first_participating_port(self):
        setup = dict(first_frame=-123, players=[{"port": 3}, {"port": 1}])
        self.lab.active = (self.row, None, None, 960, setup)
        self.lab.arrival = dict(frame=913, paused=True, control=None, armed_port=-1)
        self.lab.finish_arrival()
        self.assertIn(("arm", 1), self.engine.command_batch.call_args.args[0])
        self.assertEqual(self.lab.settings["port"], 1)
        self.assertFalse(self.lab.play_on_show)

    def test_prior_control_reopens_armed_without_forcing_a_takeover(self):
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
