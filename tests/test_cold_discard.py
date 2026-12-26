import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

from session import LabSession
from situation_workspace import PAD_HEADER, STREAMS, SituationWorkspace


class ColdDiscard(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source, self.run = self.root / "named-version", self.root / "live-draft"
        self.source.mkdir()
        self.run.mkdir()
        self.workspace = SituationWorkspace(self.root)
        self.row = dict(id="version", asset="named-version")
        self.first, self.cursor = -2, 4
        for name, recorded, stride in STREAMS:
            for file, count, offset in ((self.source / name, 10, 10), (self.run / recorded, 7, 50)):
                header = PAD_HEADER.pack(b"MLABPAD1", self.first, count) if name == "timeline.bin" else b""
                file.write_bytes(header + b"".join(bytes([i + offset]) * stride for i in range(count)))
        (self.run / "attempt-limits.bin").write_bytes(struct.pack("<ii", self.cursor, 3))
        (self.run / "attempt-future.bin").write_bytes(b"obsolete draft suffix")
        (self.source / "ucf.bin").write_bytes(bytes((0, 1, 0, 1)))

    def test_preserves_executed_prefix_and_reverts_every_stream_to_selected_version_at_cut(self):
        cut = 2
        saved = self.workspace.root / self.workspace.capture(
            self.run, self.source, self.cursor, discard_from=cut, first_edit=0
        )
        kept = cut - self.first
        for name, recorded, stride in STREAMS:
            head = PAD_HEADER.size if name == "timeline.bin" else 0
            selected = (self.source / name).read_bytes()
            actual = (self.run / recorded).read_bytes()
            self.assertEqual((saved / name).read_bytes(),
                             selected[:head] + actual[head:head + kept*stride] + selected[head + kept*stride:])
        self.assertEqual((saved / "ucf.bin").read_bytes(), (self.source / "ucf.bin").read_bytes())
        self.assertEqual(struct.unpack("<ii", (saved / "limits.bin").read_bytes()), (cut-1, -1))

    def test_legacy_source_keeps_normalized_prefix_then_uses_raw_pad_processing(self):
        (self.source / "processed.bin").unlink()
        saved = self.workspace.root / self.workspace.capture(
            self.run, self.source, self.cursor, discard_from=2, first_edit=-1
        )
        normalized = (saved / "processed.bin").read_bytes()
        self.assertEqual(normalized[:4*96], (self.run / "attempt-processed.bin").read_bytes()[:4*96])
        self.assertEqual(len(normalized), 10*96)
        for offset in range(4*96, len(normalized), 24):
            self.assertTrue(math.isnan(struct.unpack_from("<f", normalized, offset)[0]))

    def session(self):
        lab = object.__new__(LabSession)
        self.row.update(first_frame=self.first, last_frame=7, marker=0)
        lab.settings = dict(lead_seconds=0, end_offset=7/60, takeover_offset=0, input_unlock=3, force_at=4)
        lab.active = self.row, self.source, None, None, {}
        lab.engine = Mock(directory=self.run)
        lab.engine.wait_ack.return_value = dict(frame=self.cursor, paused=True)
        lab.workspace = self.workspace
        lab.source_position = Mock(return_value=dict(frame=self.cursor, paused=True, fork_frame=None, fork_port=-1))
        lab.open = Mock()
        return lab

    def test_reopening_failure_keeps_the_committed_prefix_available_on_disk(self):
        lab = self.session()
        lab.open.side_effect = OSError("renderer unavailable")
        with self.assertRaisesRegex(ValueError, "cut was saved"):
            lab.discard_restored_inputs(self.cursor, 1, (0, 0), {"frame": self.cursor})
        saved = SituationWorkspace(self.root).get(self.row, "practice")
        self.assertEqual((saved["fork_frame"], saved["armed_port"], saved["frame"]), (0, 1, self.cursor))
        self.assertTrue(self.workspace.branch(saved).is_dir())
        self.assertIsNone(lab.active)

    def test_failed_commit_preserves_existing_draft_and_releases_park(self):
        lab = self.session()
        old = self.workspace.root / "old"
        old.mkdir()
        self.workspace.update(self.row, "practice", {"frame": self.cursor, "branch": "old"})
        with patch("situation_workspace.write_json", side_effect=OSError("disk full")):
            with self.assertRaisesRegex(OSError, "disk full"):
                lab.discard_restored_inputs(self.cursor, 1, (0, 0), {"frame": self.cursor})
        lab.engine.command.assert_called_with("park", 0)
        self.assertEqual([p for p in self.workspace.root.iterdir() if p.is_dir()], [old])
        self.assertEqual(self.workspace.get(self.row, "practice")["branch"], "old")
        lab.open.assert_not_called()

    def test_discard_at_first_change_reopens_the_named_source_without_export(self):
        lab = self.session()
        lab.discard_restored_inputs(self.cursor, 1, (self.cursor, 1), {"frame": self.cursor})
        saved = self.workspace.get(self.row, "practice")
        self.assertNotIn("branch", saved)
        self.assertEqual(saved["armed_from"], 3)
        self.assertIsNone(saved["fork_frame"])
        lab.engine.command.assert_called_once_with("park", 1)
        lab.open.assert_called_once_with(False, self.row, hosted=True, saved=saved)

    def test_full_cut_after_source_end_keeps_the_cursor_and_simulates_the_missing_ticks(self):
        cut = 12  # Selected source ends at frame 7.
        lab = self.session()
        lab.discard_restored_inputs(cut, 1, (cut, 1), {"frame": self.cursor})
        saved = self.workspace.get(self.row, "practice")
        self.assertEqual(saved["frame"], cut)
        self.assertNotIn("branch", saved)
        (self.source / "limits.bin").write_bytes(struct.pack("<ii", 4, 50))
        with self.workspace.source_through(self.source, cut) as extended:
            for name, _, stride in STREAMS:
                retained = (self.source / name).read_bytes()
                padded = (extended / name).read_bytes()
                if name == "timeline.bin":
                    self.assertEqual(PAD_HEADER.unpack_from(padded), (b"MLABPAD1", self.first, 15))
                    retained, padded = retained[PAD_HEADER.size:], padded[PAD_HEADER.size:]
                self.assertEqual(padded, retained + bytes(5*stride))
            self.assertEqual(struct.unpack("<ii", (extended / "limits.bin").read_bytes()), (4, 7))
            self.assertEqual((self.source / "timeline.bin").stat().st_size, PAD_HEADER.size + 10*32)
        self.assertFalse(extended.exists())
