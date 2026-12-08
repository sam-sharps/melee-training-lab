"""Interactive scrubbing keeps real pixels on screen across asynchronous native seeks."""

from pathlib import Path
from tempfile import TemporaryDirectory
import time
import unittest
from unittest.mock import Mock

try:
    import tkinter as tk
    from tkinter import ttk

    from preview_posters import PosterImages
    from replay_preview import ReplayPreview
except ModuleNotFoundError as exc:
    if exc.name not in {"tkinter", "_tkinter"}:
        raise
    tk = None


@unittest.skipUnless(tk, "Python/Tk unavailable")
class ScrubPresentationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            cls.root = tk.Tk()
        except tk.TclError as exc:
            raise unittest.SkipTest(str(exc)) from exc
        cls.root.withdraw()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        v = self.view = ReplayPreview.__new__(ReplayPreview)
        ttk.Frame.__init__(v, self.root)
        self.addCleanup(v.destroy)
        v.canvas = tk.Canvas(v)
        v.images = PosterImages(v.canvas)
        v.item = {"path": "replay.slp"}
        v.active = v.surface_ready = v.dragging = True
        v.presented = v.playing = v.prewarming = False
        v.frame = v.cue = v.poster_frame = 100
        v.poster_file = self.image(100, 80)
        v.poster_image = v.images.load(v.poster_file)
        v.scrub_still = v.drag_readback = v.drag_job = None
        v.drag_frame = 120
        v.last_motion = time.monotonic()
        v.seek_target = None
        v.error = ""
        v.scrub_frames = Mock()
        v.scrub_frames.nearest.return_value = None
        v.viewport = Mock(renderer=1, handle=2)
        v.engine = Mock(directory=self.directory)
        v._start = Mock()
        v.seek = Mock()

    def image(self, frame, value):
        file = self.directory / f"poster-{frame}.ppm"
        file.write_bytes(b"P6\n2 2\n255\n" + bytes((value, 30, 15)) * 4)
        return file

    def test_motion_replaces_the_same_canvas_picture_and_issues_no_native_seek_for_cached_frames(self):
        v = self.view
        v._poster()
        picture = v.canvas.find_withtag("preview-picture")
        v.presented = True
        v.scrub_frames.nearest.return_value = (118, self.image(118, 180))
        v.frame = v.drag_frame
        v._drag_seek()
        self.assertEqual(v.canvas_frame, 118)
        self.assertEqual(v.canvas.find_withtag("preview-picture"), picture)
        self.assertFalse(any(v.canvas.type(i) == "text" for i in v.canvas.find_all()))
        v.viewport.hide.assert_called_once_with(wait=False)
        v.viewport.still.assert_not_called()
        v.seek.assert_not_called()

        # A missing candidate or a cold stretch keeps the previous decoded
        # frame while native calculates a newer one.
        v.frame = v.drag_frame = 150
        v.scrub_frames.nearest.return_value = (150, self.directory / "missing.ppm")
        v._drag_seek()
        self.assertEqual((v.canvas_frame, v.canvas.find_withtag("preview-picture")), (118, picture))
        v.seek.assert_called_once_with(150, user=False)
        v.seek_target = 150
        v.frame = v.drag_frame = 158
        v._drag_seek()
        v.seek.assert_called_once()  # only one native target in flight

    def test_unprepared_drag_paints_real_completed_gpu_targets_and_drops_superseded_results(self):
        v = self.view
        v.frame = v.drag_frame = 183
        v.seek_ack = 12
        self.assertFalse(v._sample_drag_frame(173))
        request = self.directory / "poster.request"
        self.assertEqual(request.read_text(), "-1012")
        request.unlink()
        result = self.image(-1012, 210)
        self.assertTrue(v._sample_drag_frame(173))
        self.assertFalse(result.exists())
        self.assertEqual(v.canvas_frame, 173)
        self.assertEqual(tuple(map(int, v.tk.splitlist(v.scrub_still[2].get(0, 0)))), (210, 30, 15))
        v.seek_ack = 13
        self.assertFalse(v._sample_drag_frame(182))
        request.unlink()
        stale = self.image(-1013, 55)
        v.seek_ack = 14  # pointer reversed, then requested the same frame again
        self.assertFalse(v._sample_drag_frame(182))
        self.assertFalse(stale.exists())
        self.assertEqual(v.canvas_frame, 173)
        self.assertEqual(request.read_text(), "-1014")

    def test_release_reveals_only_the_current_exact_paused_native_target(self):
        v = self.view
        v.dragging = False
        v.seek_target, v.seek_ack = 150, 7
        v.frame = 150
        v._reveal = Mock()
        completed = dict(ready=True, paused=True, ack=7, frame=150)
        for old in (dict(completed, ack=6), dict(completed, frame=130),
                    dict(completed, paused=False), dict(completed, seeking=True)):
            v._finish_seek(old)
        v._reveal.assert_not_called()
        v._finish_seek(completed)
        v._reveal.assert_called_once()
        self.assertEqual((v.frame, v.seek_target), (150, None))

    def test_delayed_pointer_event_does_not_skip_its_foreground_gpu_readback(self):
        v = self.view
        v.last_motion -= 1
        v.frame = v.drag_frame = v.seek_target = 150
        v.seek_ack = 18
        v._reveal = Mock()
        completed = dict(ready=True, paused=True, ack=18, frame=150)
        v._finish_seek(completed)
        v._reveal.assert_not_called()
        self.assertEqual((self.directory / "poster.request").read_text(), "-1018")
        (self.directory / "poster.request").unlink()
        self.image(-1018, 200)
        v._finish_seek(completed)
        self.assertEqual(v.canvas_frame, 150)
        v._reveal.assert_called_once()

    def test_reselecting_parked_renderer_drains_its_unfinished_gpu_copy(self):
        v = self.view
        key = ("bookmark", ("source-file",), 0, 300, True)
        v.key = key
        v.source = (self.directory, {})
        v.start, v.end, v.preload_target = 0, 300, None
        v.engine.poll.return_value = dict(ready=True, seeking=False, frame=150, paused=True,
                                          loaded_from=0, loaded_through=300)
        v.seek_ack = 12
        self.assertFalse(v._sample_drag_frame(150))
        parked = v._park()
        self.assertIsNotNone(parked)
        row = dict(id=key[0], marker=200, first_frame=0, last_frame=400, path="match.slp")
        desk = Mock(key=None, leaving=None, previous=parked, selection_time=None)
        desk._source_key.return_value = key
        desk._park.return_value = None
        desk.session.timing_for.return_value = dict(lookback_seconds=4, cue_seconds=1,
                                                    end_offset=1, speed=100)
        ReplayPreview.select(desk, row, {})
        self.assertIs(desk.engine, parked.engine)
        self.assertEqual(desk.drag_readback, (150, 12, parked.drag_readback[2]))
        v.engine = desk.engine
        v.drag_readback = desk.drag_readback
        v.seek_ack = 16
        (self.directory / "poster.request").unlink()
        late = self.image(-1012, 60)
        self.assertFalse(v._sample_drag_frame(150))
        self.assertFalse(late.exists())
        self.assertIsNone(v.scrub_still)
        self.assertEqual((self.directory / "poster.request").read_text(), "-1016")


    def test_slow_or_lost_motion_copy_keeps_the_same_native_target_until_pixels_arrive(self):
        v = self.view
        v.frame = v.drag_frame = 181
        v.seek_target, v.seek_ack = 160, 12
        v.drag_readback = (160, 12, time.monotonic() - 1)
        completed = dict(ready=True, paused=True, ack=12, frame=160)
        v._finish_seek(completed)
        self.assertEqual(v.seek_target, 160)
        self.assertEqual((self.directory / "poster.request").read_text(), "-1012")
        self.assertIsNone(v.drag_job)
        v._finish_seek(completed)
        self.assertEqual(v.seek_target, 160)
        self.assertIsNone(v.drag_job)
        (self.directory / "poster.request").unlink()
        self.image(-1012, 89)
        v._finish_seek(completed)
        self.assertEqual(v.canvas_frame, 160)
        self.assertIsNone(v.seek_target)
        self.assertIsNotNone(v.drag_job)
        v.after_cancel(v.drag_job)
