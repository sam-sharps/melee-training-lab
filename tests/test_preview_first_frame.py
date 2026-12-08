"""Only a completed rendering of the current seek may release a cold preview."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, call

try:
    from replay_preview import ReplayPreview
except ModuleNotFoundError as exc:
    if exc.name not in {"tkinter", "_tkinter"}:
        raise
    ReplayPreview = None


@unittest.skipUnless(ReplayPreview, "Tkinter unavailable")
class FirstFrame(unittest.TestCase):
    def test_adjacent_steps_queue_on_the_visible_game_even_before_the_first_ack(self):
        view = Mock(surface_ready=True, playing=False, preload_target=None, seek_target=None,
                    stepping_frame=False, frame=120, interaction=0)
        view.engine.poll.return_value = dict(paused=True, ready=True, frame=120)
        view.engine.command.side_effect = [20, 21, 22]
        for target in (121, 122, 121):
            self.assertTrue(ReplayPreview._step_picture(view, target))
        self.assertEqual(view.engine.command.call_args_list, [call("step"), call("step"), call("backstep")])
        self.assertEqual((view.frame, view.seek_target, view.seek_ack), (121, 121, 22))
        view._conceal.assert_not_called()
        view.viewport.hide.assert_not_called()

    def test_first_readback_publishes_the_exact_current_frame_once(self):
        with TemporaryDirectory() as folder:
            path = Path(folder)
            poster = path / "posters/exact.png"
            view = Mock(surface_ready=False, first_readback=None, seek_ack=1,
                        frame=123, poster_frame=None, presented=False)
            view.engine.directory = path
            view.posters.path_for.return_value = poster
            self.assertFalse(ReplayPreview._first_frame_ready(view, 123))
            request = path / "poster.request"
            self.assertEqual(request.read_text(), "123")
            request.unlink()
            ReplayPreview._reveal(view)
            view.viewport.show.assert_not_called()
            # User scrubs away and then back to the same raw frame before the
            # old GPU copy completes. Its frame label alone cannot prove it.
            view.seek_ack = 3
            (path / "poster-123.ppm").write_bytes(b"stale output")
            self.assertFalse(ReplayPreview._first_frame_ready(view, 123))
            self.assertEqual(request.read_text(), "123")
            self.assertFalse(poster.exists())
            request.unlink()
            (path / "poster-123.ppm").write_bytes(b"P6\n1 1\n255\n\x10\x20\x30")
            self.assertTrue(ReplayPreview._first_frame_ready(view, 123))
            self.assertTrue(poster.read_bytes().startswith(b"\x89PNG"))
            view._read_poster.assert_called_once()
            self.assertTrue(ReplayPreview._first_frame_ready(view, 456))
            self.assertFalse(request.exists())
            ReplayPreview._reveal(view)
            view.viewport.show.assert_called_once()
