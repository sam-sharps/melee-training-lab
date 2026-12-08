from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

from engine_session import Engine


class LiveFighterTests(unittest.TestCase):
    def test_first_paused_frame_includes_both_fighters(self):
        with TemporaryDirectory() as folder:
            engine = Engine(Path(folder))
            engine.directory = Path(folder)
            (engine.directory / "live.csv").write_text(
                "frame,port,character,percent\n"
                "5022,0,18,117.300003\n"
                "5022,1,22,36.0999985\n",
                encoding="ascii",
            )
            self.assertCountEqual(
                engine.last_fighters(),
                [
                    {
                        "frame": "5022",
                        "port": "0",
                        "character": "18",
                        "percent": "117.300003",
                    },
                    {
                        "frame": "5022",
                        "port": "1",
                        "character": "22",
                        "percent": "36.0999985",
                    },
                ],
            )


class PreviewPromotionTests(unittest.TestCase):
    def test_promoting_binds_slots_and_control_in_one_native_batch(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            engine = Engine(root)
            engine.proc = Mock()
            engine.proc.poll.return_value = None
            engine.directory = root / "running"
            engine.directory.mkdir()
            engine.slot_dir = root / "empty-preview-slots"
            engine._read_only_slots = True
            (engine.directory / "slot2.pad").write_bytes(b"obsolete")
            slots = root / "situation-slots"
            slots.mkdir()
            (slots / "slot1.pad").write_bytes(b"opponent recording")
            engine.poll = Mock(return_value={"promotable": True, "paused": False})
            engine.wait_ack = Mock(return_value={"promotion_frame": 410, "ack": 4})
            old_process = engine.proc
            result = engine.promote("bookmark", slots, True, [("arm", 1), ("play",)])
            self.assertIs(engine.proc, old_process)
            self.assertEqual(result["promotion_frame"], 410)
            self.assertEqual((engine.directory / "commands.txt").read_text().splitlines(),
                             ["1 promote 1", "2 reloadslots", "3 arm 1", "4 play"])
            self.assertEqual((engine.directory / "slot1.pad").read_bytes(), b"opponent recording")
            self.assertFalse((engine.directory / "slot2.pad").exists())
            (engine.directory / "slot2.pad").write_bytes(b"new practice recording")
            engine.persist_slots()
            self.assertEqual((slots / "slot2.pad").read_bytes(), b"new practice recording")
            self.assertFalse((root / "empty-preview-slots").exists())

    def test_warming_preview_cannot_claim_adapter_or_publish_recordings(self):
        with TemporaryDirectory() as folder:
            engine = Engine(folder)
            engine.proc = Mock()
            engine.proc.poll.return_value = None
            engine.directory = Path(folder)
            engine.slot_dir = engine.directory / "preview-slots"
            engine._read_only_slots = True
            engine.poll = Mock(return_value={"promotable": True, "seeking": True})
            (engine.directory / "slot1.pad").write_bytes(b"staged recording")
            with self.assertRaisesRegex(ValueError, "loading"):
                engine.promote("bookmark", engine.directory / "recordings", True)
            engine.persist_slots()
            self.assertFalse((engine.directory / "commands.txt").exists())
            self.assertFalse(engine.slot_dir.exists())
