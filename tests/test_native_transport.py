"""Opt-in playback checks. Use the same three variables as test_native_reactions."""

import os
from pathlib import Path
import struct
import tempfile
import time
import unittest
from unittest.mock import patch

from engine_session import Engine
from session import LabSession
from situation_workspace import PAD_HEADER, STREAMS


@unittest.skipUnless(os.environ.get("MELEE_LAB_EDGEGUARD"), "Requires the native edgeguard fixture")
class TransportFixture(unittest.TestCase):
    short_source = False
    live_pad = False

    @classmethod
    def setUpClass(cls):
        folder = cls.enterClassContext(tempfile.TemporaryDirectory())
        cls.enterClassContext(patch.dict(os.environ, MELEE_LAB_DATA=folder,
                                         SDL_AUDIODRIVER="dummy", SDL_AUDIO_DRIVER="dummy"))
        lab = cls.lab = LabSession(folder, scan=False)
        cls.addClassCleanup(lab.close)
        rid = lab.command("open_replay", path=Path(os.environ["MELEE_LAB_EDGEGUARD"]))["selected_id"]
        if cls.short_source:
            lab.command("clip_range", id=rid, start=5271, end=5280)
        stage = Engine.stage_tape

        def prepare(engine, *args, **kwargs):
            path = stage(engine, *args, **kwargs)
            # A neutral controller, or one A press just before the short tape runs out.
            (path / "physical-input.bin").write_bytes(
                struct.pack("<8siIH6x", b"MLABPAD1", 5275, 1, 0x100 if cls.short_source else 0))
            if cls.live_pad:
                (path / "physical-live.bin").write_bytes(bytes(8))
            if cls.short_source:
                # Model a replay that stopped recording mid-match. Staged
                # files can be hard links. Replace only the session copies.
                magic, first, _ = PAD_HEADER.unpack_from((path / "timeline.bin").read_bytes())
                count = 5280 - first + 1
                for name, _, stride in STREAMS:
                    stream = path / name
                    if stream.exists():
                        header = PAD_HEADER.pack(magic, first, count) if name == "timeline.bin" else b""
                        contents = stream.read_bytes()[len(header):len(header) + count * stride]
                        stream.unlink()
                        stream.write_bytes(header + contents)
            return path

        with patch.object(Engine, "stage_tape", prepare):
            lab.command("enter", id=rid, paused=True)
            cls.wait(lambda s: s["paused"] and s["frame"] == 5271)

    @classmethod
    def wait(cls, condition, timeout=20):
        until = time.monotonic() + timeout
        while time.monotonic() < until:
            e = cls.lab.snapshot()["engine"]
            if e.get("error"):
                raise AssertionError(e["error"])
            if (e.get("presentation_ready") and not e.get("seeking")
                    and e["ack"] >= cls.lab.engine.seq and condition(e)):
                return e
            time.sleep(.006)
        raise AssertionError(f"Transport timed out on frame {e.get('frame')}, paused={e.get('paused')}")

    def seek(self, frame):
        self.lab.command("seek", frame=frame)
        return self.wait(lambda s: s["paused"] and s["frame"] == frame)

    def play_from(self, frame):
        self.lab.command("resume")
        state = self.wait(lambda s: s["frame"] != frame)
        self.assertGreater(state["frame"], frame)
        self.lab.command("pause")
        self.wait(lambda s: s["paused"])


class NativeTransport(TransportFixture):
    def setUp(self):
        self.lab.command("clip_range", target="game", start=5271, end=5464)

    def test_scrub_in_motion_then_resume_beyond_clip_and_retry(self):
        self.seek(5300)
        self.lab.command("resume")
        self.wait(lambda s: s["frame"] > 5300)
        self.seek(5500)
        self.play_from(5500)
        self.seek(5520)
        self.lab.command("retry")
        self.wait(lambda s: s["frame"] == 5271 and s["paused"])

    def test_trim_behind_cursor_then_advance_or_rewind_beyond_end(self):
        self.seek(5320)
        self.lab.command("clip_range", target="game", start=5300, end=5304)
        self.play_from(5320)
        for action, frame in (("step", 5304), ("backstep", 5306)):
            self.seek(frame)
            self.lab.command(action)
            self.wait(lambda s: s["paused"] and s["frame"] == 5305)
            self.play_from(5305)

    def test_only_steps_issued_after_the_last_scrub_move_the_cursor(self):
        # One poll of the native command stream reproduces tapping frame
        # advance, then dragging the playhead before the taps finish.
        self.lab.engine.command_batch([("step",), ("step",), ("inspectframe", 5590), ("backstep",)])
        self.wait(lambda s: s["paused"] and s["frame"] == 5589, timeout=4)

    def test_regular_clip_loops_but_playing_past_it_stops_at_match_end(self):
        self.seek(5459)
        self.lab.command("resume")
        self.wait(lambda s: 5271 <= s["frame"] < 5350 and not s["paused"])
        self.seek(7895)
        self.lab.command("resume")
        self.wait(lambda s: s["frame"] == 7910 and s["paused"], timeout=5)
        self.lab.command("backstep")
        self.wait(lambda s: s["frame"] == 7909 and s["paused"])

    def test_single_frame_cue_publishes_the_held_frame_then_allows_scrubbing_past_it(self):
        self.lab.command("clip_range", target="game", start=5300, end=5300)
        self.seek(5299)
        self.lab.command("resume")
        self.wait(lambda s: s["frame"] == 5300 and not s["paused"], timeout=3)
        self.seek(5301)
        self.play_from(5301)


class ExtendedTake(TransportFixture):
    short_source = True

    def test_resume_reaches_the_end_of_the_take_past_the_original_replay(self):
        self.lab.command("resume")
        self.wait(lambda s: s["frame"] >= 5290 and s["takeover"] == 0)
        self.lab.command("pause")
        end = self.wait(lambda s: s["paused"])["frame"]
        self.seek(5278)
        self.lab.command("resume")
        result = self.wait(lambda s: s["paused"] and s["frame"] >= 5280)
        self.assertEqual(result["frame"], end)
        self.assertEqual(result["takeover"], -1)
        self.lab.command("retry")
        self.wait(lambda s: s["frame"] < 5280)


class NativeHandoff(TransportFixture):
    live_pad = True
    neutral = [0] * 7

    def send(self, *commands):
        self.lab.engine.command_batch(commands)
        return self.wait(lambda s: s["paused"], timeout=3)

    def step(self, frame):
        self.lab.engine.command("step")
        return self.wait(lambda s: s["paused"] and s["frame"] == frame, timeout=3)

    def pad(self, buttons=0, x=0, y=0, cx=0, cy=0, l=0, r=0):
        # Overwrite in place. While a file is being replaced, Windows can refuse
        # to open it, which the game would see as an unplugged controller.
        with (self.lab.engine.directory / "physical-live.bin").open("r+b") as live:
            live.write(struct.pack("<HbbbbBB", buttons, x, y, cx, cy, l, r))
        # Give the adapter poll a chance to observe a release even when
        # locked input deliberately causes no change to the status file.
        time.sleep(.045)

    def setUp(self):
        self.pad()
        self.send(("cancelrecord",), ("pause",), ("editport", -1), ("arm", 0),
                  ("forceat", 2147483647), ("replayinput", 0, 1), ("replayinput", 1, 1))
        self.send(("retry",), ("pause",))
        self.wait(lambda s: s["paused"] and s["frame"] == 5271 and not s["retry_event"], timeout=3)

    def test_frozen_controller_replaces_the_whole_report_and_owns_the_release(self):
        source = self.seek(5277)["pads"]
        self.assertTrue(any(source[0][1:]))
        self.pad(256)
        state = self.wait(lambda s: s["takeover"] == 0, timeout=2)
        self.assertEqual(state["takeover_frame"], 5277)
        self.assertEqual(state["pads"][:2], [[256, 0, 0, 0, 0, 0, 0], source[1]])
        self.pad()
        self.wait(lambda s: s["pads"][0] == self.neutral, timeout=2)
        next_tick = self.step(5278)
        self.assertEqual(next_tick["pads"][0], self.neutral)
        self.assertEqual(next_tick["takeover_frame"], 5277)

    def test_force_at_is_inclusive_and_respects_lock_return_and_retry(self):
        self.send(("inputfrom", 5277), ("forceat", 5276))
        self.seek(5275)
        self.pad(512)
        self.pad()
        before = self.step(5276)
        self.assertEqual(before["takeover"], -1)
        first = self.step(5277)
        self.assertEqual((first["takeover_frame"], first["pads"][0]), (5277, self.neutral))
        self.send(("replayinput", 0, 1))
        after = self.step(5278)
        self.assertTrue(after["force_suppressed"])
        self.assertEqual(after["takeover"], -1)
        self.assertNotEqual(after["pads"][0], self.neutral)
        self.send(("retry",), ("pause",))
        self.wait(lambda s: s["paused"] and s["frame"] == 5271 and not s["retry_event"], timeout=3)
        restored = self.seek(5285)
        self.assertFalse(restored["force_suppressed"])
        self.assertEqual(restored["takeover"], -1)
        self.assertEqual(self.step(5286)["takeover_frame"], 5286)

    def test_in_motion_live_press_and_release_do_not_restore_the_recording(self):
        self.seek(5276)
        self.send(("inputfrom", 5280))
        self.lab.command("resume")
        self.wait(lambda s: not s["paused"] and s["frame"] >= 5280)
        self.pad(512, 0, 0, -70, 12)
        live = self.wait(lambda s: s["takeover"] == 0, timeout=2)
        self.assertEqual(live["pads"][0], [512, 0, 0, -70, 12, 0, 0])
        self.pad()
        released = self.wait(lambda s: s["frame"] > live["frame"] and s["pads"][0] == self.neutral, timeout=2)
        self.assertEqual(released["takeover_frame"], live["takeover_frame"])
        stopped = self.send(("pause",))
        self.assertEqual(stopped["pads"][0], self.neutral)

    def test_seek_through_force_preserves_source_until_the_first_playing_tick(self):
        source = self.seek(5300)["pads"]
        self.seek(5276)
        self.send(("forceat", 5280))
        restored = self.seek(5300)
        self.assertEqual(restored["takeover"], -1)
        self.assertEqual(restored["pads"], source)
        self.lab.command("resume")
        live = self.wait(lambda s: s["takeover"] == 0, timeout=2)
        self.assertEqual(live["takeover_frame"], 5301)
        self.assertEqual(live["pads"][0], self.neutral)
        self.send(("pause",))

    def test_lock_temporarily_plays_a_muted_selection_on_retry_but_leaves_opponent_muted(self):
        source = self.seek(5277)["pads"][0]
        self.send(("replayinput", 0, 0), ("replayinput", 1, 0), ("inputfrom", 5278))
        self.send(("retry",), ("pause",))
        self.wait(lambda s: s["paused"] and s["frame"] == 5271 and not s["retry_event"], timeout=3)
        for frame in range(5272, 5278):
            locked = self.step(frame)
            self.assertEqual(locked["takeover"], -1)
            self.assertEqual(locked["pads"][1], self.neutral)
        self.assertEqual(locked["pads"][0], source)
        tick = self.step(5278)
        self.assertEqual(tick["takeover_frame"], 5278)
        self.assertEqual(tick["pads"][:2], [self.neutral, self.neutral])
        self.send(("replayinput", 0, 1))
        self.assertNotEqual(self.step(5279)["pads"][0], self.neutral)

    def test_force_replaces_past_and_future_edits_only_for_the_selected_fighter(self):
        self.seek(5279)
        other = [1024, 45, 0, 0, 0, 0, 0]
        self.send(("editinput", 5279, 0, 512, 90, 0, 0, 0, 0, 0),
                  ("editinput", 5279, 1, *other))
        self.seek(5281)
        self.seek(5276)
        self.send(("forceat", 5277))
        for frame in range(5277, 5281):
            current = self.step(frame)
            self.assertEqual(current["pads"][0], self.neutral)
            if frame == 5279:
                self.assertEqual(current["pads"][1], other)
        self.send(("export",))
        path = self.lab.engine.directory
        _, first, _ = PAD_HEADER.unpack_from((path / "attempt.bin").read_bytes())
        processed = (path / "attempt-processed.bin").read_bytes()
        for frame in range(5277, 5281):
            self.assertEqual(struct.unpack_from("<5fI", processed, (frame-first) * 96), (0,) * 6)

    def test_held_stick_and_triggers_take_over_without_transport_buttons(self):
        self.seek(5276)
        self.pad(2, -70, 24, 0, 60, 40, 80)  # D-pad right advances one frame.
        tick = self.wait(lambda s: s["frame"] == 5277 and s["paused"], timeout=2)
        self.assertEqual(tick["pads"][0], [0, -70, 24, 0, 60, 40, 80])
        self.assertEqual(tick["takeover_frame"], 5277)
        self.pad()
        self.wait(lambda s: s["pads"][0] == self.neutral, timeout=2)

    def test_slow_stick_motion_crosses_the_same_deadzone_while_frozen(self):
        self.seek(5277)
        self.pad(x=22)
        self.assertEqual(self.send(("pause",))["takeover"], -1)
        self.pad(x=23)
        self.pad(x=24)
        held = self.send(("pause",))
        self.assertEqual(held["takeover_frame"], 5277)
        self.assertGreaterEqual(held["pads"][0][1], 23)

    def test_locked_input_does_not_become_a_fresh_press_when_stepping_out_of_lock(self):
        self.seek(5276)
        self.send(("inputfrom", 5277))
        self.pad(512)
        self.assertEqual(self.step(5277)["takeover"], -1)
        self.pad()
        self.pad(512)
        self.assertEqual(self.send(("pause",))["takeover_frame"], 5277)

    def test_opponent_editor_holds_replace_replay_buttons_but_do_not_switch_fighters(self):
        self.seek(5276)
        self.send(("editport", 1))
        self.pad(256)
        self.wait(lambda s: s["pads"][1] == [256, 0, 0, 0, 0, 0, 0], timeout=2)
        tick = self.step(5277)
        self.assertEqual(tick["armed_port"], 0)
        self.assertEqual(tick["pads"][1], [256, 0, 0, 0, 0, 0, 0])
        self.assertEqual(tick["takeover"], -1)
        self.pad()
        self.wait(lambda s: s["pads"][1] == self.neutral, timeout=2)

    def test_forced_player_stays_neutral_while_the_controller_edits_the_opponent(self):
        self.seek(5276)
        self.send(("editport", 1), ("forceat", 5277))
        self.pad(256)
        tick = self.step(5277)
        self.assertEqual(tick["takeover_frame"], 5277)
        self.assertEqual(tick["pads"][0], self.neutral)
        self.assertEqual(tick["pads"][1], [256, 0, 0, 0, 0, 0, 0])
        self.pad()
        self.assertEqual(self.step(5278)["pads"][0], self.neutral)

    def test_backstep_before_a_takeover_replays_the_take_until_another_press(self):
        self.seek(5277)
        self.pad(256)
        self.wait(lambda s: s["takeover"] == 0, timeout=2)
        self.assertEqual(self.step(5278)["pads"][0][0], 256)
        self.pad()
        self.wait(lambda s: s["pads"][0] == self.neutral, timeout=2)
        self.send(("backstep",), ("backstep",))
        before = self.wait(lambda s: s["paused"] and s["frame"] == 5276, timeout=2)
        self.assertEqual(before["takeover"], -1)
        after = self.step(5277)
        self.assertEqual(after["pads"][0][0], 256)
        self.assertEqual(after["takeover"], -1)

    def test_recording_an_opponent_loop_skips_force_and_preserves_the_other_fighter(self):
        source = self.seek(5277)["pads"][0]
        self.seek(5276)
        self.send(("forceat", 5277), ("recordport", 1), ("pause",))
        recorded = self.step(5277)
        self.assertEqual(recorded["takeover"], -1)
        self.assertEqual(recorded["pads"][:2], [source, self.neutral])
