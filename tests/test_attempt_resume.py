"""Opt-in native cursor checks using the same local setup as test_native_reactions."""

import os
from pathlib import Path
import struct
import tempfile
import time
import unittest
from unittest.mock import patch

from frame_inputs import PAD_BUTTONS
from session import LabSession


@unittest.skipUnless(os.environ.get("MELEE_LAB_EDGEGUARD"), "Requires the native edgeguard fixture")
class AttemptResume(unittest.TestCase):
    def wait(self, frame=None):
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            state = self.lab.snapshot()["engine"]
            self.assertFalse(state.get("error"), state.get("error"))
            if (state.get("presentation_ready") and not state.get("seeking")
                    and state.get("paused") and state.get("ack", -1) >= self.lab.engine.seq
                    and (frame is None or frame == state.get("frame"))):
                return state
            time.sleep(.01)
        self.fail(f"Expected paused frame {frame}, reached {state.get('frame')}")

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        env = patch.dict(os.environ, MELEE_LAB_DATA=tmp.name, SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
        env.start()
        self.addCleanup(env.stop)
        self.lab = LabSession(tmp.name, scan=False)
        self.addCleanup(self.lab.close)
        replay = Path(os.environ["MELEE_LAB_EDGEGUARD"])
        self.original = self.lab.command("open_replay", path=replay)["selected_id"]
        self.sibling = next(row["id"] for row in self.lab.personal.values() if row.get("parent_id") == self.original)

    def test_input_window_nudges_survive_switch_and_leave_saved_take_playable(self):
        send = self.lab.command
        send("enter", id=self.original, paused=True)
        state = self.wait(5271)
        target = dict(id=self.original, pid=state["pid"])
        send("input_window", point="both", frame=5277, **target)
        for _ in range(3):
            send("input_window", point="input_unlock", delta=-1, **target)
        send("input_window", point="force_at", delta=1, **target)
        self.assertEqual(self.wait(5271)["armed_from"], 5274)
        send("enter", id=self.sibling, paused=True)
        self.assertEqual(self.wait()["force_at"], 2147483647)
        send("enter", id=self.original, paused=True)
        state = self.wait(5271)
        self.assertEqual((state["armed_from"], state["force_at"]), (5274, 5278))
        send("seek", frame=5277)
        self.assertEqual(self.wait(5277)["takeover"], -1)
        send("step")
        state = self.wait(5278)
        self.assertEqual((state["takeover"], state["takeover_frame"]), (0, 5278))
        # A plugged-in controller can rest a step or two away from zero.
        self.assertEqual(state["pads"][0][0], 0)
        self.assertLess(max(map(abs, state["pads"][0][1:])), 5)
        send("discard_inputs", owner=self.original, pid=state["pid"], frame=5278, first=True)
        self.assertEqual(self.wait(5278)["armed_from"], 5274)
        send("retry")
        send("pause")
        self.wait()
        send("seek", frame=5277)
        self.assertEqual(self.wait(5277)["armed_from"], 5274)
        send("step")
        self.assertEqual(self.wait(5278)["takeover_frame"], 5278)
        send("save_version", target="game", title="Neutral handoff")
        self.wait()
        created = next(r for r in self.lab.personal.values() if r["title"] == "Neutral handoff")
        settings = self.lab.settings_for(created)
        self.assertIsNone(settings["force_at"])
        self.assertIsNone(settings["input_unlock"])
        self.assertEqual(self.lab.settings_for(self.lab.personal[self.original])["force_at"], 5278)

    def test_switch_and_save_directly_after_scrub(self):
        send = self.lab.command
        original, sibling = self.original, self.sibling
        send("enter", id=original, paused=True)
        self.wait(5271)
        for frame in (6120, 5308):
            # Deliberately don't wait for the seek before switching.
            send("seek", frame=frame)
            send("version", id=sibling, practice=True)
            self.wait()
            send("version", id=original, practice=True)
            state = self.wait()
            self.assertEqual(state["frame"], frame)
            self.assertFalse(state["play_on_show"])

        pad = [0x100, 0, 0, 0, 0, 0, 0]
        send("patch_inputs", buttons=PAD_BUTTONS, axes=63, owner=original, pid=state["pid"], port=0, frame=5308, pad=pad)
        self.wait(5308)
        send("seek", frame=5250)
        send("save_version", target="game", title="Rewound take")
        self.wait()
        self.assertEqual(self.lab.selection()["recorded_end"], 5250)
        self.assertEqual(self.lab.opening_position(self.lab.personal[original])["frame"], 5250)
        send("seek", frame=5308)
        self.assertEqual(self.wait(5308)["pads"][0], pad)

    def test_switch_preserves_timed_loop_choice_and_phase_but_retry_draws_again(self):
        send = self.lab.command
        directory = self.lab.slots_dir(self.lab.selection())
        directory.mkdir(parents=True, exist_ok=True)
        for number, xs in enumerate(((-80, -70, -60), (80, 70, 60)), start=1):
            pads = b"".join(struct.pack("<Hb5x", 0, x) for x in xs)
            (directory / f"slot{number}.pad").write_bytes(struct.pack("<8sI", b"MLABSLO1", len(xs)) + pads)
        send("enter", id=self.original, paused=True)
        self.wait(5271)
        send("settings", opponent_mode="random", opponent_start="frame", opponent_frame=5277)
        send("weight", slot=2, value=0)
        self.wait(5271)

        def check_loop(start, end, slot, *, edited=False):
            for frame in range(start, end + 1):
                send("step")
                state = self.wait(frame)
                if frame < 5277:
                    self.assertFalse(state["opponent_active"], frame)
                    continue
                self.assertEqual(state["response_slot"], slot, frame)
                x = (80, 70, 60)[(frame - 5277) % 3]
                expected = -x if slot == 1 else x
                self.assertEqual(state["pads"][1][1], 17 if edited and frame == 5281 else expected, frame)

        check_loop(5272, 5283, 1)
        # A retained edit must win even over the correctly selected loop.
        send("seek", frame=5281)
        state = self.wait(5281)
        send("patch_inputs", buttons=PAD_BUTTONS, axes=63, owner=self.original, pid=state["pid"], port=1, frame=5281,
             pad=[0, 17, 0, 0, 0, 0, 0])
        self.assertEqual(self.wait(5281)["pads"][1][1], 17)
        # Make a reroll deterministic. Park while inspecting *before* the
        # first generated tick, then cross both the trigger and the old end.
        send("weight", slot=2, value=1)
        send("weight", slot=1, value=0)
        send("seek", frame=5273)
        self.wait(5273)
        for cursor in (5273, 5279):
            send("version", id=self.sibling, practice=True)
            self.wait()
            send("version", id=self.original, practice=True)
            self.wait(cursor)
            check_loop(cursor + 1, 5279 if cursor == 5273 else 5286, 1, edited=True)

        send("retry")
        self.wait(5271)
        check_loop(5272, 5281, 2)
        send("seek", frame=5273)
        self.wait(5273)
        send("clear_slot", slot=2)
        self.assertEqual(self.lab.settings["opponent_mode"], "original")
