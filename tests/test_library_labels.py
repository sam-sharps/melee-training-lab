"""Library names and focus stay recognizable across filtering, notes, and variations."""

import unittest
from unittest.mock import Mock

try:
    from trainer_ui import TrainerApp, library_labels
except ModuleNotFoundError as error:
    if error.name not in {"tkinter", "_tkinter"}:
        raise
    TrainerApp = None


@unittest.skipUnless(TrainerApp, "Tkinter unavailable")
class LibraryRows(unittest.TestCase):
    def setUp(self):
        self.first = dict(id="a", kind="bookmark", player="Marth", opponent="Falco",
                          stage="Yoshi’s Story", marker=300, path="same.slp", date="2026-05-19")
        self.second = dict(self.first, id="b", marker=450)
        self.child = dict(self.first, id="c", kind="version", parent_id="a", title="Jump to ledge")

    def test_duplicate_marks_and_notes_have_distinct_two_line_labels(self):
        rows = [self.second, self.first, self.child]
        labels = library_labels(rows)
        self.assertEqual(labels["a"], "Marth vs. Falco\nYoshi’s Story · Mark 1")
        self.assertEqual(labels["b"], "Marth vs. Falco\nYoshi’s Story · Mark 2")
        self.assertEqual(library_labels(reversed(rows)), labels)
        self.second["notes"] = "\n  Cover the platform tech  \nTry a later aerial"
        labels = library_labels(rows)
        self.assertEqual(labels["b"], "Cover the platform tech\nYoshi’s Story · Marth vs. Falco")
        self.assertEqual(labels["a"], "Marth vs. Falco\nYoshi’s Story")
        self.assertTrue(labels["c"].startswith("Jump to ledge\n"))

    def test_named_bookmark_keeps_matchup_and_stage_when_notes_change(self):
        self.first.update(custom_title="Shield drop", title="Shield drop", notes="Late grab")
        rows = [self.first, self.second, self.child]
        labels = library_labels(rows)
        self.assertEqual(labels["a"], "Shield drop\nYoshi’s Story · Marth vs. Falco")
        self.assertEqual(labels["b"], "Marth vs. Falco\nYoshi’s Story")
        self.first["notes"] = "Turn around sooner"
        self.assertEqual(library_labels(rows), labels)
        self.second["custom_title"] = "Shield drop"
        labels = library_labels(rows)
        self.assertTrue(labels["a"].endswith("Mark 1"))
        self.assertTrue(labels["b"].endswith("Mark 2"))

    def test_filter_highlights_the_visible_variation_or_its_visible_parent(self):
        view = Mock(items={row["id"]: row for row in (self.first, self.second, self.child)},
                    state={"selected_id": "c"}, pending_selection=None, folder_id="")
        view.library_anchor = lambda item: TrainerApp.library_anchor(view, item)
        visible = set()
        view.library.exists.side_effect = lambda key: key in visible
        view.library.get_children.side_effect = lambda: tuple(visible)
        view.library.delete.side_effect = lambda *keys: visible.difference_update(keys)
        view.library.insert.side_effect = lambda *_, iid, values: visible.add(iid)
        view.library.yview.return_value = (0., 1.)
        view.filter.get.return_value = "All situations"
        for search, expected in (("ledge jump", {"c"}), ("Yoshi Mark 1", {"a"}), ("no such note", set())):
            view.search.get.return_value = search
            TrainerApp.draw_library(view)
            self.assertEqual(visible, expected)
            if expected:
                selected = next(iter(expected))
                view.library.selection_set.assert_called_with(selected)
                view.library.see.assert_called_with(selected)
            else:
                view.empty_search.grid.assert_called_once()
        TrainerApp.clear_library_filters(view)
        view.filter.set.assert_called_once_with("All situations")
        view.search.set.assert_called_once_with("")
