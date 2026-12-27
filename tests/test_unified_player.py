"""The unified player can show thumbnails only for the current recording."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock
try:
    from situation_player import SituationPlayer
    from trainer_ui import PracticePane, TrainerApp
except ImportError:
    SituationPlayer = PracticePane = None


@unittest.skipIf(SituationPlayer is None, "Tk unavailable")
class UnifiedPlayerTests(unittest.TestCase):
    def test_release_hotkey_targets_one_frame_and_leaves_typing_alone(self):
        app = TrainerApp.__new__(TrainerApp)
        app.form = app.transition = app.pending_selection = None
        app.mode, app.selected, app.held_release_keys = "practice", {"id": "v"}, set()
        app.root, app.input_overlay, app.send = Mock(), Mock(), Mock()
        app.input_overlay.port = None
        app.input_overlay.source.return_value = ({"pads": [(), (512, 0, 0, 0, 0, 0, 0)], "frame": 10},
                                                 [(1, "Marth")], 1, 100, True)
        event = Mock(state=1)
        event.widget.winfo_toplevel.return_value = app.root
        for widget_class in ("Text", "TEntry", "TCombobox", "TSpinbox"):
            event.widget.winfo_class.return_value = widget_class
            app.release_key(event, "B")
        app.send.assert_not_called()
        event.widget.winfo_class.return_value = "Canvas"
        self.assertEqual(app.release_key(event, "B"), "break")
        self.assertEqual(app.release_key(event, "B"), "break")
        app.send.assert_called_once_with("release_input", owner="v", pid=100, frame=10, port=1, button="B")

    def test_renderer_exception_does_not_stop_native_arrival_polls(self):
        app = TrainerApp.__new__(TrainerApp)
        app.closing = False
        app.root = Mock()
        app.service_events = Mock(side_effect=[RuntimeError("old window disappeared"), 12])
        with TemporaryDirectory() as profile:
            app.session = Mock(data=Path(profile))
            with self.assertRaisesRegex(RuntimeError, "old window disappeared"):
                app.tick()
            self.assertIn("old window disappeared", (Path(profile) / "desktop-error.log").read_text())
            delay, callback = app.root.after.call_args.args
            self.assertLessEqual(delay, 120)
            callback()
            app.root.after.assert_called_with(12, app.tick)

    def test_seeking_far_from_the_clip_never_flashes_the_cue_poster(self):
        player = SituationPlayer.__new__(SituationPlayer)
        player.source_picture = False
        player.canvas, player.source, player.images = Mock(), Mock(), Mock()
        player.cue_file, player.cue, player.still = "cue.png", 41, None
        player.source.nearest.return_value = (60, "near-cue.png")
        self.assertIsNone(player.picture(890, original=True))
        player.images.load.assert_not_called()
        player.canvas.conceal.assert_not_called()

    def test_modified_attempt_never_draws_a_previous_source_frame(self):
        player = SituationPlayer.__new__(SituationPlayer)
        player.source_picture = True
        player.canvas, player.source, player.images = Mock(), Mock(), Mock()
        player.cue_file = "original.png"
        player.still = 451, player.cue_file, object()
        self.assertIsNone(player.picture(453, original=False))
        player.source.nearest.assert_not_called()
        player.images.load.assert_not_called()
        self.assertIsNone(player.still)
        player.canvas.delete.assert_called_once_with("preview-gutters", "preview-picture")
        self.assertFalse(player.canvas.conceal.called)

    def test_saving_changes_to_same_variation_clears_its_old_picture(self):
        player = SituationPlayer.__new__(SituationPlayer)
        player.key, player.still = None, None
        player.canvas, player.posters = Mock(), Mock()
        row = dict(id="child", asset="old", marker=700, first_frame=-123, last_frame=1200)
        player.select(row, {})
        player.source_picture, player.still = True, (499, "old.png", object())
        player.select(dict(row, asset="new"), {})
        self.assertIsNone(player.still)
        self.assertFalse(player.source_picture)
        self.assertEqual(player.key[:2], ("child", "new"))

    def test_scrub_paints_while_moving_and_submits_only_final_position(self):
        pane = PracticePane.__new__(PracticePane)
        pane.app, pane.root = Mock(), Mock()
        pane.app.transition = pane.app.pending_selection = None
        pane.state = {"engine": {"paused": True, "modified_attempt": True}}
        pane.selected, pane.clip_timeline = {"id": "example", "marker": 412}, Mock(frame=450)
        pane.time_text, pane.send = Mock(), Mock()
        pane.drag_job = pane.drag_target = pane.drag_sent = None
        pane.stage_frame(457, "begin")
        pane.stage_frame(471, "drag")
        pane.stage_frame(465, "drag")
        pane.send.assert_not_called()
        pane.app.player.hold_native.assert_called_once_with(450)
        self.assertEqual([call.args[0] for call in pane.app.player.picture.call_args_list],
                         [457, 471, 465])
        self.assertTrue(all(call.kwargs == {"original": False}
                            for call in pane.app.player.picture.call_args_list))
        pane.stage_frame(465, "commit")
        pane.send.assert_called_once_with("seek", target="game", frame=465)
        self.assertFalse(pane.dragging)

    def test_cache_worker_yields_the_whole_time_the_foreground_game_exists(self):
        from preview_posters import PosterCache
        cache = PosterCache.__new__(PosterCache)
        cache.session, cache.closed = Mock(), Mock()
        cache.closed.is_set.return_value = False
        cache.session.engine.running.return_value = True
        cache.after, cache.busy = 0, False
        cache.scrub_pending = object()
        self.assertFalse(cache._available_worker(foreground=True))
        cache.session.engine.running.return_value = False
        self.assertTrue(cache._available_worker(foreground=True))
        self.assertFalse(cache._available_worker())
        cache.scrub_pending = None
        self.assertTrue(cache._available_worker())
        cache.session.engine.running.return_value = True
        self.assertFalse(cache._available_worker(foreground=True))
