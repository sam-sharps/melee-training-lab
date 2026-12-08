"""Physical button bookmarks, player identity and migration of a D-pad-only index."""
from contextlib import closing
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from frame_inputs import BUTTONS
import replay_sources
import replay_store as replay
from session import LabSession
from test_replay_store import TEST_CODE, game


class BookmarkTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.folder = self.root / "Slippi"
        self.folder.mkdir()
        self.replay = self.folder / "game.slp"
        self.db = self.root / "profile" / "library.sqlite3"

    def write_presses(self, presses, *, rival=None):
        first, last = min(presses) - 1, max(presses) + 1
        game(self.replay, frames=[(f, presses.get(f, 0)) for f in range(first, last + 1)],
             rival_buttons=rival or {})

    def scan(self, sequence, code=TEST_CODE):
        return replay_sources.scan_library(self.folder, self.db, code, sequence=sequence)

    def frames(self, sequence, code=TEST_CODE):
        return [m["frame"] for m in self.scan(sequence, code)["markers"]]

    def test_order_and_one_second_from_first_to_last(self):
        left, down, right = (BUTTONS[name] for name in ("Left", "Down", "Right"))
        self.write_presses({5: left, 10: down, 15: BUTTONS["A"], 65: right,
                            70: left, 71: down, 131: right,
                            140: left | down, 142: right,
                            150: left, 151: right, 152: down})
        self.assertEqual([65], self.frames(["Left", "Down", "Right"]))
        self.assertEqual([152], self.frames(["Left", "Right", "Down"]))
        self.assertEqual(0, self.scan(["A"])["parsed"])
        self.assertEqual([15], self.frames(["A"]))

    def test_repeated_button_requires_fresh_presses_nonoverlapping_and_one_player(self):
        down = BUTTONS["Down"]
        self.write_presses({0: down, 1: down, 5: down, 10: down, 12: down,
                            20: down, 21: down, 24: down, 40: down},
                           rival={30: down, 35: down})
        self.assertEqual([24, 10], self.frames(["Down"] * 3, ""))
        self.assertEqual([35], self.frames(["Down"] * 2, "RIVAL#4"))
        self.assertEqual([40, 35, 30, 24, 20, 12, 10, 5, 0], self.frames(["Down"], ""))

    def test_arbitrary_physical_buttons_exclude_predicted_and_unfinalized_inputs(self):
        a, b = BUTTONS["A"], BUTTONS["B"]
        game(self.replay, partial=True, frames=[(-123, b), (-122, 0), (-121, a),
             (-120, b), (-120, 0), (-119, a), (-118, a | b), (-117, 0), (-116, b)],
             rival_buttons={-120: b})
        self.assertEqual([-118], self.frames(["A", "B"]))
        self.assertEqual([-118], self.frames(["B"]))
        self.assertEqual([-120], self.frames(["B"], "RIVAL#4"))

    def test_identity_fallback_only_accepts_human_ports(self):
        game(self.replay)
        metadata, _ = replay._inspect(self.replay)
        metadata["players"][1]["type"] = 1  # CPU-controlled port
        records = [(str(self.replay), json.dumps(metadata), None)]
        self.assertEqual({1}, {m["port"] for m in replay._results(records, "")["markers"]})
        metadata["players"][1].update(type=0, code=TEST_CODE)
        duplicated = [(str(self.replay), json.dumps(metadata), None)]
        self.assertEqual([], replay._results(duplicated, TEST_CODE)["markers"])
        self.assertEqual({1, 2}, {m["port"] for m in replay._results(duplicated, "")["markers"]})

    def test_legacy_cache_and_ids_survive_new_sequences_and_restart(self):
        self.write_presses({1: 4, 3: 4, 6: BUTTONS["B"]})
        original = self.scan(["Down"])["markers"]
        with closing(replay._db(self.db)) as db, db:
            packed, = db.execute("SELECT summary FROM replay_index").fetchone()
            summary = json.loads(packed)
            del summary["button_edges"]
            db.execute("UPDATE replay_index SET version=1, summary=?", (json.dumps(summary),))
        self.assertEqual(0, self.scan(["Down", "Down"])["parsed"])
        self.assertEqual([3], self.frames(["Down", "Down"]))
        self.assertEqual(original, replay_sources.load_library(self.db, self.folder, TEST_CODE)["markers"])
        changed = self.scan(["B"])
        self.assertEqual((1, [6]), (changed["parsed"], [m["frame"] for m in changed["markers"]]))
        self.assertEqual(original, self.scan(["Down"])["markers"])
        with patch.object(LabSession, "preload_originals"):
            session = LabSession(self.db.parent, scan=False)
            self.addCleanup(session.close)
            session.command("scan", replay_dir=str(self.folder), connect_code=TEST_CODE, bookmark_sequence=["B"])
            session.scan_thread.join(5)
            self.assertEqual([6], [b["frame"] for b in session.bookmarks.values()])
            reopened = LabSession(self.db.parent)
            self.addCleanup(reopened.close)
            reopened.scan_thread.join(5)
            self.assertEqual(["B"], reopened.settings["bookmark_sequence"])
            self.assertEqual(set(session.bookmarks), set(reopened.bookmarks))
            for invalid in ([], ["Up"] * 4, ["No button"], "B"):
                with self.assertRaisesRegex(ValueError, "one to three"):
                    reopened.command("scan", bookmark_sequence=invalid)
