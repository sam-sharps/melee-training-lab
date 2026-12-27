"""The open situation's name, its variations and the actions that manage them."""

from types import SimpleNamespace
from unittest.mock import Mock

from desk import DeskTestCase


class MatchHeaderTests(DeskTestCase):
    SIZE = "1120x740"

    def setUp(self):
        super().setUp()
        self.original = dict(self.lab.make_row("original", "Marth vs. Falco", "Marth", "Falco", "Battlefield", ""),
                             kind="bookmark", path=str(self.profile / "original.slp"))
        self.saved = dict(self.original, id="child", kind="version", parent_id="original", root_id="original",
                          title="Jump")
        for row in (self.original, self.saved):
            self.lab.personal[row["id"]] = row
        self.app.choose_situation = Mock()

    def show(self, row, **engine):
        self.lab.selected_id = row["id"]
        self.app.display(dict(self.lab.snapshot(), engine=dict(
            situation_id=row["id"], situation=row, running=True, paused=True, frame=0, **engine)))
        self.pump()

    def manage(self):
        self.app.header.fill_menu()
        return self.app.header.manage_menu

    def test_editing_and_switching_preserve_header_and_viewport_bounds(self):
        header = self.app.header
        for width in (900, 1120, 1520):
            self.resize(f"{width}x740")
            baseline = None
            for row, dirty in ((self.original, False), (self.original, True), (self.saved, False),
                               (self.saved, True), (self.original, False)):
                with self.subTest(width=width, row=row["id"], dirty=dirty):
                    self.show(row, modified_attempt=dirty)
                    self.assertTrue(self.app.practice.winfo_ismapped())
                    bounds = [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height())
                              for w in (header, header.bar, header.picker, header.pair_button, header.manage_button,
                                        self.app.player.canvas)]
                    baseline = baseline or bounds
                    self.assertEqual(bounds, baseline)

    def test_the_picker_appears_once_there_is_something_to_pick(self):
        header = self.app.header
        del self.lab.personal["child"]
        self.show(self.original)
        self.assertFalse(header.picker.winfo_ismapped())
        self.assertTrue(header.pair_button.winfo_ismapped())
        height = self.app.player.canvas.winfo_height()
        self.show(self.original, modified_attempt=True)
        self.assertTrue(header.picker.winfo_ismapped())
        self.assertEqual(header.label["text"], "Unsaved · From")
        self.assertEqual(header.picker.get(), "Original")
        self.assertEqual(self.app.player.canvas.winfo_height(), height)
        self.lab.personal["child"] = self.saved
        self.show(self.saved, modified_attempt=True)
        self.assertEqual(header.label["text"], "Unsaved · In")
        self.assertEqual(header.picker.get(), "Jump")
        self.show(self.original)
        self.assertEqual(header.label["text"], "Variation")
        self.assertEqual(header.picker["values"], ("Original", "Jump"))
        header.picker.current(1)
        header.choose()
        self.app.choose_situation.assert_called_once_with("child", version=True)

    def test_manage_offers_only_what_applies_and_cancel_deletes_nothing(self):
        self.show(self.original)
        self.assertEqual(self.labels(self.manage()), ["Rename situation…", "Copy to a new situation…"])
        self.show(self.saved)
        menu = self.manage()
        self.assertEqual(self.labels(menu), ["Rename variation…", "Copy to a new situation…", "Delete variation…"])
        menu.invoke("Rename variation…")
        self.pump()
        title = self.app.details.title
        self.assertEqual(self.app.panel.get(), "library")
        self.assertEqual(title.widget.selection_get(), "Jump")
        self.app.send.reset_mock()
        menu.invoke("Delete variation…")
        self.app.form.cancel()
        self.app.send.assert_not_called()
        self.assertIsNone(self.app.form)
        menu.invoke("Delete variation…")
        self.assertEqual(self.app.form.submit_button["text"], "Delete variation")
        self.app.form.submit_button.invoke()
        self.app.send.assert_called_once_with("delete", id="child", expected_kind="version")
        self.assertEqual(self.app.transition, ("delete", "child"))

    def test_deleting_an_open_attempt_offers_to_save_it_first(self):
        self.show(self.saved, ready=True, presentation_ready=True)
        self.app.state["has_practice_attempt"] = True
        self.app.delete()
        self.assertIn("unsaved attempt", self.app.form.body.grid_slaves(row=0)[0]["text"])
        self.app.form.body.grid_slaves(row=1)[0].invoke()
        self.assertEqual(self.app.form.submit_button["text"], "Save variation")
        self.assertNotIn("delete", [action for action, _ in self.sent()])

    def test_a_form_pauses_a_playing_game_and_resumes_only_what_it_paused(self):
        def commands():
            return [action for action, _ in self.sent() if action in ("pause", "resume")]

        self.show(self.original, ready=True, presentation_ready=True, pid=5)
        self.app.new()
        self.app.form.cancel()
        self.assertEqual(commands(), [])  # It was already frozen.
        playing = dict(self.app.state["engine"], paused=False)
        self.app.practice.display(dict(self.app.state, engine=playing))
        self.app.state["engine"] = playing
        self.app.new()
        self.app.form.cancel()
        self.assertEqual(commands(), ["pause", "resume"])
        self.app.new()
        self.app.pending_selection = "child"
        self.app.form.cancel()
        self.assertEqual(commands(), ["pause", "resume", "pause"])

    def test_stale_deletion_result_preserves_the_newer_practice_switch(self):
        self.show(self.original)
        self.app.display = Mock()
        self.app.worker = SimpleNamespace(results=self.app.worker.results, tasks=Mock(), poll_queued=False)
        self.app.pending, self.app.pending_selection = 1, "next"
        self.app.transition = ("enter", "next")
        self.app.worker.results.put(("delete", {"id": "removed", "expected_kind": "version"},
                                     {"selected_id": "parent", "engine": {"running": False}}, None))
        self.app.service_events()
        self.app.display.assert_not_called()
        self.assertEqual(self.app.transition, ("enter", "next"))
