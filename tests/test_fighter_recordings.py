from pathlib import Path
import shutil
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
import uuid

from engine_session import read_json, write_json
from fighter_recordings import FighterRecording, PROCESSED, RAW_ONLY, RecordingTape
from frame_inputs import PAD
from session import LabSession
from situation_workspace import PAD_HEADER


class FighterRecordingTests(unittest.TestCase):
    def test_identity_uses_every_button_axis_and_normalized_field_on_its_actual_frame(self):
        raw = PAD.pack(0x230, -10, 12, 38, -50, 44, 95)
        processed = PROCESSED.pack(.25, -.5, .375, -.625, .875, 0x234)
        root = FighterRecording(-123, raw, processed)
        for offset in range(len(raw) + len(processed)):
            changed = bytearray(raw + processed)
            changed[offset] ^= 1
            new = FighterRecording(-123, bytes(changed[:8]), bytes(changed[8:]))
            self.assertNotEqual(root.identity, new.identity, offset)
            self.assertEqual(root.differing_frame(new), -123)
        self.assertNotEqual(FighterRecording(-122, raw, processed).identity, root.identity)
        # The native fallback ignores the five other fields, including stale
        # bytes from old authored files, any time its first float is nonfinite.
        fallback = FighterRecording(-123, raw, RAW_ONLY)
        self.assertEqual(FighterRecording(-123, raw, RAW_ONLY[:4] + b"X" * 20).identity, fallback.identity)
        self.assertEqual(FighterRecording(-123, raw + bytes(16), RAW_ONLY * 3).identity, fallback.identity)
        self.assertNotEqual(FighterRecording(-123, bytes(16) + raw, RAW_ONLY * 3).identity, fallback.identity)


class PairSessionTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.lab = LabSession(Path(temp.name), scan=False)
        self.addCleanup(self.lab.close)
        first, count = -123, 20
        self.first, self.count = first, count
        self.setup = dict(stage_id=31, seed=87, first_frame=first, last_frame=first+count-1,
                          players=[dict(port=1, character_id=18, character="Marth"),
                                   dict(port=3, character_id=20, character="Falco")])
        self.original = self.row("Original")
        self.directory = self.lab.data / "authored" / self.original["asset"]
        self.directory.mkdir(parents=True)
        write_json(self.directory / "setup.json", self.setup)
        (self.directory / "timeline.bin").write_bytes(PAD_HEADER.pack(b"MLABPAD1", first, count) + bytes(count*32))
        (self.directory / "processed.bin").write_bytes(bytes(count*96))
        (self.directory / "seeds.bin").write_bytes(bytes(range(count*4)))
        (self.directory / "prestate.bin").write_bytes(bytes(count*64))
        (self.directory / "ucf.bin").write_bytes(bytes((0, 1, 0, 1)))
        (self.directory / "reference.csv").write_text("frame,port\n" + "".join(
            f"{i},1\n{i},3\n" for i in range(first, first+count)), encoding="ascii")
        self.solution = self.donor("Marth response", 1, 9)
        self.covered = self.donor("Expected option", 3, 6)
        self.lab.selected_id = self.original["id"]
        self.lab.use_settings(self.original)

        def select(identity, practice, frame):
            self.assertTrue(practice)
            self.lab.selected_id = identity
        self.lab.open_version = Mock(side_effect=select)

    def row(self, title, parent=None):
        identity = uuid.uuid4().hex
        row = self.lab.make_row(identity, title, "Marth", "Falco", "Battlefield", "")
        row.update(asset=identity, first_frame=self.first, last_frame=self.first + self.count - 1,
                   marker=self.first + 3)
        if parent:
            row.update(kind="version", parent_id=parent["id"], root_id=self.original["id"])
        self.lab.personal[identity] = row
        return row

    def donor(self, title, port, index):
        row = self.row(title, self.original)
        row.update(fork_frame=self.first + index, fork_port=port, recorded_end=self.first + index + 2)
        dest = self.lab.data / "authored" / row["asset"]
        shutil.copytree(self.directory, dest)
        with (dest / "timeline.bin").open("r+b") as stream:
            stream.seek(PAD_HEADER.size + (index*4+port) * PAD.size)
            stream.write(PAD.pack(0x200, -34, 51, 42, -99, 14, 200))
        with (dest / "processed.bin").open("r+b") as stream:
            stream.seek((index*4+port) * PROCESSED.size)
            stream.write(PROCESSED.pack(.1, .2, -.3, -.4, .5, 0x242))
        return row

    def matrix(self):
        state = self.lab.command("recording_matrix", id=self.lab.selected_id)
        matrix = state["recording_matrix"]
        self.assertEqual(matrix["ports"], [{"port": 1, "character": "Marth"}, {"port": 3, "character": "Falco"}])
        return {v["id"]: v for v in matrix["versions"]}

    def pair(self, title="Paired"):
        self.lab.command("pair_recordings", id=self.lab.selected_id, title=title,
                         sources={"1":self.solution["id"], "3":self.covered["id"]})
        row = self.lab.personal[self.lab.selected_id]
        return row, self.lab.data / "authored" / row["asset"]

    def test_full_reports_are_reused_and_original_world_authority_ends_before_first_difference(self):
        options = self.matrix()
        get = lambda row, port: options[row["id"]]["recordings"][str(port)]
        self.assertEqual(get(self.original, 3), get(self.solution, 3))
        self.assertEqual(get(self.original, 1), get(self.covered, 1))
        original = (self.directory / "timeline.bin").read_bytes()
        row, dest = self.pair()
        self.assertEqual((row["fork_frame"], row["fork_port"]), (self.first+6, 3))
        self.assertEqual(struct.unpack("<ii", (dest / "limits.bin").read_bytes()), (self.first+5, self.first+5))
        self.assertEqual((dest / "reference.csv").read_text().splitlines()[-1], f"{self.first+5},3")
        self.assertEqual((dest / "ucf.bin").read_bytes(), (self.directory / "ucf.bin").read_bytes())
        actual = RecordingTape(dest, self.setup)
        for port, owner in ((1, self.solution), (3, self.covered)):
            ref = RecordingTape(self.lab.data / "authored" / owner["asset"], self.setup).tracks[port]
            self.assertEqual(actual.tracks[port].processed, ref.processed)
            self.assertEqual(actual.tracks[port].raw, ref.raw)
            self.assertEqual(actual.tracks[port].identity, get(owner, port))
        self.assertEqual((self.directory / "timeline.bin").read_bytes(), original)
        self.assertEqual((row["parent_id"], row["root_id"]), (self.original["id"], self.original["id"]))
        self.assertEqual(read_json(self.lab.data / "situations.json", {})[row["id"]], row)
        self.lab.selected_id = self.covered["id"]
        self.assertFalse(self.lab.remove_saved(self.covered["id"], expected_kind="version"))
        self.lab.selected_id = row["id"]
        self.assertEqual(self.matrix()[row["id"]]["recordings"]["3"], get(self.covered, 3))

    def test_late_other_fighter_does_not_lengthen_the_selected_early_response(self):
        self.original["practice_settings"] = dict(end_offset=0)
        self.solution["recorded_end"] = self.first + 19
        self.covered["recorded_end"] = self.first + 18
        options = self.matrix()
        self.lab.command("pair_recordings", id=self.original["id"], title="Single option",
                         sources={"1":self.covered["id"], "3":self.original["id"]})
        row = self.lab.personal[self.lab.selected_id]
        self.assertEqual(row["recorded_end"], self.original["marker"])
        self.assertEqual(self.matrix()[row["id"]]["recordings"], options[self.original["id"]]["recordings"])
        self.lab.selected_id = self.original["id"]
        row, _ = self.pair()
        self.assertEqual(row["recorded_end"], self.first+19)
        self.assertGreaterEqual(row["practice_settings"]["end_offset"], (self.first+19-row["marker"])/60)

    def test_legacy_raw_donor_can_be_combined_without_an_available_original_slp(self):
        self.original.pop("asset")
        self.original["path"] = str(self.lab.data / "moved.slp")
        (self.lab.data / "authored" / self.covered["asset"] / "processed.bin").unlink()
        matrix = self.matrix()
        self.assertTrue(matrix[self.original["id"]]["reason"])
        row, dest = self.pair()
        self.assertEqual(struct.unpack("<ii", (dest / "limits.bin").read_bytes()), (self.first-1, self.first-1))
        self.assertEqual(RecordingTape(dest, self.setup).tracks[3].processed, RAW_ONLY*self.count)
        self.assertEqual(self.matrix()[row["id"]]["recordings"]["3"], matrix[self.covered["id"]]["recordings"]["3"])

    def test_shorter_marth_track_ends_on_neutral_hardware_without_moving_or_changing_identity(self):
        cut = 12
        shorter = self.lab.data / "authored" / self.solution["asset"]
        for name, width in (("timeline.bin", 32), ("processed.bin", 96), ("prestate.bin", 64), ("seeds.bin", 4)):
            with (shorter / name).open("r+b") as stream:
                header = PAD_HEADER.size if name == "timeline.bin" else 0
                if header:
                    stream.write(PAD_HEADER.pack(b"MLABPAD1", self.first, cut))
                stream.truncate(header + width * cut)
        original_track = RecordingTape(shorter, self.setup).tracks[1]
        _, dest = self.pair()
        merged = RecordingTape(dest, self.setup).tracks[1]
        self.assertEqual(merged.identity, original_track.identity)
        self.assertEqual(merged.raw, original_track.raw + bytes(8 * (self.count-cut)))
        self.assertEqual(merged.processed, original_track.processed + RAW_ONLY * (self.count-cut))

    def test_fallback_requires_same_starting_match_rules_when_original_goes_missing(self):
        self.original.pop("asset")
        self.original["path"] = str(self.lab.data / "missing.slp")
        (self.lab.data / "authored" / self.covered["asset"] / "ucf.bin").write_bytes(bytes(4))
        with self.assertRaisesRegex(ValueError, "different starting"):
            self.pair()

    def test_failed_native_open_can_retry_the_committed_pair_by_name(self):
        before = set(self.lab.personal)
        self.lab.open_version = LabSession.open_version.__get__(self.lab)
        with patch.object(self.lab.engine, "launch", side_effect=OSError("Game is unavailable.")):
            result = self.lab.command("pair_recordings", id=self.original["id"], title="My response",
                                      sources={"1": self.solution["id"], "3": self.covered["id"]})
        saved = result["saved_pair"]
        identity = saved["id"]
        self.assertEqual(saved["title"], "My response")
        self.assertEqual(saved["open_error"], "Game is unavailable.")
        self.assertEqual(result["selected_id"], identity)
        self.assertEqual(set(read_json(self.lab.data / "situations.json", {})) - before, {identity})
        named = next(row for row in result["recording_matrix"]["versions"] if row["title"] == saved["title"])
        self.assertEqual(named["id"], identity)
        with patch.object(self.lab, "open") as launch:
            self.lab.command("version", id=named["id"], practice=True)
        self.assertEqual(launch.call_args.args[1]["id"], identity)
        self.assertEqual(set(self.lab.personal) - before, {identity})

    def test_picker_retries_offline_selected_pair_and_successful_save_is_final(self):
        import queue
        try:
            from recording_picker import RecordingPicker
            from trainer_ui import TrainerApp
        except ImportError as exc:
            self.skipTest(str(exc))
        desk = Mock()
        desk.worker.results = queue.Queue()
        desk.form = Mock(spec=RecordingPicker)
        desk.worker.poll_queued = True
        desk.mask_action.return_value = False
        desk.pending = 1
        desk.pending_selection = None
        desk.transition = ("pair_recordings", "parent")
        desk.state = {"engine": {"running": False}}
        state = dict(desk.state, selected_id="child",
                     saved_pair={"id": "child", "title": "My response", "open_error": "Game is unavailable."})
        desk.worker.results.put(("pair_recordings", {"id": "parent"}, state, None))
        TrainerApp.service_events(desk)
        desk.form.destroy.assert_called_once()
        desk.form.failed.assert_not_called()
        self.assertEqual(desk.opened_id, "child")
        self.assertIn("My response", desk.notify.call_args.args[0])
        self.assertIn("Game is unavailable", desk.notify.call_args.args[0])
        desk.display.assert_called_once_with(state)
        desk.practice.screen.hide_game.assert_called_once_with("Game is unavailable.")
        desk.practice.pause_button.configure.assert_called_once_with(text="Retry")
        picker = Mock(desk=desk, identity="child", saving=False, versions={"child": {"recordings": {"0": "abc"}}})
        RecordingPicker.open_version(picker, "child")
        desk.choose_situation.assert_called_once_with("child", version=True)

    def test_unrelated_or_stale_selections_and_failed_publication_leave_donors_intact(self):
        entries = list((self.lab.data / "authored").iterdir())
        other = self.row("Other")
        with self.assertRaisesRegex(ValueError, "from this situation"):
            self.lab.command("pair_recordings", id=self.original["id"], sources={"1":other["id"], "3":self.covered["id"]})
        with self.assertRaisesRegex(ValueError, "changed"):
            self.lab.command("pair_recordings", id=self.covered["id"], sources={})
        def fail_catalog(path, value):
            if path.name == "situations.json":
                raise OSError("disk full")
            write_json(path, value)
        with patch("session.write_json", side_effect=fail_catalog), self.assertRaisesRegex(OSError, "disk full"):
            self.pair()
        self.assertEqual(set(entries), set((self.lab.data / "authored").iterdir()))
        self.assertEqual(self.lab.selected_id, self.original["id"])
