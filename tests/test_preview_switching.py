import threading
import time
import unittest
from unittest.mock import Mock, patch

from preview_worker import PreparedPreview, PreviewWorker

try:
    from replay_preview import ReplayPreview
    from trainer_ui import PracticePane, PracticeSurface, SessionWorker, TrainerApp, transport_state
except ModuleNotFoundError as exc:
    if exc.name not in {"tkinter", "_tkinter"}:
        raise
    PracticeSurface = SessionWorker = None


class PreviewSwitching(unittest.TestCase):
    def test_browsing_replaces_a_pending_request_and_disposes_the_stale_game(self):
        worker = PreviewWorker()
        self.addCleanup(worker.close)
        started, release = threading.Event(), threading.Event()
        self.addCleanup(release.set)
        old_engine, new_engine = Mock(), Mock()
        calls = []

        def late_launch(cancelled):
            calls.append("first")
            started.set()
            release.wait(5)
            return PreparedPreview(old_engine, (), 100, 1)

        def latest(cancelled):
            calls.append("last")
            return PreparedPreview(new_engine, (), 100, 1)

        worker.submit(late_launch)
        self.assertTrue(started.wait(5))
        for _ in range(24):
            worker.submit(lambda token: calls.append("superseded"))
        worker.submit(latest)
        release.set()
        deadline = time.monotonic() + 5
        result = None
        while result is None and time.monotonic() < deadline:
            result = worker.take()
            if result is None:
                time.sleep(0.005)
        self.assertEqual(calls, ["first", "last"])
        self.assertIs(result.engine, new_engine)
        old_engine.stop.assert_called_once_with()
        new_engine.stop.assert_not_called()
        worker.retire(new_engine)
        worker.close()
        new_engine.stop.assert_called_once_with()

    def test_close_joins_an_invalidated_preparation(self):
        worker = PreviewWorker()
        self.addCleanup(worker.close)
        started = threading.Event()
        engine = Mock()

        def build(cancelled):
            started.set()
            cancelled.wait(5)
            return PreparedPreview(engine, (), 100, 1)

        worker.submit(build)
        self.assertTrue(started.wait(5))
        worker.close()
        engine.stop.assert_called_once_with()
        self.assertIsNone(worker.take())
        self.assertFalse(worker.is_alive())


@unittest.skipUnless(SessionWorker, "Python/Tk is unavailable")
class DesktopSwitching(unittest.TestCase):
    def test_enter_immediately_after_play_transfers_the_existing_game(self):
        view = Mock(item={"id": "marked"}, key=("marked", ("game.slp",), 0, 900, True),
                    source=("import", {}), used_sources={}, surface_ready=True,
                    seek_target=None, preload_target=None, dragging=False, intent_ack=15)
        engine, viewport = view.engine, view.viewport
        engine.poll.return_value = dict(promotable=True, ready=True, frame=240, ack=14)
        view._bounded.side_effect = int
        view.position.return_value = dict(loaded=True, frame=240, playing=True)
        entry, cursor = ReplayPreview.take_for_practice(view)
        self.assertIs(entry.engine, engine)
        self.assertIs(entry.viewport, viewport)
        self.assertTrue(cursor["playing"])
        self.assertIsNone(view.engine)
        self.assertIsNone(view.viewport)
        self.assertFalse(view.active)
        engine.command.assert_not_called()
        viewport.hide.assert_not_called()

    def test_trimming_inside_prepared_range_keeps_native_checkpoints(self):
        row = {"id": "mark-1", "path": "game.slp"}
        view = Mock(item=row, start=1200, cue=2640, end=3180, loading=False,
                    key=("mark-1", ("game.slp",), 1200, 3180, True))
        view.session.set_timing.return_value = dict(
            lookback_seconds=30, cue_seconds=6, end_offset=0, speed=100)
        view.session.preview_range.return_value = (1200, 2640, 3000)
        view.preload_target = None
        view.engine.poll.return_value = dict(loaded_from=1200, loaded_through=3180)
        view._apply_range.side_effect = lambda f: ReplayPreview._apply_range(view, f)
        ReplayPreview.set_timing(view, 30, 6, 0)
        view.session.set_timing.assert_called_once_with(row, lookback_seconds=30, cue_seconds=6, end_offset=0)
        self.assertEqual(view.key, ("mark-1", ("game.slp",), 1200, 3000, True))
        view.engine.command_batch.assert_called_once_with([
            ("cue", 2640), ("anchor", 3000), ("end", 3000),
        ])
        view.seek.assert_called_once_with(2640)

    def test_an_active_paused_cue_caches_its_still_without_covering_the_renderer(self):
        view = Mock(poster_image=None, poster_frame=None, poster_retry_at=0)
        view.viewport.visible.return_value = True
        view._save_poster.return_value = True
        ReplayPreview._thumbnail(view, cover=False)
        view._save_poster.assert_called_once_with()
        view._reveal.assert_called_once_with()
        view._conceal.assert_not_called()
        view.poster_image, view.poster_frame = object(), view.frame
        ReplayPreview._thumbnail(view, cover=False)
        view._save_poster.assert_called_once_with()

    def test_preload_never_writes_a_hidden_loop_length_over_a_zero_end_trim(self):
        saved = dict(lead_seconds=6, lookback_seconds=30, end_offset=0, takeover_offset=0)
        view = Mock(selected={"id": "marked-game", "asset": "game"}, state={"settings": saved})
        view.timing = {"lookback_seconds": Mock(), "end_offset": Mock()}
        view.timing["lookback_seconds"].get.return_value = "20"
        self.assertTrue(PracticePane.apply_timing(view))
        view.send.assert_called_once_with("settings", lookback_seconds=20)
        view.timing["end_offset"].get.assert_not_called()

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

    def test_retry_keeps_exact_trim_on_the_far_side_of_the_marker(self):
        saved = dict(lead_seconds=-83/60, lookback_seconds=30, end_offset=85/60,
                     takeover_offset=84/60)
        view = Mock(selected={"id": "marked-game", "path": "original.slp"},
                    state={"settings": saved})
        view.timing = {k: Mock() for k in saved}
        for key, value in saved.items():
            view.timing[key].get.return_value = str(value)
        self.assertTrue(PracticePane.apply_timing(view))
        view.send.assert_not_called()
        view.timing["lead_seconds"].get.assert_not_called()
        view.timing["end_offset"].get.assert_not_called()

    def test_resume_requires_a_matching_source_used_in_this_app_session(self):
        view = Mock(used_sources={})
        row = {"id": "marked-game"}
        view._source_files.return_value = ("original-file-identity",)
        view.session.workspace.get.return_value = {"frame": 1888, "playing": True, "loaded": True}
        self.assertEqual(ReplayPreview.resume_for(view, row), {})
        view.used_sources[row["id"]] = view._source_files(row)
        self.assertEqual(ReplayPreview.resume_for(view, row)["frame"], 1888)
        view._source_files.return_value = ("revised-file-identity",)
        self.assertEqual(ReplayPreview.resume_for(view, row), {})
        view.session.workspace.get.assert_called_once_with(row, "preview")

    def test_primed_native_cue_is_adopted_without_a_second_seek(self):
        view = Mock(start=1200, cue=2640, frame=2640, end=3180, preload_target=3180,
                    preload_ack=6, intent_ack=0, seek_target=None, intent_frame=None)
        view.viewport.renderer = None
        state = dict(ready=True, paused=True, seeking=False, frame=2640, ack=6,
                     loaded_from=1200, loaded_through=3180)
        view.engine.poll.return_value = state
        view._send_position.side_effect = lambda: ReplayPreview._send_position(view)
        ReplayPreview._finish_preload(view, dict(state, loaded_through=2700))
        self.assertEqual(view.preload_target, 3180)
        ReplayPreview._finish_preload(view, state)
        self.assertIsNone(view.preload_target)
        self.assertEqual((view.seek_target, view.seek_ack), (2640, 6))
        view.engine.command.assert_not_called()

    def test_scrubbing_earlier_keeps_preload_and_return_to_cue_selects_exact_still(self):
        view = Mock(item={"first_frame": -123, "last_frame": 8200}, start=1200,
                    cue=2640, end=3180, poster_frame=2590, interaction=0)
        view._bounded.side_effect = lambda f: ReplayPreview._bounded(view, f)
        view._position.side_effect = lambda f: ReplayPreview._position(view, f)
        view.seek.side_effect = lambda f: ReplayPreview.seek(view, f)
        for target, expected in [(1080, 1080), (-1000, -123), (3600, 3600), (9999, 8200)]:
            ReplayPreview.seek(view, target)
            self.assertEqual((view.start, view.frame), (1200, expected))
        view._send_position.reset_mock()
        view._send_position.side_effect = lambda: view._select_poster.assert_called_once_with()
        ReplayPreview.restart(view)
        self.assertEqual(view.intent_frame, 2640)
        view._send_position.assert_called_once_with()
        view._rebuild_preload.assert_not_called()

    def test_natural_or_game_end_rewinds_once_while_manual_pause_and_pending_play_hold(self):
        view = Mock(playing=True, awaiting_play=False, cue=338, end=398)
        for frame in [398, 375]:  # chosen end or an earlier game outcome
            self.assertTrue(ReplayPreview._repeat_at_end(view, dict(paused=True, frame=frame)))
            view.seek.assert_called_with(338, user=False)
        view.seek.reset_mock()
        view.playing = False
        self.assertFalse(ReplayPreview._repeat_at_end(view, dict(paused=True, frame=370)))
        view.playing, view.awaiting_play = True, True
        self.assertFalse(ReplayPreview._repeat_at_end(view, dict(paused=True, frame=338)))
        view.awaiting_play = False
        view.cue = view.end
        view._bounded.side_effect = int
        self.assertTrue(ReplayPreview._repeat_at_end(view, dict(paused=True, frame=398)))
        self.assertFalse(view.playing)
        self.assertEqual(view.frame, 398)
        view.seek.assert_not_called()

    def test_browsing_delays_automatic_starts_and_play_stays_immediate(self):
        view = Mock()
        view.preferences = dict(lookback_seconds=30, cue_seconds=6, end_offset=3, speed=100)
        view.session.timing_for.return_value = view.preferences
        view.previous = view.leaving = view.engine = view.warm_job = view.selection_time = None
        view.loading = view.playing = False
        view.interaction = 0
        view._source_key.side_effect = lambda row, bounds, settings: row["id"]
        view._park.return_value = None
        view._restore.side_effect = lambda record, active: ReplayPreview._restore(view, record, active)
        view._bounded.side_effect = int
        row = dict(path="game.slp", first_frame=-123, last_frame=3000, marker=1800)
        with patch("replay_preview.time.monotonic", side_effect=[10, 10.3, 10.6, 12]):
            ReplayPreview.select(view, dict(row, id="first"), {})
            ReplayPreview.prewarm(view)
            view.after.assert_called_with(150, view._prewarm_selected)
            view.warm_job = None
            ReplayPreview.select(view, dict(row, id="second"), {})
            ReplayPreview.prewarm(view)
            view.after.assert_called_with(450, view._prewarm_selected)
            resume = dict(frame=1700, loaded=True, playing=True)
            ReplayPreview.select(view, dict(row, id="third"), {}, resume, activate=True)
            view.after.assert_called_with(450, view._start)
            view.warm_job = None
            ReplayPreview.select(view, dict(row, id="last"), {})
            ReplayPreview.prewarm(view)
            view.after.assert_called_with(150, view._prewarm_selected)
        schedules = view.after.call_count
        ReplayPreview.toggle(view)
        view._start.assert_called_once_with()
        self.assertEqual(view.after.call_count, schedules)

    def test_parked_preview_keeps_its_hidden_parent(self):
        view = Mock()
        view.preload_target = view.seek_target = None
        view.start, view.end = 30, 120
        engine, viewport = view.engine, view.viewport
        engine.poll.return_value = dict(ready=True, loaded_from=30, loaded_through=120)
        parked = ReplayPreview._park(view)
        self.assertIs(parked.engine, engine)
        self.assertIs(parked.viewport, viewport)
        view._conceal.assert_called_once()
        engine.command.assert_called_once_with("park", 1)
        viewport.detach.assert_not_called()
        self.assertIsNone(view.engine)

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
            ("switch", "one"), ("switch", "two"), ("notes", "two"),
            ("switch", "three"), ("switch", "four"),
        ]:
            worker.tasks.put((action, {"id": identity}))
        worker.tasks.put(None)
        worker.run()
        actions = [(call.args[0], call.kwargs["id"]) for call in session.command.call_args_list]
        self.assertEqual(actions, [("switch", "two"), ("notes", "two"), ("switch", "four")])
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
        with patch("trainer_ui.NativeViewport", return_value=sibling) as create:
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
        with patch("trainer_ui.NativeViewport", return_value=sibling):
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

    def test_notes_survive_returning_before_the_saved_snapshot_arrives(self):
        ui = Mock()
        ui.note_id = "other"
        ui.queued_notes = {}
        ui.note_drafts = {"original": "Cover the roll."}
        # The save was confirmed while its snapshot was hidden by another click.
        TrainerApp.display_note(ui, "original", "")
        ui.note_editor.insert.assert_called_once_with("1.0", "Cover the roll.")
        self.assertEqual(ui.note_drafts["original"], "Cover the roll.")
        TrainerApp.display_note(ui, "original", "Cover the roll.")
        self.assertNotIn("original", ui.note_drafts)
