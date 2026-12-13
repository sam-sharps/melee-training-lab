import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from fighter_states import paused_fighters
from session import FighterReference


class ReplayTimingTests(unittest.TestCase):
    def reference(self, data):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "reference.csv"
            path.write_bytes(b"frame,port,character,state,action_frame\r\n" + data)
            return FighterReference(path)

    def test_independent_transitions_and_rewind_include_frozen_frames(self):
        ref = self.reference(
            b"-2,0,18,66,9\r\n-2,3,22,90,1\r\n"
            b"-1,0,18,66,9\r\n-1,3,22,90,1\r\n"
            b"0,0,18,71,0\r\n0,3,22,90,2\r\n"
            b"1,0,18,71,2\r\n1,3,22,38,0"
        )
        for frame, expected in [(-2, [2, 3]), (-1, [1, 2]), (0, [None, 1]),
                                (1, [None, None]), (-2, [2, 3])]:
            rows = ref.get(frame, timing=True)
            self.assertEqual([r["state_left"] for r in rows], expected)
        self.assertNotIn("state_left", ref.get(-2)[0])

    def test_gaps_truncation_and_corruption_are_not_transitions(self):
        for tail in [b"", b"3,0,1,14,0", b"2,0,1,,0\n3,0,1,14,0",
                     b"2,1,1,14,0\n3,0,1,14,0", b"malformed\n2,0,1,14,0"]:
            with self.subTest(tail=tail):
                ref = self.reference(b"1,0,1,24,2\n" + tail)
                self.assertIsNone(ref.get(1, timing=True)[0]["state_left"])


class PausedTimingTests(unittest.TestCase):
    def setUp(self):
        one = dict(frame="101", port="0", character="1", state="68", action_frame="11",
                   hitlag="3", hitstun="0", animation_left="29")
        two = dict(frame="101", port="1", character="18", state="90", action_frame="1",
                   hitlag="3", hitstun="36", animation_left="59")
        self.engine = dict(paused=True, presentation_ready=True, frame=101,
                           participants=[dict(port=0, character="Fox"), dict(port=1, character="Marth")],
                           fighters=[one, two], armed_port=0, takeover=-1,
                           source_fighters=[dict(two, state_left=41), dict(one, state_left=18)])

    def test_observed_transition_takes_priority_over_replay_and_animation(self):
        self.engine["fighters"][0]["state_left"] = "15"
        one, two = paused_fighters(self.engine)
        self.assertEqual(one.motion_timer, ("State", 15))
        self.assertEqual(two.motion_timer, ("State", 41))
        self.assertEqual((two.hitlag, two.hitstun), (3, 36))
        self.engine.pop("source_fighters")
        one, two = paused_fighters(self.engine)
        self.assertEqual(one.motion_timer, ("State", 15))
        self.assertEqual(two.motion_timer, ("Anim", 59))

    def test_a_change_to_either_port_invalidates_both_replay_futures(self):
        for flags in [dict(modified_attempt=True), dict(edited_port=0), dict(takeover=1),
                      dict(retained_fork_port=0), dict(recording=True), dict(opponent=2),
                      dict(replay_muted=1), dict(fidelity_report={"status": "diverged"})]:
            with self.subTest(flags=flags):
                players = paused_fighters(dict(self.engine, **flags))
                self.assertEqual([p.motion_timer for p in players], [("Anim", 29), ("Anim", 59)])
                self.assertEqual((players[1].hitlag, players[1].hitstun), (3, 36))
        for stale in [dict(frame="102"), dict(hitlag="1"), dict(state="15"), dict(action_frame="0")]:
            with self.subTest(stale=stale):
                source = self.engine["source_fighters"].copy()
                source[0] = dict(source[0], **stale)
                pair = paused_fighters(dict(self.engine, source_fighters=source))
                self.assertTrue(all(p.state_left is None for p in pair))

    def test_live_animation_fallback_labels_loops_and_finite_clocks(self):
        self.engine["modified_attempt"] = True
        for action, loop, label in [(14, 1, "Loop"), (24, 0, "Jump squat"), (73, 0, "Landing lag"),
                                    (181, 0, "Shieldstun"), (65, 0, "Anim")]:
            self.engine["fighters"][0].update(state=str(action), animation_loop=str(loop), state_left="12")
            self.assertEqual(paused_fighters(self.engine)[0].motion_timer, (label, 29))
        for unavailable in ("", None, "0", "-5", "nan"):
            self.engine["fighters"][0]["animation_left"] = unavailable
            self.assertIsNone(paused_fighters(self.engine)[0].motion_timer)
