import os
import shutil
import tempfile
import threading
import unittest
from pathlib import Path
from unittest.mock import patch

import replay_sources as sources
import replay_store
from session import LabSession
from test_replay_store import TEST_CODE, game


class ReplaySourcesTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.primary = self.root / "Slippi"
        self.extra = self.root / "Unlocked"
        self.nested = self.primary / "month"
        self.nested.mkdir(parents=True)
        self.extra.mkdir()
        self.source = self.nested / "Game_20261018T123400.slp"
        game(self.source)
        self.db = self.root / "state" / "library.sqlite3"

    def test_primary_ids_survive_copies_equal_sizes_and_overlaps(self):
        original = sources.scan_library(self.primary, self.db)["markers"]
        shutil.copyfile(self.source, self.extra / "renamed.slp")
        extra = self.extra / "another.slp"
        # Same size and matchup, but a different replay (Game End method).
        data = self.source.read_bytes()
        extra.write_bytes(data[:-1] + b"\x02")
        folders = [self.primary, self.nested, self.extra, self.primary]
        combined = sources.scan_library(folders, self.db)
        self.assertEqual((3, 2, 1), (combined["games"], combined["parsed"], combined["cached"]))
        self.assertEqual(original, [m for m in combined["markers"] if Path(m["path"]) == self.source])
        self.assertEqual({self.source, extra}, {Path(m["path"]) for m in combined["markers"]})
        self.assertEqual(6, len(combined["markers"]))
        self.assertEqual(combined["markers"], sources.load_library(self.db, folders)["markers"])
        self.assertEqual(original, sources.load_library(self.db, self.primary)["markers"])
        self.assertEqual(0, sources.scan_library(folders, self.db)["parsed"])

    def test_cached_names_follow_the_port_that_marked_the_game(self):
        game(self.source, display_names={2: "かえる"})
        replay_store.scan_library(self.primary, self.db)
        self.source.unlink()
        first = sources.load_library(self.db, self.primary, TEST_CODE)["markers"][0]
        rival = sources.load_library(self.db, self.primary, "RIVAL#4")["markers"][0]
        self.assertEqual((first["player_name"], first["opponent_name"], first["opponent_code"]),
                         (TEST_CODE, "かえる", "RIVAL#4"))
        self.assertEqual((rival["player_name"], rival["opponent_name"]), ("かえる", TEST_CODE))
        unknown = sources.replay_names([dict(port=0), dict(port=1, name="", code="")], 0)
        self.assertEqual((unknown["player_name"], unknown["opponent_name"]), ("", ""))

    def test_name_from_legacy_netplay_metadata(self):
        def string(value):
            encoded = value.encode("utf-8")
            return b"U" + bytes([len(encoded)]) + encoded

        # Old Slippi clients stored the display name in the UBJSON footer.
        with self.source.open("ab") as f:
            f.write(string("metadata") + b"{" + string("players") + b"{" + string("2") + b"{" +
                    string("names") + b"{" + string("netplay") + b"S" + string("Éclair") + b"}}}}}")
        mark = sources.scan_library(self.primary, self.db, TEST_CODE)["markers"][0]
        self.assertEqual((mark["opponent_name"], mark["opponent_code"]), ("Éclair", "RIVAL#4"))

    def test_changing_root_and_deleting_file_drops_stale_marks(self):
        original = sources.scan_library(self.nested, self.db)["markers"]
        expanded = sources.scan_library([self.nested, self.primary], self.db)
        self.assertEqual(original, expanded["markers"])
        self.assertEqual(0, expanded["parsed"])
        self.source.unlink()
        self.assertEqual([], sources.scan_library(self.nested, self.db)["markers"])
        game(self.source)
        self.assertEqual(original, sources.scan_library(self.nested, self.db)["markers"])
        self.source.unlink()
        self.assertEqual([], sources.scan_library(self.primary, self.db)["markers"])

    def test_new_copy_in_same_folder_keeps_existing_bookmarks(self):
        original = sources.scan_library(self.primary, self.db)["markers"]
        shutil.copyfile(self.source, self.primary / "00 copy.slp")
        self.assertEqual(original, sources.scan_library(self.primary, self.db)["markers"])

    def test_unidentified_player_and_missing_folder(self):
        # Unlabeled games have physical D-pad presses on both ports. Neither
        # player's presses belong to a library without a matching identity.
        unknown = self.extra / "offline.slp"
        encoded = TEST_CODE.replace("#", "＃").encode("cp932")
        data = self.source.read_bytes()
        self.assertIn(encoded, data)
        unknown.write_bytes(data.replace(encoded, b"\0" * len(encoded)))
        missing = self.root / "missing"
        result = sources.scan_library([missing, self.primary, self.extra], self.db, TEST_CODE)
        self.assertEqual(1, result["skipped"])
        self.assertEqual({self.source}, {Path(m["path"]) for m in result["markers"]})
        self.assertEqual([-116, -119], [m["frame"] for m in result["markers"]])
        self.assertEqual([missing], [Path(e["path"]) for e in result["errors"]])

    def test_locating_a_moved_folder_retains_the_marked_frame_and_its_work(self):
        with patch.object(LabSession, "preload_originals"):
            session = LabSession(self.db.parent, scan=False)
            self.addCleanup(session.close)
            session.command("scan", replay_dir=str(self.primary), replay_dirs=[str(self.extra)], connect_code=TEST_CODE)
            session.scan_thread.join()
            selected = next(iter(session.bookmarks))
            root = session.bookmarks[selected]
            session.command("select", id=selected)
            session.command("rename_situation", id=selected, title="Throw coverage")
            session.command("notes", id=selected, text="React after the grab")
            session.workspace.update(root, "practice", {"frame": -116, "paused": True})
            session.personal["saved"] = dict(root, kind="version", id="saved", root_id=selected, parent_id=selected,
                                              asset="saved", title="Marth waits")
            session.personal["saved"].pop("path")
            session.personal["copy"] = dict(root, kind="custom", id="copy", title="Library copy")
            session.store_rows()
            moved = self.root / "Slippi new"
            self.primary.rename(moved)
            new_file = moved / self.source.relative_to(self.primary)
            stamp = new_file.stat().st_mtime_ns
            os.utime(new_file, ns=(stamp, stamp + 3_000_000_000))
            session.command("scan")
            session.scan_thread.join()
            self.assertEqual([str(self.primary)], session.scan["missing_folders"])
            session.command("scan", replay_dir=str(moved), folder_replacements={str(self.primary): str(moved)})
            session.scan_thread.join()
            self.assertEqual([], session.scan["missing_folders"])
            self.assertEqual(selected, session.selected_id)
            # The scanner normalizes Windows folder casing. Check that the
            # live paths resolve to the moved file and retain the old identity.
            self.assertTrue(new_file.samefile(session.personal["copy"]["path"]))
            row = session.all_rows()[selected]
            self.assertTrue(new_file.samefile(row["path"]))
            self.assertEqual((self.source, stamp), (Path(row["original_path"]), row["original_mtime_ns"]))
            self.assertEqual(("Throw coverage", "React after the grab"), (row["title"], row["notes"]))
            self.assertEqual(["Marth waits"], [r["title"] for r in session.version_family(session.all_rows(), row)
                                               if r["kind"] == "version"])
            self.assertEqual(-116, session.workspace.get(row, "practice")["frame"])
            self.assertNotIn("pending_replay_moves", session.prefs)
            session.close()
            reopened = LabSession(self.db.parent)
            self.addCleanup(reopened.close)
            reopened.scan_thread.join()
            self.assertTrue(new_file.samefile(reopened.bookmarks[selected]["path"]))
            self.assertEqual(selected, reopened.selected_id)

    def test_same_size_other_inputs_do_not_inherit_bookmarks_after_a_move(self):
        original = sources.scan_library(self.primary, self.db)["markers"]
        moved = self.extra / "renamed"
        self.primary.rename(moved)
        new_file = moved / self.source.relative_to(self.primary)
        # This byte changes no field in the legacy match summary.
        data = new_file.read_bytes()
        new_file.write_bytes(data[:-1] + b"\x02")
        sources.relocate_folders(self.db, {self.primary: moved}, replay_store.DEFAULT_CODE, {})
        updated = sources.scan_library(moved, self.db)["markers"]
        self.assertEqual(len(original), len(updated))
        self.assertFalse({m["id"] for m in original} & {m["id"] for m in updated})

    def test_old_index_without_hashes_and_two_successive_folder_moves(self):
        original = replay_store.scan_library(self.primary, self.db)["markers"]
        first = self.root / "A"
        second = self.root / "B"
        self.primary.rename(first)
        sources.relocate_folders(self.db, {self.primary: first}, replay_store.DEFAULT_CODE, {})
        moved = sources.scan_library(first, self.db)["markers"]
        self.assertEqual([m["id"] for m in original], [m["id"] for m in moved])
        first.rename(second)
        sources.relocate_folders(self.db, {first: second}, replay_store.DEFAULT_CODE, {})
        moved_again = sources.scan_library(second, self.db)["markers"]
        self.assertEqual([m["id"] for m in original], [m["id"] for m in moved_again])
        self.assertEqual(self.source, Path(moved_again[0]["original_path"]))

    def test_failed_relocation_is_reported_and_retried_on_startup(self):
        with patch.object(LabSession, "preload_originals"):
            session = LabSession(self.db.parent, scan=False)
            self.addCleanup(session.close)
            session.command("scan", replay_dir=str(self.primary))
            session.scan_thread.join()
            original = set(session.bookmarks)
            moved = self.root / "Moved"
            self.primary.rename(moved)
            with patch.object(sources, "relocate_folders", side_effect=OSError("Index unavailable")):
                session.command("scan", replay_dir=str(moved), folder_replacements={str(self.primary): str(moved)})
                session.scan_thread.join()
            self.assertIn("Index unavailable", session.scan["message"])
            self.assertGreater(session.scan["errors"], 0)
            session.close()
            reopened = LabSession(self.db.parent)
            self.addCleanup(reopened.close)
            reopened.scan_thread.join()
            self.assertEqual(original, set(reopened.bookmarks))
            self.assertNotIn("pending_replay_moves", reopened.prefs)

    def test_session_remembers_replay_folders_after_switching_situations(self):
        with patch.object(LabSession, "preload_originals"):
            session = LabSession(self.db.parent, scan=False)
            self.addCleanup(session.close)
            session.command("scan", replay_dir=str(self.primary), replay_dirs=[str(self.extra), str(self.extra)], connect_code=TEST_CODE)
            session.scan_thread.join()
            first, second = session.bookmarks
            session.command("select", id=first)
            session.command("select", id=second)
            expected = [str(self.primary), str(self.extra)]
            self.assertEqual(expected, sources.configured_folders(session.settings))
            reopened = LabSession(self.db.parent, scan=False)
            self.addCleanup(reopened.close)
            self.assertEqual(expected, sources.configured_folders(reopened.settings))

    def test_changing_sources_during_scan_uses_latest_choice_and_preserves_selection(self):
        replay = self.extra / "Game_20261129T101100.slp"
        game(replay)
        desired = replay_store.scan_library(self.extra, self.root / "reference.sqlite3", TEST_CODE)["markers"][-1]["id"]
        entered, resume = threading.Event(), threading.Event()
        calls = []
        scan = sources.scan_library

        def delayed(folders, *args):
            calls.append(folders)
            result = scan(folders, *args)
            if len(calls) == 1:
                entered.set()
                if not resume.wait(5):
                    raise TimeoutError("The test did not update the sources")
            return result

        session = LabSession(self.db.parent, scan=False)
        self.addCleanup(session.close)
        session.selected_id = desired
        with patch.object(sources, "scan_library", side_effect=delayed), \
                patch.object(session, "preload_originals") as preload, \
                patch.object(session, "accept_scan", wraps=session.accept_scan) as accepted:
            session.command("scan", replay_dir=str(self.primary), connect_code=TEST_CODE)
            try:
                self.assertTrue(entered.wait(5))
                session.command("scan", replay_dir=str(self.nested))
                session.command("scan", replay_dir=str(self.extra))
            finally:
                resume.set()
            session.scan_thread.join(5)
            self.assertFalse(session.scan["running"])
            self.assertEqual([(str(self.primary),), (str(self.extra),)], calls)
            self.assertEqual(desired, session.selected_id)
            self.assertEqual({replay}, {Path(row["path"]) for row in session.bookmarks.values()})
            accepted_paths = {Path(mark["path"]) for args, _ in accepted.call_args_list for mark in args[0]["markers"]}
            self.assertEqual({replay}, accepted_paths)
            preload.assert_called_once()
        reopened = LabSession(self.db.parent, scan=False)
        self.addCleanup(reopened.close)
        self.assertEqual(str(self.extra), reopened.settings["replay_dir"])


if __name__ == "__main__":
    unittest.main()
