"""Library names and focus stay recognizable across filtering, notes, and variations."""

import unittest

from library_labels import automatic_title, library_labels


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
        self.assertEqual(library_labels(rows), labels)
        self.assertTrue(labels["c"].startswith("Jump to ledge\n"))

    def test_named_bookmark_keeps_matchup_and_stage_when_notes_change(self):
        self.first.update(title="Shield drop", notes="Late grab")
        rows = [self.first, self.second, self.child]
        labels = library_labels(rows)
        self.assertEqual(labels["a"], "Shield drop\nYoshi’s Story · Marth vs. Falco")
        self.assertEqual(labels["b"], "Marth vs. Falco\nYoshi’s Story")
        self.first["notes"] = "Turn around sooner"
        self.assertEqual(library_labels(rows), labels)
        self.second["title"] = "Shield drop"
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
        self.first["title"] = "Cover low"
        opened = dict(self.first, id="game", kind="replay", title="Tournament game")
        saved = dict(self.first, id="take", kind="version", title="Run off")
        labels = library_labels([self.first, opened, saved])
        for identity, title in (("a", "Cover low"), ("game", "Tournament game"), ("take", "Run off")):
            self.assertEqual(labels[identity].splitlines(), [title, "Riley vs. Fiction", "Yoshi’s Story · Marth vs. Falco"])

    def test_untitled_replay_and_its_marks_say_which_moment_they_are(self):
        game = dict(self.first, id="game", kind="replay", title="", first_frame=-123, marker=-123,
                    player_name="Riley", opponent_name="Fiction")
        mark = dict(game, id="mark", kind="custom", replay_id="game", marker=477)
        labels = library_labels([game, mark])
        people = "Riley vs. Fiction\nMarth vs. Falco · Yoshi’s Story\n"
        self.assertEqual(labels, {"game": people + "Full match", "mark": people + "0:10.00"})

    def test_only_made_up_titles_count_as_automatic(self):
        for title in ("", "Marth vs. Falco", "Marth vs. Falco · 0:02.05", "Game_20260519T123456"):
            self.assertTrue(automatic_title(dict(self.first, title=title)), title)
        for title in ("Marth vs. Falco edgeguard", "Grand finals", "Game_20260519T123456 last stock"):
            self.assertFalse(automatic_title(dict(self.first, title=title)), title)

    def test_missing_identity_uses_its_port_and_duplicate_aliases_use_codes(self):
        self.first.update(player_name="Léon", port=3, opponent_port=1)
        self.second.update(opponent_name="えい", port=1, opponent_port=3)
        labels = library_labels([self.first, self.second])
        self.assertTrue(labels["a"].startswith("Léon vs. P2\n"))
        self.assertTrue(labels["b"].startswith("P2 vs. えい\n"))
        self.first.update(opponent_name="Léon", connect_code="LEON#1", opponent_code="LEON#9")
        self.assertTrue(library_labels([self.first])["a"].startswith("LEON#1 vs. LEON#9\n"))
