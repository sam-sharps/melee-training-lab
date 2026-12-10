import json
import os
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch

from engine_session import Engine
from preview_posters import PosterCache, _write_png
from scrub_frames import MATCH_ENDED, sample_ranges


class ScrubFrameTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name)
        self.slp = self.data / "match.slp"
        self.slp.write_bytes(b"source")
        self.row = dict(path=str(self.slp), id="bookmark", port=0,
                        first_frame=-123, marker=800, last_frame=2400)
        self.settings = dict(resync=True)
        self.session = Mock(data=self.data)
        self.session.engine.running.return_value = False
        self.session.settings_for.return_value = self.settings
        self.session.preview_range.side_effect = lambda row: (50, row["marker"], 1800)
        self.session.prepare.return_value = self.data, dict(last_frame=self.row["last_frame"])
        (self.data / "training-build.json").write_text(json.dumps(dict(engine_sha256="1", disc_sha256="2")))
        env = patch.dict("os.environ", MELEE_LAB_ENGINE=str(self.data / "melee.exe"))
        env.start()
        self.addCleanup(env.stop)
        self.cache = PosterCache(self.session)
        self.source = self.cache.scrub_frames(self.row, self.settings)

    def test_exact_identity_and_nearest_distance(self):
        self.source.folder.mkdir(parents=True)
        for frame in [-2, 14, 37]:
            (self.source.folder / f"{frame}.png").touch()
        (self.source.folder / "20.png.part").touch()
        self.source.refresh()
        self.assertEqual(self.source.frames(), (-2, 14, 37))
        self.assertEqual(self.source.nearest(6, 8)[0], -2)
        self.assertEqual(self.source.nearest(1300)[0], 37)
        self.assertIsNone(self.source.nearest(23, 7))
        self.assertIs(self.source, self.cache.scrub_frames(dict(self.row, id="other"), self.settings))
        self.assertIsNone(self.cache.scrub_frames(self.row, {"resync": False}).nearest(6))
        self.slp.write_bytes(b"different replay")
        self.assertIsNone(self.cache.scrub_frames(self.row, self.settings).nearest(6))

    def test_revisited_source_discovers_an_independent_writer_before_rendering(self):
        reader = self.source
        writer = PosterCache(self.session).scrub_frames(self.row, self.settings)
        writer.folder.mkdir(parents=True)
        path = writer.folder / "160.png"
        path.write_bytes(b"committed independently")
        writer.remember(160, path)
        self.assertIsNone(reader.nearest(160))
        self.assertEqual(self.cache.scrub_frames(self.row, self.settings).nearest(160, 0), (160, path))
        # The same check runs after a background fill was queued. A producer
        # published every requested sample, so no new native process is needed.
        previous = writer.folder.stat()
        (writer.folder / "168.png").touch()
        # Model an independently published sample even on filesystems where
        # both writes fall inside the same directory timestamp tick.
        os.utime(writer.folder, ns=(previous.st_atime_ns, previous.st_mtime_ns + 2_000_000_000))
        with patch.object(self.cache, "_render_scrub", side_effect=AssertionError("sample already published")) as render:
            self.cache._fill_scrub_source(reader, [(160, 168)], threading.Event(), foreground=True)
            render.assert_not_called()
        # nearest() itself never performs file I/O on a pointer-motion event.
        with patch.object(Path, "stat", side_effect=AssertionError("disk access during drag")):
            self.assertEqual(reader.nearest(167), (168, writer.folder / "168.png"))

    def test_normal_window_has_eight_frame_density_and_long_ranges_stay_bounded(self):
        for bounds in [(1800, 3240, 3780, -123, 9500), (7, 7, 7, 7, 7),
                       (-123, -110, 6, -123, 100), (-123, 900, 700000, -123, 700000)]:
            start, cue, end, first, last = bounds
            batches = sample_ranges(start, cue, end, first=first, last=last)
            targets = [f for batch in batches for f in batch]
            self.assertIn(cue, batches[0])
            self.assertIn(first, targets)
            self.assertIn(last, targets)
            self.assertLessEqual(len(targets), 345)
            self.assertEqual(len(targets), len(set(targets)))
            self.assertTrue(all(f == tuple(sorted(f)) for f in batches))
            if end - start <= 2400:
                core = sorted(f for f in targets if start <= f <= end)
                self.assertTrue(all(b - a <= 8 for a, b in zip(core, core[1:])))

    def test_merged_library_date_uses_one_process_and_resumes_missing_samples_only(self):
        engine = Mock(directory=self.data / "worker")
        engine.directory.mkdir()
        engine.running.return_value = True
        engine.poll.return_value = dict(ready=True, paused=True, seeking=False, ack=2, filmstrip=False)
        manifests = []
        def command(name):
            if name == "filmstrip":
                batch = [int(line) for line in (engine.directory / "scrub-frames.txt").read_text().splitlines()]
                manifests.append(batch)
                for frame in batch:
                    (engine.directory / f"scrub-{frame}.ppm").write_bytes(b"P6\n1 1\n255\n" + bytes([frame % 256, 1, 2]))
            return 2
        engine.command.side_effect = command
        rows = [self.row, dict(self.row, id="second", marker=850)]
        with patch("preview_posters.Engine", wraps=Engine, return_value=engine) as launch:
            count, expected = self.cache.fill_scrub(rows, threading.Event())
            self.assertGreater(count, 100)
            self.assertEqual(count, expected)
            self.assertEqual(len(set(f for batch in manifests for f in batch)), count)
            self.assertIn(850, manifests[0])
            self.assertIn(800, manifests[0])
            launch.assert_called_once()
            engine.launch.assert_called_once()
            engine.stop.assert_called_once()
            self.assertTrue(engine.launch.call_args.args[3]["poster_job"])
            self.assertFalse(engine.launch.call_args.args[3].get("promotable"))
            self.assertTrue(self.source.nearest(850, 0)[1].is_file())
            # A fresh process can use the completed on-disk cache immediately.
            self.cache = PosterCache(self.session)
            self.assertEqual((count, expected), self.cache.fill_scrub(rows, threading.Event()))
            launch.assert_called_once()

    def test_temporarily_locked_readback_is_retried_in_the_same_native_batch(self):
        ppm = self.data / "scrub-18.ppm"
        ppm.write_bytes(b"P6\n1 1\n255\n" + bytes([10, 20, 30]))
        engine = Mock(directory=self.data)
        engine.command.return_value = 8
        engine.poll.return_value = dict(ack=8, filmstrip=False)
        attempts = []
        def convert(path, dest):
            attempts.append(path)
            if len(attempts) == 1:
                raise PermissionError("temporary sharing violation")
            _write_png(path, dest)
        with patch("preview_posters._write_png", side_effect=convert):
            self.cache._scrub_batch(engine, self.source, [18], threading.Event(), True)
        self.assertEqual(attempts, [ppm, ppm])
        engine.command.assert_called_once_with("filmstrip")
        self.assertTrue(self.source.nearest(18, 0)[1].is_file())

    def test_terminal_batch_keeps_committed_images_and_fresh_workers_skip_only_the_unreachable_tail(self):
        row = dict(self.row, asset="variation")
        source = self.cache.scrub_frames(row, self.settings)
        terminal = dict(first=-123, last=2400, frame=597, error=MATCH_ENDED,
                        ready=True, paused=True, preview=True, seeking=False, ack=8, filmstrip=False)
        engine = Mock(directory=self.data)
        engine.poll.return_value = terminal
        engine.command.return_value = 8
        for frame in (595, 596, 597):
            (self.data / f"scrub-{frame}.ppm").write_bytes(b"P6\n1 1\n255\n" + bytes([1, 2, 3]))
        self.cache._scrub_batch(engine, source, (595, 596, 597, 598, 800), threading.Event(), True)
        self.assertEqual(source.terminal_frame, 597)
        self.assertEqual(source.frames(), (595, 596, 597))
        self.assertTrue(source.nearest(597, 0)[1].read_bytes().startswith(b"\x89PNG"))
        fresh = PosterCache(self.session)
        reader = fresh.scrub_frames(row, self.settings)
        self.assertEqual(reader.reachable((596, 597, 598, 2399)), (596, 597))
        with patch.object(fresh, "_render_scrub") as render:
            fresh._fill_scrub_source(reader, [(595, 598), (597, 2400)], threading.Event(), foreground=True)
            render.assert_not_called()
        self.session.workspace.get.return_value = {"frame": 596}
        self.assertEqual(set(fresh._groups([row])[0]), {596})  # resume is valid; cue 800 is beyond the end
        self.assertIsNone(fresh.scrub_frames(row, {"resync": False}).terminal_frame)
        self.assertFalse(self.source.record_terminal(terminal, 598))  # original .slp
        self.assertFalse(reader.record_terminal(dict(terminal, error="GPU timed out"), 598))
        self.assertFalse(reader.record_terminal(dict(terminal, seeking=True), 598))
        self.assertFalse(reader.record_terminal(terminal, 597))
        (self.data / "training-build.json").write_text(json.dumps(dict(engine_sha256="other", disc_sha256="2")))
        self.assertIsNone(PosterCache(self.session).scrub_frames(row, self.settings).terminal_frame)
        asset = self.data / "authored" / "variation"
        asset.mkdir(parents=True)
        (asset / "timeline.bin").write_bytes(b"changed source")
        self.assertIsNone(fresh.scrub_frames(row, self.settings).terminal_frame)

    def test_unreachable_launch_frame_still_renders_earlier_lower_priority_requests(self):
        row = dict(self.row, asset="variation")
        source = self.cache.scrub_frames(row, self.settings)
        first, second = (Mock(directory=self.data) for _ in range(2))
        first.poll.return_value = dict(first=-123, last=2400, frame=597, error=MATCH_ENDED,
                                       ready=True, paused=True, preview=True, seeking=False, ack=1)
        first.command.return_value = second.command.return_value = 1
        second.poll.return_value = dict(ready=True, paused=True, seeking=False, ack=1, filmstrip=False)
        def supply(command):
            if command == "filmstrip":
                (self.data / "scrub-32.ppm").write_bytes(b"P6\n1 1\n255\n" + bytes([1, 2, 3]))
            return 1
        second.command.side_effect = supply
        with patch("preview_posters.Engine", side_effect=(first, second)) as launch:
            self.cache._fill_scrub_source(source, [(620,), (32,)], threading.Event(), foreground=True)
            self.assertEqual(launch.call_count, 2)
            self.assertEqual(source.frames(), (32,))
            self.assertEqual(source.terminal_frame, 597)

    def test_new_selection_cancels_superseded_work_while_busy(self):
        first = self.source
        second = self.cache.scrub_frames(self.row, {"resync": False})
        self.cache.scrub_thread = Mock()
        self.cache.set_busy(True)
        with patch("preview_posters.native_display_supported", return_value=True):
            self.cache.request_scrub(first, ((2, 4),))
            active = self.cache.scrub_pending[2]
            self.cache.request_scrub(first, ((2, 4),))
            self.assertFalse(active.is_set())
            self.cache.request_scrub(second, ((7,),))
            self.assertTrue(active.is_set())
        self.assertIs(self.cache.scrub_pending[0], second)
        self.assertFalse(self.cache._available_worker(foreground=True))
