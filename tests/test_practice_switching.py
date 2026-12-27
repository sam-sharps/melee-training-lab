import threading
import unittest
from unittest.mock import Mock, patch

try:
    from practice_pane import PracticePane
    from practice_surface import PracticeSurface
    from session_worker import SessionWorker, transport_state
    from trainer_ui import TrainerApp
except ModuleNotFoundError as exc:
    if exc.name not in {"tkinter", "_tkinter"}:
        raise
    PracticeSurface = SessionWorker = None


@unittest.skipUnless(SessionWorker, "Python/Tk is unavailable")
class DesktopSwitching(unittest.TestCase):
    def test_practice_trim_during_a_takeover_only_changes_bounds_on_release(self):
        view = Mock(selected={"id": "oreplay", "marker": 600}, pending_trim=None)
        view.set_clip_bound.side_effect = lambda edge, frame: PracticePane.set_clip_bound(view, edge, frame)
        view.app.transition = None
        view.clip_timeline.configure_mock(first=-123, last=2000, marker=600,
                                          start=250, end=798, preload_start=-123)
        for phase in ("begin", "drag", "cancel", "begin", "drag"):
            PracticePane.clip_trim(view, "end", 795, phase)
            view.send.assert_not_called()
        PracticePane.clip_trim(view, "end", 793, "commit")
        view.send.assert_called_once_with("clip_range", id="oreplay", target="game",
                                          start=250, end=793)
        view.send.reset_mock()
        PracticePane.clip_trim(view, "start", 1143, "commit")
        view.send.assert_called_once_with("clip_range", id="oreplay", target="game",
                                          start=1143, end=1143)
        view.send.reset_mock()
        PracticePane.clip_scrub(view, 1050, "begin")
        PracticePane.clip_scrub(view, 1060, "drag")
        view.send.assert_not_called()
        PracticePane.clip_scrub(view, 1060, "commit")
        view.stage_frame.assert_called_with(1060, "commit")

    def test_transport_polls_publish_steps_and_skip_unchanged_frames(self):
        session = Mock()
        worker = SessionWorker(session)
        playing = dict(paused=False, frame=80, ack=5)
        paused = dict(paused=True, frame_mode=True, frame=81, ack=5)
        session.engine.poll.side_effect = [
            dict(playing, frame=81), paused, paused, dict(paused, frame=82),
        ]
        for shown in (playing, playing, paused, paused):
            worker.tasks.put((None, {"transport": transport_state(shown)}))
        worker.tasks.put(None)
        worker.run()
        self.assertEqual(session.snapshot.call_count, 2)
        self.assertEqual([worker.results.get_nowait()[2] for _ in range(4)],
                         [None, session.snapshot.return_value, None, session.snapshot.return_value])

    def test_bursts_of_seeks_keep_the_latest_target_before_each_play_or_step(self):
        session = Mock()
        worker = SessionWorker(session)
        for item in (120, 230, 340, "resume", 311, 232, "step", 501):
            worker.tasks.put(("seek", dict(target="game", frame=item)) if isinstance(item, int) else (item, {}))
        worker.tasks.put(None)
        worker.run()
        actions = [c.kwargs.get("frame", c.args[0]) for c in session.command.call_args_list]
        self.assertEqual(actions, [340, "resume", 232, "step", 501])
        self.assertEqual(worker.results.qsize(), 8)

    def test_rapid_version_changes_only_open_the_last_selection(self):
        session = Mock()
        worker = SessionWorker(session)
        for identity in ("variation", "original", "variation"):
            worker.tasks.put(("version", {"id": identity, "practice": True}))
        worker.tasks.put(None)
        worker.run()
        session.command.assert_called_once_with("version", id="variation", practice=True)
        self.assertEqual(worker.results.qsize(), 3)

    def test_non_selection_actions_preserve_command_order(self):
        session = Mock()
        worker = SessionWorker(session)
        for action, identity in [
            ("enter", "one"), ("enter", "two"), ("notes", "two"),
            ("enter", "three"), ("enter", "four"),
        ]:
            worker.tasks.put((action, {"id": identity}))
        worker.tasks.put(None)
        worker.run()
        actions = [(call.args[0], call.kwargs["id"]) for call in session.command.call_args_list]
        self.assertEqual(actions, [("enter", "two"), ("notes", "two"), ("enter", "four")])
        self.assertEqual(worker.results.qsize(), 5)

    def test_resizing_while_the_game_is_covered_defers_native_resize(self):
        surface = Mock(visible=False, message=None)
        surface.winfo_width.return_value = 568
        surface.winfo_height.return_value = 334
        PracticeSurface.resize(surface, event=object())
        surface.current.fit.assert_not_called()
        PracticeSurface.resize(surface)
        surface.current.fit.assert_called_once_with(568, 334)

    def test_practice_stays_detached_until_the_destination_is_ready(self):
        surface = self.surface()
        surface.current = Mock(pid=123)
        surface.current.visible.return_value = True
        engine = dict(running=True, pid=123, ready=True, seeking=True, presentation_ready=False)
        surface.sync(engine)
        surface.current.attach.assert_not_called()
        surface.current.show.assert_not_called()
        surface.sync(dict(engine, seeking=False, presentation_ready=True))
        surface.current.attach.assert_called_once()
        surface.current.show.assert_called_once()
        # A seek on an already shown renderer must cover it again.
        surface.sync(engine)
        surface.current.hide.assert_called_once_with(wait=False)

    @staticmethod
    def surface():
        surface = PracticeSurface.__new__(PracticeSurface)
        surface.current = surface.message = None
        surface.views = {}
        surface.attach_threads = {}
        surface.next_prepare = {}
        surface.visible = surface.show_requested = False
        surface.winfo_ismapped = Mock(return_value=True)
        surface.winfo_width = Mock(return_value=800)
        surface.winfo_height = Mock(return_value=600)
        surface.winfo_id = Mock(return_value=42)
        surface.delete = Mock()
        return surface

    def test_prepared_sibling_keeps_its_window_and_never_reveals_a_superseded_show(self):
        surface = self.surface()
        first, sibling = Mock(pid=10, fitted=(800, 600)), Mock(pid=20, fitted=None)
        sibling.fit.side_effect = lambda w, h: setattr(sibling, "fitted", (w, h))
        first.visible.return_value = True
        sibling.visible.return_value = False
        surface.current = first
        surface.visible = True
        surface.views[10] = first
        ready = dict(running=True, ready=True, seeking=False, presentation_ready=True)
        with patch("practice_surface.NativeViewport", return_value=sibling) as create:
            for _ in range(2):
                surface.prepare_hidden([{"id": "sibling", "pid": 20}])
                surface.attach_threads[20].join(2)
            sibling.attach.assert_called_once_with()
            sibling.fit.assert_called_once_with(800, 600)
            sibling.show.assert_not_called()
            self.assertIs(surface.current, first)
            self.assertFalse(surface.sync(dict(ready, pid=20)))
            self.assertTrue(surface.show_requested)
            sibling.show.assert_called_once_with(frame=None)
            self.assertTrue(surface.sync(dict(ready, pid=10)))
            # Windows had not yet shown sibling, but its outstanding request
            # must be revoked before the Original can become active again.
            sibling.hide.assert_called_once_with(wait=False)
            self.assertIs(surface.current, first)
            create.assert_called_once_with(20, surface)

    def test_background_window_setup_never_blocks_startup_or_an_immediate_click(self):
        surface = self.surface()
        started, release = threading.Event(), threading.Event()
        self.addCleanup(release.set)
        sibling = Mock(pid=27, fitted=None)
        sibling.fit.side_effect = lambda w, h: setattr(sibling, "fitted", (w, h))
        def attach():
            started.set()
            return release.wait(2)
        sibling.attach.side_effect = attach
        sibling.visible.return_value = True
        with patch("practice_surface.NativeViewport", return_value=sibling):
            surface.prepare_hidden([{"id": "soon", "pid": 27}])
            self.assertTrue(started.wait(2))
            self.assertFalse(surface.visible)
            ready = dict(running=True, pid=27, ready=True, presentation_ready=True)
            self.assertFalse(surface.sync(ready))
            sibling.show.assert_not_called()
            sibling.attach.assert_called_once()
            release.set()
            surface.attach_threads[27].join(2)
            self.assertTrue(surface.sync(ready))
            sibling.show.assert_called_once()

    def test_a_variation_click_never_waits_for_the_fallback_image(self):
        ui = Mock(items={"v": {"id": "v"}, "original": {"id": "original"}}, state={},
                  form=None, switch_job=None, version_cover_job=None)
        ui.input_overlay.port = None
        ui.root.after.side_effect = ["first cover", "last cover"]
        TrainerApp.choose_situation(ui, "v", version=True)
        TrainerApp.choose_situation(ui, "original", version=True)
        ui.display.assert_not_called()
        ui.session.settings_for.assert_not_called()
        ui.root.after_cancel.assert_called_once_with("first cover")
        self.assertEqual([c.kwargs["id"] for c in ui.send.call_args_list], ["v", "original"])
        ui.root.after.call_args.args[1]()
        self.assertEqual(ui.display.call_args.args[0]["selected_id"], "original")
