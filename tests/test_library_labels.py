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

    def test_players_distinguish_matches_and_preserve_titles_and_repeat_marks(self):
        self.first.update(player_name="Riley", opponent_name="Fiction")
        self.second.update(player_name="Riley", opponent_name="Axe")
        mark = dict(self.first, id="again", marker=700)
        labels = library_labels([self.second, mark, self.first])
        self.assertEqual(labels["a"], "Riley vs. Fiction\nMarth vs. Falco · Yoshi’s Story\nMark 1")
        self.assertTrue(labels["again"].endswith("Mark 2"))
        self.assertEqual(labels["b"], "Riley vs. Axe\nMarth vs. Falco · Yoshi’s Story")
        self.first["custom_title"] = "Cover low"
        opened = dict(self.first, id="game", kind="replay", title="Tournament game")
        saved = dict(self.first, id="take", kind="version", title="Run off")
        labels = library_labels([self.first, opened, saved])
        for identity, title in (("a", "Cover low"), ("game", "Tournament game"), ("take", "Run off")):
            self.assertEqual(labels[identity].splitlines(), [title, "Riley vs. Fiction", "Yoshi’s Story · Marth vs. Falco"])

    def test_missing_identity_uses_its_port_and_duplicate_aliases_use_codes(self):
        self.first.update(player_name="Léon", port=3, opponent_port=1)
        self.second.update(opponent_name="えい", port=1, opponent_port=3)
        labels = library_labels([self.first, self.second])
        self.assertTrue(labels["a"].startswith("Léon vs. P2\n"))
        self.assertTrue(labels["b"].startswith("P2 vs. えい\n"))
        self.first.update(opponent_name="Léon", connect_code="LEON#1", opponent_code="LEON#9")
        self.assertTrue(library_labels([self.first])["a"].startswith("LEON#1 vs. LEON#9\n"))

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
