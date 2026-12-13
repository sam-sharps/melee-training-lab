"""Opt-in native checks using the Marth Falco Edgeguard example.

Set MELEE_LAB_EDGEGUARD to the example .mtlab, MELEE_LAB_ENGINE to your
built engine, and MELEE_LAB_DISC to your own disc image. Runs in a new
library with scripted controller inputs and dummy audio.
"""

import os
from pathlib import Path
import struct
import tempfile
import time
import unittest
from unittest.mock import patch

from engine_session import Engine
from fighter_recordings import RecordingTape
from session import LabSession


@unittest.skipUnless(os.environ.get("MELEE_LAB_EDGEGUARD"), "Requires the native edgeguard fixture")
class NativeReactions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        env = patch.dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy", MELEE_LAB_DATA=tmp.name)
        env.start()
        cls.addClassCleanup(env.stop)
        cls.lab = LabSession(tmp.name, scan=False)
        cls.addClassCleanup(cls.lab.close)
        rid = cls.lab.command("open_replay", path=Path(os.environ["MELEE_LAB_EDGEGUARD"]))["selected_id"]
        cls.original = cls.lab.selection()
        stage = Engine.stage_tape

        def prepare(engine, *args, **kwargs):
            directory = stage(engine, *args, **kwargs)
            # One fresh A press to take over in each scenario.
            presses = {278, 4321, 5285, 5368}
            pads = b"".join(struct.pack("<H6x", 0x100 if f in presses else 0) for f in range(5400))
            (directory / "physical-input.bin").write_bytes(struct.pack("<8siI", b"MLABPAD1", 0, 5400) + pads)
            for slot, stick in ((1, -80), (2, 80)):
                (directory / f"slot{slot}.pad").write_bytes(
                    struct.pack("<8sIHb5x", b"MLABSLO1", 1, 0, stick))
            return directory

        fixture = patch.object(Engine, "stage_tape", prepare)
        fixture.start()
        cls.addClassCleanup(fixture.stop)
        cls.lab.command("enter", id=rid, paused=True)
        cls.wait(5271)

    @classmethod
    def wait(cls, frame):
        until = time.monotonic() + 25
        while time.monotonic() < until:
            state = cls.lab.snapshot()["engine"]
            if state.get("error"):
                raise AssertionError(state["error"])
            if (state.get("ready") and state.get("presentation_ready") and state.get("paused")
                    and not state.get("seeking") and state.get("frame") == frame
                    and state.get("ack", -1) >= cls.lab.engine.seq):
                return state
            time.sleep(.005)
        raise AssertionError(f"Expected frame {frame}, reached {state.get('frame')}")

    def step(self, frame):
        self.lab.command("step")
        return self.wait(frame)

    def open_version(self, row):
        self.lab.command("version", id=row["id"], practice=True, frame=5271)
        self.wait(5271)

    def tracks(self, row):
        return RecordingTape(*self.lab.prepare(row)).tracks

    def scenario(self, human, start, end, *, after_first=None, **overrides):
        settings = dict(opponent_mode="original", opponent_start="input", di=0, sdi=0,
                        tech_response=0, shield_response=0, getup=0)
        self.lab.command("control", port=human)
        self.lab.command("settings", **(settings | overrides))
        self.lab.command("seek", frame=start - 1)
        self.wait(start - 1)
        results = {}
        for frame in range(start, end + 1):
            event = self.step(frame)
            self.assertEqual(event["takeover"], human)
            fighter = next(f for f in event["fighters"] if int(f["port"]) != human)
            results[frame] = dict(fighter, pad=event["pads"][1 - human])
            if frame == start and after_first:
                after_first()
        self.lab.command("retry")
        self.wait(5271)
        return results

    def test_frame_response_plays_without_takeover_and_saves_the_actual_inputs(self):
        self.addCleanup(self.open_version, self.original)
        source = self.tracks(self.original)
        self.lab.command("control", port=0)
        self.lab.command("settings", opponent_start="frame", opponent_frame=5277, opponent_mode="shield")
        # The fixture has no physical input until frame 5285.
        attempt = {f: self.step(f) for f in range(5272, 5283)}
        self.assertTrue(all(e["takeover"] == -1 for e in attempt.values()))
        self.assertFalse(attempt[5276]["opponent_active"])
        self.assertTrue(attempt[5277]["opponent_active"])
        self.assertEqual(attempt[5277]["first_edit"], 5277)
        self.assertEqual(attempt[5277]["pads"][0][0], 0x10)  # Marth's recorded Z
        self.assertEqual(attempt[5277]["pads"][1], [0x40, 0, 0, 0, 0, 140, 0])

        self.lab.command("save_version", target="game", title="Scheduled shield")
        self.wait(5271)
        saved = self.lab.selection()
        self.assertEqual(self.lab.settings_for(saved)["opponent_mode"], "original")
        recorded = self.tracks(saved)
        self.assertEqual(recorded[0].identity, source[0].identity)
        self.assertEqual(recorded[1].differing_frame(source[1]), 5277)
        for frame, expected in attempt.items():
            replay = self.step(frame)
            self.assertFalse(replay["opponent_active"])
            self.assertEqual(replay["pads"], expected["pads"])

    def test_mixed_recording_keeps_the_divergence_before_the_clip(self):
        self.addCleanup(self.open_version, self.original)
        rows = {row["title"]: row for row in self.lab.all_rows().values()}
        expected = self.tracks(rows["Cover 2"])
        self.open_version(rows["Solution"])
        self.lab.command("control", port=0)
        self.lab.command("settings", opponent_start="clip", opponent_mode="original",
                         opponent_tracks=[expected[1].identity])
        self.lab.command("practice", target="game")
        self.assertEqual(self.wait(5271)["first_edit"], 5227)
        self.lab.command("pause")
        self.wait(5271)
        for frame in range(5272, 5276):
            self.step(frame)
        self.lab.command("save_version", target="game", title="Combined tracks")
        self.wait(5271)
        saved = self.lab.selection()
        self.assertEqual(self.lab.settings_for(saved)["opponent_tracks"], [])
        actual = self.tracks(saved)
        for port in (0, 1):
            self.assertEqual(actual[port].identity, expected[port].identity)

    def test_throw_di_changes_the_release_trajectory(self):
        toward = self.scenario(0, 4321, 4334, di=2)
        away = self.scenario(0, 4321, 4334, di=3)
        self.assertLess(float(toward[4334]["x"]), float(away[4334]["x"]) - 10)

    def test_sdi_resets_held_stick_then_leaves_last_input_for_launch(self):
        toward = self.scenario(1, 5368, 5380, di=2, sdi=1)
        away = self.scenario(1, 5368, 5380, di=3, sdi=1)
        self.assertAlmostEqual(float(toward[5375]["y"]) - float(toward[5369]["y"]), 18, places=3)
        self.assertEqual(toward[5376]["pad"][1:3], [-100, 0])
        self.assertEqual(toward[5377]["pad"][1:3], [80, 0])
        self.assertLess(float(toward[5380]["x"]), float(away[5380]["x"]) - 10)

    def test_tech_avoids_the_original_early_l_press(self):
        for choice, state in ((1, 199), (2, 200), (3, 201)):
            with self.subTest(choice=choice):
                frames = self.scenario(1, 5368, 5411, tech_response=choice)
                self.assertFalse(frames[5380]["pad"][0] & 0x60)
                self.assertEqual(int(frames[5411]["state"]), state)

    def test_weight_edits_only_apply_to_the_next_attempt(self):
        def select(slot):
            for n in range(1, 7):
                self.lab.command("weight", slot=n, value=int(n == slot))

        select(1)
        first = self.scenario(0, 5285, 5287, opponent_mode="random", after_first=lambda: select(2))
        retry = self.scenario(0, 5285, 5287, opponent_mode="random")
        self.assertEqual([f["pad"][1] for f in first.values()], [-80] * 3)
        self.assertEqual([f["pad"][1] for f in retry.values()], [80] * 3)

    def test_shield_override_only_reacts_after_shieldstun(self):
        idle = self.scenario(1, 5285, 5290, shield_response=2)
        self.assertEqual(int(idle[5285]["state"]), 14)  # Wait
        self.assertEqual(int(idle[5290]["state"]), 20)  # Dash
        shine = self.scenario(0, 278, 293, shield_response=3)
        self.assertEqual(int(shine[288]["state"]), 24)  # Jump squat
        self.assertEqual(int(shine[293]["state"]), 365)  # Falco's aerial reflector
