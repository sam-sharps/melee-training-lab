"""Open unmarked games and keep independent training moments on their original inputs."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from session import LabSession
from test_replay_store import game


class OpenReplayTests(unittest.TestCase):
    def setUp(self):
        self.temp = TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.file = root / "Local singles.SLP"
        game(self.file, frames=[(n, 0) for n in range(-123, 1101)], rival_buttons={})
        self.profile = root / "profile"
        self.lab = LabSession(self.profile, scan=False)
        self.addCleanup(lambda: self.lab.close())

    def test_full_match_stops_at_end_and_only_loops_when_trimmed(self):
        self.lab.command("open_replay", path=self.file)
        full = self.lab.selection()
        self.lab.use_settings(full)
        self.assertFalse(self.lab.practice_loop(full))
        self.lab.set_clip_range(full, 10, 90)
        self.assertTrue(self.lab.practice_loop(full))
        self.lab.set_clip_range(full, -123, 1100)
        self.assertFalse(self.lab.practice_loop(full))

    def test_whole_game_needs_no_button_press_folder_or_player_code(self):
        self.lab.default_settings["connect_code"] = "OTHER#1"
        original = self.file.read_bytes()
        state = self.lab.command("open_replay", path=self.file)
        row = self.lab.selection()
        self.assertEqual((row["id"], "replay", "", "Local singles"),
                         (state["selected_id"], row["kind"], row["title"], row["file_name"]))
        self.assertEqual((row["port"], row["opponent_port"]), (1, 2))
        self.assertEqual((-123, -123, 1100), self.lab.preview_range(row))
        self.assertEqual(self.lab.version_cue(row), 0)
        self.assertEqual(self.lab.version_cue(row, -123), -123)
        self.assertEqual((-123, -123, 1100), self.lab.playback_bounds(row, self.lab.settings_for(row)))
        directory, setup = self.lab.prepare(row)
        self.assertEqual(setup["presses"], [[], [], [], []])
        self.assertTrue((directory / "timeline.bin").is_file())
        self.assertFalse(self.lab.bookmarks)
        copy = self.file.with_name("Another name.slp")
        copy.write_bytes(original)
        self.assertEqual(self.lab.command("open_replay", path=copy)["selected_id"], row["id"])
        self.assertEqual(len(self.lab.personal), 1)
        self.assertEqual(original, self.file.read_bytes())

    def test_mark_stays_at_exact_frame_on_original_tape_after_reopen_and_source_deletion(self):
        self.lab.command("open_replay", path=self.file)
        full = self.lab.selection()
        self.lab.set_clip_range(full, 0, 90)
        state = self.lab.command("mark_moment", id=full["id"], frame=750)
        saved = state["marked_moment"]
        self.assertEqual((state["selected_id"], state["marked_frames"]), (full["id"], [750]))
        row = self.lab.personal[saved]
        self.assertEqual((row["kind"], row["marker"], row["asset"]), ("custom", 750, full["asset"]))
        self.assertEqual((390, 930), self.lab.preview_range(row)[1:])
        self.lab.rename_situation(saved, "Missed landing")
        duplicate = self.lab.command("mark_moment", id=full["id"], frame=750)
        self.assertEqual(duplicate["marked_moment"], saved)
        self.assertEqual(self.lab.personal[saved]["title"], "Missed landing")
        self.assertEqual(self.lab.mark_moment(full["id"], 1100)["marker"], 1100)
        self.assertEqual(self.lab.mark_moment(full["id"], -123)["marker"], -123)
        self.file.unlink()
        self.lab.close()
        self.lab = LabSession(self.profile, scan=False)
        self.lab.command("delete", id=full["id"])
        self.lab.command("select", id=saved)
        directory, _ = self.lab.prepare(self.lab.selection())
        self.assertTrue((directory / "reference.csv").is_file())
        self.assertEqual(self.lab.preview_range(self.lab.selection())[1:], (390, 930))
        with self.assertRaisesRegex(ValueError, "open replay"):
            self.lab.command("mark_moment", id=full["id"], frame=600)

    def test_invalid_file_and_out_of_range_mark_leave_current_source_intact(self):
        self.lab.command("open_replay", path=self.file)
        full = self.lab.selection()
        for frame in (-124, 1101, 0.5):
            with self.assertRaisesRegex(ValueError, "inside the replay"):
                self.lab.command("mark_moment", id=full["id"], frame=frame)
        bad = self.file.with_name("Incomplete.slp")
        bad.write_bytes(b"not a replay")
        with self.assertRaises(ValueError):
            self.lab.command("open_replay", path=bad)
        self.assertEqual(self.lab.selected_id, full["id"])
        self.assertEqual(list(self.lab.personal), [full["id"]])
        self.assertEqual([p.name for p in (self.profile / "authored").iterdir()], [full["asset"]])

    def test_player_names_survive_import_mark_and_older_saved_library(self):
        game(self.file, display_names={1: "Cedar", 2: "Maple"})
        self.lab.command("open_replay", path=self.file)
        full = self.lab.selection()
        mark = self.lab.mark_moment(full["id"], -117)
        for row in (full, mark):
            self.assertEqual((row["player_name"], row["opponent_name"]), ("Cedar", "Maple"))

        self.lab.close()
        self.file.unlink()
        catalog = self.profile / "situations.json"
        old_rows = json.loads(catalog.read_text(encoding="utf-8"))
        for row in old_rows.values():
            for key in ("player_name", "opponent_name", "connect_code", "opponent_code"):
                row.pop(key)
        catalog.write_text(json.dumps(old_rows), encoding="utf-8")
        self.lab = LabSession(self.profile, scan=False)
        for row in (self.lab.all_rows()[full["id"]], self.lab.all_rows()[mark["id"]]):
            self.assertEqual((row["player_name"], row["opponent_name"], row["opponent_code"]),
                             ("Cedar", "Maple", "RIVAL#4"))
        self.assertEqual(json.loads(catalog.read_text(encoding="utf-8")), old_rows)
