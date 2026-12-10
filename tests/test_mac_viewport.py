from contextlib import closing
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

from engine_session import Engine, profile_directory
from mac_viewport import HEADER, SharedFrame
from slippi_setup import discover_slippi


class MacSurfaceTests(unittest.TestCase):
    def test_reads_only_new_complete_frames_with_bounded_dimensions(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "surface"
            pixels = bytes(range(12))
            def publish(seq, w=2, h=2, stride=6):
                with target.open("r+b") as writer:
                    writer.write(HEADER.pack(b"MLABRGB1", seq, w, h, stride, -123))
                    writer.write(pixels)
            target.write_bytes(bytes(HEADER.size + len(pixels)))
            with closing(SharedFrame(target)) as frame:
                self.assertIsNone(frame.read(0))
                publish(1)
                self.assertIsNone(frame.read(0))
                publish(2)
                self.assertEqual(frame.read(0), (2, -123, 2, 2, 6, pixels))
                self.assertIsNone(frame.read(2))
                for dimensions in [(3, 2, 9), (641, 1, 1923), (2, 2, 3)]:
                    publish(4, *dimensions)
                    self.assertIsNone(frame.read(2))

    def test_foreground_owns_the_picture_across_its_lifetime(self):
        with tempfile.TemporaryDirectory() as temp, patch("sys.platform", "darwin"):
            root = Path(temp)
            exe, disc = root / "melee", root / "game.iso"
            exe.touch()
            disc.touch()
            setup = {"players": [{"port": 0, "character_id": 1}], "stage_id": 31, "embedded": True}
            process = Mock(pid=4242)
            process.poll.return_value = 0
            engine = Engine(root)
            for poster_job, promotable, shared in [(False, False, True), (True, True, True), (True, False, False)]:
                with self.subTest(poster_job=poster_job, promotable=promotable), patch.object(
                        engine, "runtime", return_value=(exe,disc)), patch(
                        "engine_session.subprocess.Popen", return_value=process) as launch:
                    engine.launch("source", root, root, dict(setup, poster_job=poster_job, promotable=promotable),
                                  0, 0, 100)
                    env = launch.call_args.kwargs["env"]
                    self.assertEqual(env["SDL_MAC_BACKGROUND_APP"], "1")
                    self.assertEqual(env["MELEE_LAB_EMBEDDED"], "1")
                    if shared:
                        self.assertEqual(Path(env["MELEE_LAB_SURFACE"]), engine.surface_files[process.pid])
                    else:
                        self.assertNotIn("MELEE_LAB_SURFACE", env)
                    engine.stop()
                    self.assertNotIn(process.pid, Engine.surface_files)

    def test_mac_app_and_slippi_defaults(self):
        with tempfile.TemporaryDirectory() as temp, patch("sys.platform", "darwin"), \
                patch.dict("os.environ", {}, clear=True), patch.object(Path, "home", return_value=Path(temp)):
            root = Path(temp)
            support = root / "Library" / "Application Support"
            self.assertEqual(profile_directory(), support / "MeleeTrainingLab")
            self.assertEqual(Engine.runtime()[0].name, "melee")
            self.assertEqual(discover_slippi()["replay_dir"], str(root / "Slippi"))
            user = support / "com.project-slippi.dolphin" / "netplay" / "User" / "Config"
            user.mkdir(parents=True)
            actual = root / "Recorded games"
            (user / "Dolphin.ini").write_text(f"[Slippi]\nReplayDir = {actual}\n")
            self.assertEqual(discover_slippi()["replay_dir"], str(actual))
