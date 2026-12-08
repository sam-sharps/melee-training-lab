"""A library note belongs to the marked frame, even if selection changes before saving."""

from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from engine_session import write_json
from session import LabSession
from test_replay_store import TEST_CODE, game


class SituationNotesTests(unittest.TestCase):
    def test_two_bookmarks_from_one_replay_keep_independent_notes(self):
        # Exercise the library scan and note store without background preview
        # imports still writing into the temporary directory during teardown.
        with tempfile.TemporaryDirectory() as folder, patch.object(LabSession, "preload_originals"):
            root = Path(folder)
            source = root / "games"
            source.mkdir()
            replay = source / "Game_20260917T130806.slp"
            game(replay)
            contents = replay.read_bytes()
            write_json(
                root / "preferences.json", {"settings": {"replay_dir": str(source), "connect_code": TEST_CODE}}
            )
            session = LabSession(root)
            self.addCleanup(session.close)
            session.scan_thread.join()
            first, second = session.bookmarks
            session.command("select", id=second)
            session.command("notes", id=first, text="Cover the platform.")
            session.command("notes", id=second, text="Try a later aerial.")
            session.command("scan")
            session.scan_thread.join()
            self.assertEqual(session.snapshot()["notes"], "Try a later aerial.")
            session.close()

            reopened = LabSession(root)
            self.addCleanup(reopened.close)
            reopened.scan_thread.join()
            self.assertEqual(
                reopened.command("select", id=first)["notes"], "Cover the platform."
            )
            self.assertEqual(
                reopened.command("select", id=second)["notes"], "Try a later aerial."
            )
            self.assertFalse(reopened.engine.running())
            self.assertEqual(replay.read_bytes(), contents)
