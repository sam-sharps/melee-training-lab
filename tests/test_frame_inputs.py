import math
from pathlib import Path
import struct
import tempfile
import threading
import unittest
from unittest.mock import Mock

from frame_inputs import FUTURE_HEAD, FUTURE_PAD, PAD, PAD_BUTTONS, PACKET_HEAD, PadTelemetry, validated_pad
from session import LabSession
from situation_workspace import PAD_HEADER, STREAMS, SituationWorkspace


class FrameInputs(unittest.TestCase):
    def test_double_buffer_rejects_torn_and_switches_games(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            reader = PadTelemetry()
            self.addCleanup(reader.close)
            self.assertIsNone(reader.read(root))
            def packet(seq, frame, end):
                game = PAD.pack(0x100, 100, -100, 6, -5, 120, 231)
                physical = PAD.pack(0x20, 66, 4, -15, -16, 1, 80)
                return PACKET_HEAD.pack(seq, frame, 2) + game * 8 + physical + struct.pack("<I", end)
            file = root / "pads.bin"
            file.write_bytes(packet(1, 50, 1) + packet(2, 51, 0))
            self.assertEqual(reader.read(root)["frame"], 50)
            file.write_bytes(packet(1, 50, 1) + packet(2, 51, 2))
            sample = reader.read(root)
            self.assertEqual(sample["frame"], 51)
            self.assertEqual(sample["pads"][3], (0x100, 100, -100, 6, -5, 120, 231))
            self.assertEqual(sample["physical_pad"], (0x20, 66, 4, -15, -16, 1, 80))
            self.assertIsNone(reader.read(root / "unopened"))

    def test_edit_rejects_stale_window_frame_pid_or_invalid_axis(self):
        lab = object.__new__(LabSession)
        lab.lock = threading.RLock()
        lab.active = ({"id": "match"}, None, None, None, {"players": [{"port": 1}, {"port": 3}]})
        lab.engine = Mock()
        lab.engine.proc.pid = 700
        lab.engine.poll.return_value = dict(ready=True, paused=True, frame=0, pads=[[0] * 7] * 4)
        lab.hosted = True
        lab.snapshot = Mock()
        valid = dict(owner="match", pid=700, frame=0, port=1, pad=[0x100, 90, -80, -10, 3, 0, 255])
        for bad in (dict(owner="old"), dict(pid=701), dict(frame=-1), dict(port=0),
                    dict(pad=[0, 128, 0, 0, 0, 0, 0]), dict(pad=[0x80, 0, 0, 0, 0, 0, 0])):
            with self.assertRaises(ValueError):
                lab.command("patch_inputs", buttons=PAD_BUTTONS, axes=63, **{**valid, **bad})
        lab.engine.command_batch.assert_not_called()
        after = dict(lab.engine.poll.return_value, pads=[[0] * 7, valid["pad"], [0] * 7, [0] * 7])
        lab.engine.wait_ack.return_value = after
        lab.command("patch_inputs", buttons=PAD_BUTTONS, axes=63, **valid)
        lab.engine.command_batch.assert_called_once_with([("patchinput", 0, 1, PAD_BUTTONS, 0x100, 63, *valid["pad"][1:])])
        self.assertTrue(lab.branch_modified)
        self.assertEqual(validated_pad([0x1f7f, -128, 127, -128, 127, 255, 255])[0], 0x1f7f)

    def test_releasing_on_a_recorded_frame_preserves_other_controls_and_waits_for_the_rebuild(self):
        lab = object.__new__(LabSession)
        lab.lock = threading.RLock()
        lab.active = ({"id": "v"}, None, None, None, {"players": [{"port": 2}]})
        lab.engine = Mock()
        lab.engine.proc.pid = 23
        lab.hosted = True
        lab.snapshot = Mock()
        lab.branch_modified = False
        pressed = (0x310, 87, -7, -48, 41, 120, 32)
        released = (0x110, *pressed[1:])
        old = dict(ready=True, paused=True, recording=True, frame=20, pads=[None, None, pressed])
        done = dict(old, pads=[None, None, released])
        lab.engine.poll.side_effect = [old, done, done, done]
        lab.engine.wait_ack.return_value = dict(old, seeking=True)
        params = dict(owner="v", pid=23, frame=20, port=2, button="B")
        lab.command("release_input", **params)
        lab.command("release_input", **params)
        self.assertEqual(lab.engine.command_batch.call_count, 2)
        lab.engine.command_batch.assert_called_with([("patchinput", 20, 2, 0x200, 0, 0, *pressed[1:])])
        self.assertTrue(lab.branch_modified)

    def test_masked_edits_during_a_rebuild_merge_with_the_latest_controller_input(self):
        lab = object.__new__(LabSession)
        lab.lock = threading.RLock()
        lab.active = ({"id": "v"}, None, None, None, {"players": [{"port": 1}]})
        lab.engine = Mock()
        lab.engine.proc.pid = 23
        lab.hosted = True
        lab.snapshot = Mock()
        current = (0x110, 52, 44, 7, -8, 0, 100)
        changed = (0x310, 52, 44, 7, -8, 200, 100)
        lab.engine.poll.return_value = dict(ready=True, paused=False, seeking=True, frame=19,
                                            frame_edit_target=20, pads=[None, current])
        lab.engine.wait_ack.return_value = dict(ready=True, paused=True, seeking=False, frame=20,
                                                pads=[None, changed])
        params = dict(owner="v", pid=23, frame=20, port=1, buttons=0x200, axes=16,
                      pad=[0x200, 0, 0, 0, 0, 200, 0])
        lab.command("patch_inputs", **params)
        lab.engine.command_batch.assert_called_once_with([("patchinput", 20, 1, 0x200, 0x200, 16, 0, 0, 0, 0, 200, 0)])
        for bad in (dict(frame=19), dict(frame=21), dict(buttons=0x80), dict(axes=64), dict(port=0)):
            with self.assertRaises(ValueError):
                lab.command("patch_inputs", **{**params, **bad})

    def test_capturing_before_an_edited_frame_preserves_both_ports_and_original(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, run, saved = (root / name for name in ("source", "run", "version"))
            source.mkdir()
            run.mkdir()
            for name, take, stride in STREAMS:
                for folder, file, count in ((source, name, 4), (run, take, 2)):
                    header = PAD_HEADER.pack(b"MLABPAD1", -1, count) if name == "timeline.bin" else b""
                    (folder / file).write_bytes(header + bytes(count * stride))
            (run / "attempt-limits.bin").write_bytes(struct.pack("<ii", 0, 2_147_483_647))
            changed = PAD.pack(0x810, -122, 18, 104, -50, 211, 37)
            future = FUTURE_HEAD.pack(b"MLABFUT1", 2)
            future += FUTURE_PAD.pack(2, 3, changed, struct.pack("<5fI", math.nan, 0, 0, 0, 0, 0))
            (run / "attempt-future.bin").write_bytes(future)
            source_bytes = (source / "timeline.bin").read_bytes()
            self.assertEqual(SituationWorkspace.capture_into(saved, run, source, 0), (-1, 2))
            self.assertEqual((source / "timeline.bin").read_bytes(), source_bytes)
            expected = bytearray(source_bytes)
            expected[-8:] = changed
            self.assertEqual((saved / "timeline.bin").read_bytes(), expected)
            self.assertEqual(struct.unpack("<ii", (saved / "limits.bin").read_bytes()), (0, 1))
            transformed = (saved / "processed.bin").read_bytes()
            self.assertEqual(transformed[:-24], bytes(15 * 24))
            self.assertTrue(math.isnan(struct.unpack_from("<f", transformed, len(transformed)-24)[0]))
            (run / "attempt-future.bin").write_bytes(future[:-1])
            with self.assertRaises(ValueError):
                SituationWorkspace.capture_into(root / "broken", run, source, 0)
            self.assertFalse((root / "broken").exists())

    def test_recorded_future_extends_a_controller_created_drill(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            original, run, saved = (root / name for name in ("empty", "run", "version"))
            run.mkdir()
            original.mkdir()
            first = -123
            physical = PAD.pack(0x100, 42, -23, 8, 81, 10, 73)
            normalized = struct.pack("<5fI", .8, -.2, .01, 1, .4, 0x100)
            for name, take, stride in STREAMS:
                header = PAD_HEADER.pack(b"MLABPAD1", first, 1) if name == "timeline.bin" else b""
                (run / take).write_bytes(header + bytes(stride))
            (run / "attempt-limits.bin").write_bytes(struct.pack("<ii", first, 100))
            tail = FUTURE_HEAD.pack(b"MLABFUT1", first+1)
            (run / "attempt-future.bin").write_bytes(tail + FUTURE_PAD.pack(first+1, 0, physical, normalized))
            self.assertEqual(SituationWorkspace.capture_into(saved, run, original, first), (first, first+1))
            timeline = (saved / "timeline.bin").read_bytes()
            self.assertEqual(PAD_HEADER.unpack_from(timeline), (b"MLABPAD1", first, 2))
            self.assertEqual(timeline[16:48], bytes(32))
            self.assertEqual(timeline[48:], physical + bytes(24))
            self.assertEqual((saved / "processed.bin").read_bytes()[96:120], normalized)
            self.assertEqual((saved / "seeds.bin").read_bytes(), bytes(8))
            self.assertEqual(struct.unpack("<ii", (saved / "limits.bin").read_bytes()), (first, first))
