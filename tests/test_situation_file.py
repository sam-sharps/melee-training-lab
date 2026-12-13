"""Public .mtlab exchange format, exercised with independent profiles."""
import json
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from session import LabSession, MACHINE_SETTINGS
from test_replay_store import game


class SituationFileTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.lab = LabSession(self.root / "sender", scan=False)
        self.friend = LabSession(self.root / "receiver", scan=False)
        self.addCleanup(self.lab.close)
        self.addCleanup(self.friend.close)
        self.slp = self.root / "unmarked.slp"
        game(self.slp, frames=[(n, 0) for n in range(-123, 601)], rival_buttons={},
             display_names={1: "Cedar", 2: "Maple"})
        self.replay = self.lab.command("open_replay", path=self.slp)["selected_id"]
        self.file = self.root / "Review.mtlab"

    def export(self):
        return self.lab.command("export_situation", id=self.replay, path=self.file)["exported_count"]

    def test_empty_slot_does_not_break_a_shared_recording(self):
        slots = self.lab.slots_dir(self.lab.selection())
        slots.mkdir(parents=True)
        (slots / "slot1.pad").touch()
        (slots / "slot2.pad").write_bytes(struct.pack("<8sI", b"MLABSLO1", 0))
        (slots / "slot3.pad").write_bytes(struct.pack("<8sI", b"MLABSLO1", 1) + bytes(8))
        self.assertEqual(self.lab.snapshot()["slot_frames"], {3: 1})
        self.export()
        with ZipFile(self.file) as archive:
            files = json.loads(archive.read("manifest.json"))["situations"][0]["files"]
            self.assertEqual([name for name in files if name.endswith(".pad")], ["slot3.pad"])
        state = self.friend.command("open_replay", path=self.file)
        self.assertEqual(state["slot_frames"], {3: 1})

    def test_full_game_with_marks_preserves_bounds_slot_and_source_on_reshare(self):
        raw = self.slp.read_bytes()
        self.slp.unlink()
        a, b = [self.lab.mark_moment(self.replay, f) for f in (150, 300)]
        self.lab.rename_situation(a["id"], "Up throw → fair")
        self.lab.command("notes", id=a["id"], text="Try it again\nOne frame earlier")
        self.lab.set_clip_range(a, 102, 168)
        self.lab.set_clip_range(b, 311, 311)
        self.lab.command("select", id=a["id"])
        self.lab.command("weight", slot=3, value=67)
        slot = struct.pack("<8sI", b"MLABSLO1", 2) + bytes(range(16))
        self.lab.slots_dir(a).mkdir(parents=True, exist_ok=True)
        (self.lab.slots_dir(a) / "slot3.pad").write_bytes(slot)
        copy = self.lab.keep("Separate exercise", "", a)
        self.assertNotIn("replay_id", self.lab.personal[copy])
        self.lab.personal[copy]["replay_id"] = self.replay  # legacy standalone copy
        self.assertEqual(self.export(), 3)
        with ZipFile(self.file) as archive:
            self.assertEqual(archive.read("original.slp"), raw)
            encoded = archive.read("manifest.json")
            self.assertNotIn(str(self.root).encode(), encoded)
            manifest = json.loads(encoded)
            self.assertEqual(manifest["version"], 1)
            for entry in manifest["situations"]:
                self.assertFalse(entry["settings"].keys() & MACHINE_SETTINGS)
        state = self.friend.command("open_replay", path=self.file)
        self.assertEqual(state["marked_frames"], [150, 300])
        identity = state["selected_id"]
        self.assertNotEqual(identity, self.replay)
        marks = sorted((r for r in state["situations"] if r.get("replay_id") == identity),
                       key=lambda r: r["marker"])
        self.assertEqual(len(marks), 2)
        a, b = marks
        self.assertEqual((a["player_name"], a["opponent_name"]), ("Cedar", "Maple"))
        self.assertEqual((a["title"], a["notes"]), ("Up throw → fair", "Try it again\nOne frame earlier"))
        self.assertEqual(self.friend.preview_range(a)[1:], (102, 168))
        self.assertEqual(self.friend.preview_range(b)[1:], (311, 311))
        self.assertEqual((self.friend.slots_dir(a) / "slot3.pad").read_bytes(), slot)
        self.assertEqual(self.friend.weights_for(a)["3"], 67)
        self.assertFalse((self.friend.slots_dir(b) / "slot3.pad").exists())
        self.friend.remove_saved(identity)
        again = self.root / "One.mtlab"
        self.assertEqual(self.friend.command("export_situation", id=a["id"], path=again)["exported_count"], 1)
        with ZipFile(again) as archive:
            self.assertEqual(archive.read("original.slp"), raw)

    def test_legacy_import_with_only_native_data_and_repeat_open_are_independent(self):
        folder, _ = self.lab.prepare(self.lab.selection())
        (folder / "source.slp").unlink()
        self.export()
        with ZipFile(self.file) as archive:
            self.assertNotIn("original.slp", archive.namelist())
        first, second = [self.friend.open_replay(self.file) for _ in range(2)]
        self.assertNotEqual(first, second)
        self.friend.remove_saved(first)
        saved, _ = self.friend.prepare(self.friend.personal[second])
        self.assertEqual((folder / "timeline.bin").read_bytes(), (saved / "timeline.bin").read_bytes())

    def test_invalid_files_and_write_failures_leave_existing_library_intact(self):
        self.export()
        self.friend.open_replay(self.file)
        catalog = self.friend.data / "situations.json"
        def state():
            return catalog.read_bytes(), set(self.friend.personal), set((self.friend.data / "authored").iterdir())
        before = state()
        with ZipFile(self.file) as archive:
            contents = {key: archive.read(key) for key in archive.namelist()}
        broken = self.root / "bad.mtlab"
        for fault in ("extra path", "bad block", "version", "port", "parent", "time", "machine", "truncated"):
            with self.subTest(fault=fault):
                files = contents.copy()
                manifest = json.loads(files["manifest.json"])
                item = manifest["situations"][0]
                if fault == "extra path":
                    files["../outside"] = b"ignored"
                elif fault == "bad block":
                    files["blocks/" + item["files"]["timeline.bin"][0]] = b"wrong"
                elif fault == "version":
                    manifest["version"] = 99
                elif fault == "port":
                    item["setup"]["players"][0]["port"] = 4
                elif fault == "parent":
                    item["parent"] = 0
                elif fault == "time":
                    item["end"] = 601
                elif fault == "machine":
                    item["settings"]["replay_dirs"] = ["/somewhere/else"]
                elif fault == "truncated":
                    item["files"]["timeline.bin"].clear()
                files["manifest.json"] = json.dumps(manifest).encode()
                with ZipFile(broken, "w") as archive:
                    for key, value in files.items():
                        archive.writestr(key, value)
                with self.assertRaises(ValueError):
                    self.friend.open_replay(broken)
                self.assertEqual(state(), before)
        with patch("situation_file.write_json", side_effect=[None, OSError("Full disk")]):
            with self.assertRaises(OSError):
                self.friend.open_replay(self.file)
        self.assertEqual(state(), before)
        original = self.file.read_bytes()
        with patch("situation_file._encode", side_effect=OSError("Full disk")):
            with self.assertRaises(OSError):
                self.export()
        self.assertEqual(self.file.read_bytes(), original)
