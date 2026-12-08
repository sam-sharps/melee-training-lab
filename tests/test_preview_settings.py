"""Replay windows are larger than their playback cue and bounded by the source."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

from engine_session import write_json
from preview_settings import (
    DEFAULT_PREVIEW,
    load_preview_preferences,
    preview_frames,
    save_preview_preferences,
    timing_preferences,
)
from session import LabSession
from situation_workspace import SituationWorkspace


class PreviewTimingTests(unittest.TestCase):
    def test_first_play_is_real_time_and_explicit_rates_are_remembered(self):
        with TemporaryDirectory() as folder:
            self.assertEqual(load_preview_preferences(folder)["speed"], 100)
            save_preview_preferences(folder, timing_preferences(30, 6, 200))
            self.assertEqual(load_preview_preferences(folder)["speed"], 200)

    def test_late_and_early_bookmarks_get_valid_independent_cues(self):
        row = {"first_frame": -123, "last_frame": 6100, "marker": 6000}
        self.assertEqual(preview_frames(row, DEFAULT_PREVIEW), (4200, 5640, 6100))
        self.assertEqual(preview_frames(dict(row, marker=20), DEFAULT_PREVIEW), (-123, -123, 200))

    def test_invalid_editor_value_preserves_saved_timing(self):
        with TemporaryDirectory() as folder:
            data = Path(folder)
            settings = timing_preferences(41.5, 7.25, 400)
            save_preview_preferences(data, settings)
            with self.assertRaises(ValueError):
                save_preview_preferences(data, {**settings, "lookback_seconds": 3})
            self.assertEqual(load_preview_preferences(data), settings)


class SituationTimingTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.data = Path(directory.name)
        self.rows = {}
        for identity, frame in (("first", 2200), ("second", 2600), ("third", 2670)):
            row = LabSession.make_row(identity, "Fox vs Falco", "Fox", "Falco", "Dream Land", "")
            row.update(path=str(self.data / "game.slp"), marker=frame)
            self.rows[identity] = row
        write_json(self.data / "situations.json", self.rows)

    def session(self):
        lab = LabSession(self.data, scan=False)
        self.addCleanup(lab.close)
        return lab

    def test_legacy_migration_preserves_identifiable_clip_settings_and_personal_end(self):
        old = dict(lead_seconds=12, end_offset=1, controller="wii_u")
        path = self.data / "preferences.json"
        write_json(path, dict(settings=old, default_settings=old, selected_id="first"))
        save_preview_preferences(self.data, timing_preferences(35, 10, 200))
        workspace = SituationWorkspace(self.data)
        workspace.update(self.rows["second"], "practice", {
            "frame": 2170, "settings": {"lead_seconds": 40, "end_offset": -2}
        })
        original = path.read_bytes()
        lab = self.session()
        self.assertEqual(lab.timing_for(self.rows["first"]), dict(
            lookback_seconds=35, cue_seconds=10, end_offset=1, speed=200))
        self.assertEqual(lab.timing_for(self.rows["second"]), dict(
            lookback_seconds=40, cue_seconds=40, end_offset=-2, speed=100))
        self.assertEqual(lab.timing_for(self.rows["third"]), dict(
            lookback_seconds=30, cue_seconds=6, end_offset=1, speed=100))
        self.assertEqual(path.read_bytes(), original)
        lab.command("select", id="third")
        reopened = self.session()
        self.assertEqual(reopened.preview_range(self.rows["first"]), (100, 1600, 2260))
        self.assertEqual(reopened.preview_range(self.rows["third"]), (870, 2310, 2730))
        self.assertEqual(workspace.get(self.rows["second"], "practice")["frame"], 2170)

    def test_edit_copy_and_restart_for_two_marks_from_one_source(self):
        a, b, _ = self.rows.values()
        lab = self.session()
        lab.command("select", id=a["id"])
        lab.command("notes", id=a["id"], text="Try an earlier shield")
        lab.command("settings", speed=50, boxes=True, controller="gamepad", end_offset=0)
        lab.set_timing(a, cue_seconds=3.5, lookback_seconds=17, speed=400)
        lab.command("select", id=b["id"])
        lab.command("settings", lead_seconds=9, end_offset=2, speed=25)
        self.assertEqual(lab.preview_range(a), (1180, 1990, 2200))
        self.assertEqual(lab.preview_range(b), (800, 2060, 2720))
        self.assertEqual(lab.timing_for(b)["speed"], 100)
        copy_id = lab.keep("Alternative", "", source=a)
        copy = lab.all_rows()[copy_id]
        self.assertEqual(lab.timing_for(copy), lab.timing_for(a))
        lab.set_timing(copy, end_offset=8, speed=50)
        with self.assertRaises(ValueError):
            lab.set_timing(a, lookback_seconds=1, end_offset=2)
        with self.assertRaises(ValueError):
            lab.command("settings", speed=50, end_offset=-20)
        lab.close()
        reopened = self.session()
        self.assertEqual(reopened.preview_range(a), (1180, 1990, 2200))
        self.assertEqual(reopened.preview_range(b), (800, 2060, 2720))
        self.assertEqual(reopened.timing_for(copy)["end_offset"], 8)
        self.assertEqual(reopened.timing_for(copy)["speed"], 50)
        self.assertEqual(reopened.settings_for(a)["speed"], 50)
        self.assertEqual(reopened.settings_for(b)["speed"], 25)
        self.assertTrue(reopened.settings_for(a)["boxes"])
        self.assertFalse(reopened.settings_for(b)["boxes"])
        self.assertEqual(reopened.settings_for(b)["controller"], "gamepad")
        self.assertEqual(reopened.all_rows()[a["id"]]["notes"], "Try an earlier shield")

    def test_visual_range_can_land_anywhere_and_leave_the_bookmark_in_place(self):
        a, b, _ = self.rows.values()
        lab = self.session()
        lab.command("select", id=a["id"])
        original_b = lab.preview_range(b)
        for start, end, expected_warm in (
            (100, 130, -123), (1990, 2250, 400), (5953, 6021, 4153),
            (a["last_frame"], a["last_frame"], a["last_frame"] - 1800),
            (a["first_frame"], a["first_frame"], a["first_frame"]),
        ):
            lab.set_clip_range(a, start, end)
            self.assertEqual(lab.preview_range(a), (expected_warm, start, end))
            self.assertEqual(lab.version_cue(a), start)
            first, handoff, last = lab.playback_bounds(a)
            self.assertEqual((first, last), (start, end))
            self.assertTrue(first <= handoff <= last)
            self.assertEqual(lab.timing_for(a)["lookback_seconds"], 30)
        lab.command("clip_range", id=a["id"], start=5941, end=5948)
        lab.set_timing(a, speed=50)
        for start, end in ((5941, 5939), (-124, 600), (100, a["last_frame"] + 1), (2.5, 6)):
            with self.assertRaises(ValueError):
                lab.set_clip_range(a, start, end)
        self.assertEqual(lab.preview_range(a), (4141, 5941, 5948))
        self.assertEqual(lab.preview_range(b), original_b)
        self.assertEqual(a["marker"], 2200)
        copy_id = lab.keep("My trim", "", a)
        copy = lab.all_rows()[copy_id]
        lab.set_clip_range(copy, 6000, 6000)
        # A captured version can be shorter than its parent and have a new mark.
        truncated = dict(copy, id="truncated", marker=5945, last_frame=5945)
        truncated["practice_settings"] = lab.copy_practice_settings(a, truncated)
        self.assertEqual(lab.preview_range(truncated)[1:], (5941, 5945))
        reopened = self.session()
        self.assertEqual(reopened.preview_range(a), (4141, 5941, 5948))
        self.assertEqual(reopened.timing_for(a)["speed"], 50)
        self.assertEqual(reopened.preview_range(copy)[1:], (6000, 6000))
        self.assertEqual(reopened.all_rows()[a["id"]]["marker"], 2200)

    def test_live_trim_updates_only_its_own_practice_engine(self):
        a, b, _ = self.rows.values()
        lab = self.session()
        lab.command("select", id=a["id"])
        lab.engine = Mock()
        lab.engine.running.return_value = True
        lab.engine.poll.return_value = {"armed_port": 1}
        lab.active = (a, None, None, 2020, {})
        lab.manual = True
        lab.set_clip_range(b, 6811, 6961)
        lab.engine.command_batch.assert_not_called()
        lab.set_clip_range(a, 5010, 5091)
        lab.engine.command_batch.assert_called_once_with([
            ("anchor", 5010), ("end", 5091)
        ])
        self.assertEqual(lab.active[3], 2020)
        lab.set_clip_range(a, 5010, 5100)
        lab.engine.command_batch.assert_called_with([("end", 5100)])
