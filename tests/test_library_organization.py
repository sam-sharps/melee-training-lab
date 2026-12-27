"""Library organization uses persistent situation IDs independently of playback."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from engine_session import write_json
from session import LabSession
from test_replay_store import TEST_CODE, game


class LibraryOrganizationTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name)
        self.session = self.open_library()

    def open_library(self, *, scan=False):
        lab = LabSession(self.directory, scan=scan)
        self.addCleanup(lab.close)
        if scan:
            lab.scan_thread.join()
        return lab

    def add_family(self):
        lab = self.session
        root = lab.make_row("custom", "Training", "Marth", "Falco", "Battlefield", "Keep this note")
        child = dict(root, id="option", kind="version", root_id=root["id"], parent_id=root["id"],
                     asset="option-recording", title="Fast fall")
        lab.personal.update({root["id"]: root, child["id"]: child})
        lab.store_rows()
        return root, child

    def test_names_and_folders_follow_individual_bookmarks_across_rescan_and_restart(self):
        games = self.directory / "games"
        games.mkdir()
        replay = games / "Game_20260917T130806.slp"
        game(replay)
        original = replay.read_bytes()
        write_json(self.directory / "preferences.json", {"settings": {"replay_dir": str(games), "connect_code": TEST_CODE}})
        with patch.object(LabSession, "preload_originals"):
            lab = self.open_library(scan=True)
            first, second = lab.bookmarks
            lab.command("select", id=second)
            lab.command("notes", id=first, text="Earlier up tilt")
            added = lab.command("create_folder", name=" Punishes ", situation_id=first)
            folder = added["created_folder_id"]
            lab.command("rename_situation", id=first, title=" Corner escape ")
            drill = next(iter(lab.builtins))
            lab.command("rename_situation", id=drill, title="Warm-up")
            lab.command("scan")
            lab.scan_thread.join()
            lab.close()
            reopened = self.open_library(scan=True)
            rows = reopened.all_rows()
            self.assertEqual(reopened.selected_id, second)
            self.assertEqual(reopened.snapshot()["library_folders"], [{"id": folder, "name": "Punishes"}])
            self.assertEqual((rows[first]["title"], rows[first]["folder_id"]),
                             ("Corner escape", folder))
            self.assertEqual(rows[first]["notes"], "Earlier up tilt")
            self.assertIsNone(rows[second]["folder_id"])
            self.assertEqual(rows[second]["title"], "")
            self.assertEqual(rows[drill]["title"], "Warm-up")
            for identity in (first, drill):
                reopened.command("rename_situation", id=identity, title=" ")
            rows = reopened.all_rows()
            self.assertEqual((rows[first]["title"], rows[drill]["title"]), ("", reopened.builtins[drill]["title"]))
            self.assertEqual(reopened.library_layout["titles"], {})
            self.assertEqual(replay.read_bytes(), original)

    def test_moving_or_removing_a_folder_keeps_the_entire_recording_family(self):
        lab = self.session
        root, child = self.add_family()
        lab.selected_id = root["id"]
        lab.workspace.update(child, "practice", {"frame": 461, "paused": True})
        folder = lab.command("create_folder", name="Edgeguards")["created_folder_id"]
        moved = lab.command("move_situation", id=child["id"], folder_id=folder)
        self.assertEqual([row["folder_id"] for row in moved["versions"]], [folder, folder])
        lab.command("rename_situation", id=root["id"], title="Side platform")
        lab.command("rename_situation", id=child["id"], title="Late aerial")
        renamed = lab.command("rename_folder", id=folder, name="Recoveries")
        self.assertEqual(renamed["library_folders"], [{"id": folder, "name": "Recoveries"}])
        # Descendants created later inherit membership too, even across a restart.
        nested = dict(child, id="reply", title="Jump", parent_id=child["id"])
        lab.personal[nested["id"]] = nested
        lab.store_rows()
        reopened = self.open_library()
        members = [root["id"], child["id"], nested["id"]]
        self.assertTrue(all(reopened.all_rows()[key]["folder_id"] == folder for key in members))
        self.assertEqual(reopened.all_rows()[root["id"]]["title"], "Side platform")
        self.assertEqual(reopened.all_rows()[child["id"]]["title"], "Late aerial")
        self.assertEqual(reopened.workspace.get(child, "practice")["frame"], 461)
        reopened.command("move_situation", id=root["id"], folder_id=None)
        self.assertTrue(all(reopened.all_rows()[key]["folder_id"] is None for key in members))
        reopened.command("move_situation", id=nested["id"], folder_id=folder)
        reopened.command("delete_folder", id=folder)
        final = self.open_library()
        self.assertEqual(final.snapshot()["library_folders"], [])
        self.assertTrue(all(final.all_rows()[key]["folder_id"] is None for key in members))
        self.assertEqual(final.all_rows()[child["id"]]["asset"], child["asset"])

    def test_hidden_mark_survives_rescan_and_restart_without_hiding_other_marks(self):
        games = self.directory / "games"
        games.mkdir()
        replay = games / "Game_20260917T130806.slp"
        game(replay)
        original = replay.read_bytes()
        write_json(self.directory / "preferences.json", {"settings": {"replay_dir": str(games), "connect_code": TEST_CODE}})
        with patch.object(LabSession, "preload_originals"):
            lab = self.open_library(scan=True)
            first, second = lab.bookmarks
            lab.command("select", id=first)
            lab.command("notes", id=first, text="Check DI")
            lab.command("create_folder", name="Check later", situation_id=first)
            lab.personal["child"] = dict(lab.bookmarks[first], id="child", kind="version", parent_id=first, root_id=first)
            lab.store_rows()
            lab.command("set_bookmark_hidden", id=first, hidden=True)
            self.assertEqual(lab.selected_id, first)
            lab.command("scan")
            lab.scan_thread.join()
            self.assertTrue(lab.all_rows()[first]["hidden"])
            lab.command("select", id="child")
            lab.close()
            reopened = self.open_library(scan=True)
            rows = reopened.all_rows()
            self.assertTrue(rows[first]["hidden"])
            self.assertTrue(rows["child"]["hidden"])
            self.assertFalse(rows[second]["hidden"])
            self.assertEqual(reopened.selected_id, second)
            reopened.command("set_bookmark_hidden", id=second, hidden=True)
            self.assertIsNone(self.open_library(scan=True).selected_id)
            reopened.command("set_bookmark_hidden", id=first, hidden=False)
            restored = self.open_library(scan=True)
            self.assertEqual(restored.selected_id, "child")
            self.assertFalse(restored.all_rows()["child"]["hidden"])
            self.assertEqual(restored.all_rows()[first]["notes"], "Check DI")
            self.assertEqual(restored.all_rows()[first]["folder_id"], rows[first]["folder_id"])
            self.assertEqual(replay.read_bytes(), original)

    def test_invalid_names_stale_rows_and_write_errors_leave_previous_layout_intact(self):
        lab = self.session
        root, child = self.add_family()
        folder = lab.command("create_folder", name="Takes")["created_folder_id"]
        drill = next(iter(lab.builtins))
        for action, args in (
            ("create_folder", {"name": " TAKES ", "situation_id": root["id"]}),
            ("create_folder", {"name": "unused", "situation_id": "missing"}),
            ("rename_folder", {"id": folder, "name": " "}),
            ("move_situation", {"id": child["id"], "folder_id": "missing"}),
            ("rename_situation", {"id": child["id"], "title": ""}),
            ("set_bookmark_hidden", {"id": drill, "hidden": True}),
        ):
            with self.subTest(action=action), self.assertRaises(ValueError):
                lab.command(action, **args)
        with patch("session.write_json", side_effect=OSError("disk full")):
            for action, args in (
                ("create_folder", {"name": "New", "situation_id": root["id"]}),
                ("rename_situation", {"id": drill, "title": "New drill"}),
                ("rename_situation", {"id": child["id"], "title": "New child"}),
                ("move_situation", {"id": child["id"], "folder_id": folder}),
                ("delete_folder", {"id": folder}),
            ):
                with self.subTest(action=action), self.assertRaises(OSError):
                    lab.command(action, **args)
        self.assertEqual(lab.snapshot()["library_folders"], [{"id": folder, "name": "Takes"}])
        self.assertIsNone(lab.all_rows()[root["id"]]["folder_id"])
        self.assertEqual(lab.all_rows()[drill]["title"], lab.builtins[drill]["title"])
        self.assertEqual(lab.all_rows()[child["id"]]["title"], "Fast fall")

    def test_deleting_members_keeps_the_folder_and_surviving_descendants(self):
        lab = self.session
        root, child = self.add_family()
        folder = lab.command("create_folder", name="Shield", situation_id=root["id"])["created_folder_id"]
        lab.command("delete", id=root["id"])
        self.assertEqual(lab.all_rows()[child["id"]]["folder_id"], folder)
        single = lab.make_row("single", "Solo", "Fox", "Fox", "Dream Land", "")
        lab.personal["single"] = single
        lab.command("move_situation", id="single", folder_id=folder)
        lab.command("delete", id="single")
        self.assertNotIn("single", lab.library_layout["membership"])
        self.assertEqual(lab.snapshot()["library_folders"], [{"id": folder, "name": "Shield"}])
