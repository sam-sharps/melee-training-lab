"""A saved variation owns its edits. Reopening its parent selects the parent's inputs."""
import os
from pathlib import Path
import shutil
import struct
from tempfile import TemporaryDirectory, mkdtemp
import unittest
from unittest.mock import Mock, patch

from engine_session import Engine, write_json
from fighter_recordings import RecordingTape
from replay_store import scan_library
from session import LabSession
from situation_workspace import PAD_HEADER, STREAMS
from test_replay_store import TEST_CODE, game


class RecordingEngine(Engine):
    """Stand in for the native process and expose the exact source chosen by the desk."""

    def launch(self, key, prepared, slots, setup, human, anchor, end, assist=False):
        self.key = key
        self.directory = Path(mkdtemp(dir=self.data))
        for stream in prepared.glob("*.bin"):
            shutil.copyfile(stream, self.directory / stream.name)
        self.slot_dir = slots
        self.last_status = dict(frame=anchor, paused=True, ready=True, takeover=-1)

    def running(self):
        return self.directory is not None

    def stop(self):
        self.directory = None

    def wait_ack(self, seq, timeout=12):
        return self.poll()


class SavedVariationSourceTests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        replay_dir = root / "games"
        replay_dir.mkdir()
        self.replay = replay_dir / "match.slp"
        game(self.replay)
        self.profile = root / "profile"
        engine = patch("session.Engine", RecordingEngine)
        engine.start()
        self.addCleanup(engine.stop)
        self.lab = LabSession(self.profile, scan=False)
        self.addCleanup(lambda: self.lab.close())
        self.index = scan_library(replay_dir, self.lab.db, TEST_CODE)
        self.lab.accept_scan(self.index)
        self.original = next(row for row in self.lab.bookmarks.values() if row["marker"] == -119)
        self.lab.enter(self.original["id"], paused=True)

    def tape(self):
        return (self.lab.engine.directory / "timeline.bin").read_bytes()

    def restart(self):
        self.lab.close()
        self.lab = LabSession(self.profile, scan=False)
        self.lab.accept_scan(self.index)
        self.lab.enter(self.lab.selected_id, paused=True)

    def edit(self, row, port, button, frame):
        """Provide the native export files for a single changed fighter/frame."""
        self.lab.arrival = None
        self.lab.branch_modified = True
        self.lab.engine.last_status.update(frame=frame, takeover=port, fork_frame=frame, fork_port=port)
        run = self.lab.engine.directory
        count = frame - row["first_frame"] + 1
        for source, export, stride in STREAMS:
            header = PAD_HEADER.size if source == "timeline.bin" else 0
            size = header + count * stride
            data = bytearray(size)
            if (run / source).is_file():
                contents = (run / source).read_bytes()[:size]
                data[:len(contents)] = contents
            if header:
                PAD_HEADER.pack_into(data, 0, b"MLABPAD1", row["first_frame"], count)
                struct.pack_into("<H", data, header + (count - 1) * stride + port * 8, button)
            (run / export).write_bytes(data)

    def save_and_delete_child(self, parent):
        canonical = self.tape()
        original_slp = self.replay.read_bytes()
        port, frame = 2, parent["marker"]
        self.lab.store_settings(parent, {"speed": 50})
        self.edit(parent, port, 0x100, frame)
        child = self.lab.save_version(parent, "Counter")
        child_tape = self.tape()
        self.assertNotEqual(canonical, child_tape)
        self.lab.open_version(parent["id"], practice=True)
        self.assertEqual(canonical, self.tape())
        self.lab.open_version(child, practice=True)
        self.assertEqual(child_tape, self.tape())
        self.assertFalse(self.lab.remove_saved(child, expected_kind="version"))
        self.assertEqual(self.lab.selected_id, parent["id"])
        self.lab.enter(self.lab.selected_id, paused=True)
        self.assertEqual(canonical, self.tape())

        self.restart()
        self.assertEqual(canonical, self.tape())
        self.assertEqual(self.lab.arrival["frame"], frame)
        self.assertEqual(self.lab.settings_for(parent)["speed"], 50)
        saved = self.lab.opening_position(parent)
        self.assertEqual(saved["armed_port"], port)
        self.assertTrue(saved["paused"])
        self.assertFalse(saved.get("branch"))
        self.assertEqual(original_slp, self.replay.read_bytes())

    def test_original_reopens_its_recording_after_saving_and_deleting_its_last_variation(self):
        self.save_and_delete_child(self.original)

    def test_switch_during_clean_scrub_remembers_latest_target_without_exporting_a_partial_tape(self):
        lab = self.lab
        lab.arrival = None
        target = self.original["marker"] + 1
        lab.request_restore("inspectframe", target - 1)
        lab.request_restore("inspectframe", target)
        lab.engine.last_status.update(ack=lab.engine.seq, seeking=True, frame=self.original["first_frame"],
                                      paused=False, armed_port=2, armed_from=-121, frame_transport=True)
        with patch.object(lab.engine, "wait_ack", side_effect=AssertionError("Unexpected export")):
            lab.remember_current_tape()
        saved = lab.opening_position(self.original)
        self.assertEqual(saved["frame"], target)
        self.assertTrue(saved["paused"] and saved["frame_mode"])
        self.assertEqual((saved["armed_port"], saved["armed_from"]), (2, -121))
        self.assertNotIn("branch", saved)
        self.restart()
        self.assertEqual(self.lab.arrival["frame"], target)

    def test_immediate_departure_remembers_a_queued_pause_even_if_the_last_poll_was_playing(self):
        lab = self.lab
        lab.arrival = None
        sequence = lab.engine.command("pause")
        lab.engine.last_status.update(ack=sequence - 1, paused=False)
        settled = dict(lab.engine.last_status, ack=sequence, paused=True, frame=self.original["marker"])
        with patch.object(lab.engine, "poll_ack", return_value=settled), patch.object(
            lab.engine, "wait_ack", return_value=settled
        ):
            lab.remember_current_tape()
        saved = lab.opening_position(self.original)
        self.assertEqual(saved["frame"], settled["frame"])
        self.assertTrue(saved["paused"])

    def test_save_during_rewind_waits_for_the_edit_cursor_before_export(self):
        lab = self.lab
        target = self.original["marker"]
        self.edit(self.original, 2, 0x100, target)
        lab.request_restore("inspectframe", target)
        landed = dict(lab.engine.last_status, ack=lab.engine.seq, seeking=False)
        lab.engine.last_status.update(frame=target - 2, ack=lab.engine.seq - 1)

        def accepted(*args):
            # The engine accepts the request before the seek lands on the next poll.
            lab.engine.last_status = landed
            return dict(landed, frame=target - 1, seeking=True, paused=False)

        with patch.object(lab.engine, "poll_ack", side_effect=accepted) as acknowledge:
            identity = lab.save_version(self.original, "At the chosen frame")
        acknowledge.assert_called_once()
        self.assertEqual(lab.personal[identity]["recorded_end"], target)
        self.assertEqual(lab.opening_position(self.original)["frame"], target)

    def test_changing_corrections_reloads_paused_on_the_same_edit_and_player(self):
        lab = self.lab
        source = self.tape()
        self.edit(self.original, 2, 0x100, self.original["marker"])
        lab.engine.last_status.update(replay_muted=4, frame_mode=True)
        lab.engine.proc = Mock(pid=9)
        lab.edit_settings(dict(resync=False))
        before = lab.status()
        self.assertTrue(before["resync_active"])
        lab.command("reload_corrections", id=self.original["id"], pid=9)
        self.assertFalse(lab.status()["resync_active"])
        self.assertTrue(lab.from_branch)
        self.assertTrue(lab.arrival["paused"])
        self.assertTrue(lab.arrival["frame_mode"])
        self.assertEqual(lab.arrival["frame"], self.original["marker"])
        self.assertEqual(lab.arrival["control"], 2)
        self.assertEqual(lab.arrival["_replay_muted"], 4)
        self.assertNotEqual(source, self.tape())
        self.assertEqual((lab.active[1] / "timeline.bin").read_bytes(), source)
        lab.finish_arrival()
        lab.finish_recorded_retry(dict(retry_event=1, retry_from_draft=True, retry_resume=True, armed_port=2))
        self.assertEqual(self.tape(), source)
        self.assertEqual(lab.arrival["armed_port"], 2)
        self.assertFalse(lab.from_branch)
        self.assertNotIn("branch", lab.workspace.get(self.original, "practice"))

    def test_corrections_cannot_discard_an_edit_if_capture_fails(self):
        lab = self.lab
        self.edit(self.original, 1, 0x100, self.original["marker"])
        directory = lab.engine.directory
        lab.edit_settings(dict(resync=False))
        with patch.object(lab.workspace, "capture", side_effect=OSError("Disk full")):
            with self.assertRaises(OSError):
                lab.command("reload_corrections")
        self.assertEqual(lab.engine.directory, directory)
        self.assertTrue(lab.branch_modified)
        self.assertTrue(lab.last_assist)

    def test_share_from_a_nested_variation_preserves_saved_fighter_inputs_not_live_drafts(self):
        self.lab.engine.proc = Mock(pid=123)
        root = self.original
        self.lab.command("rename_situation", id=root["id"], title="Edgeguard")
        self.lab.command("notes", id=root["id"], text="Watch player two.")
        self.lab.store_settings(root, {"speed": 50})
        self.edit(root, 2, 0x100, root["marker"])
        first = self.lab.save_version(root, "Early recovery")
        self.edit(self.lab.personal[first], 1, 0x200, root["marker"] + 1)
        second = self.lab.save_version(self.lab.personal[first], "Solution")
        self.edit(self.lab.personal[second], 2, 0x400, root["marker"] + 2)
        expected = [v["recordings"] for v in self.lab.recording_matrix(root)["versions"]]
        pool = list(dict.fromkeys(version["2"] for version in expected))
        self.lab.store_settings(root, dict(port=1, opponent_tracks=pool, opponent_start="frame",
                                           opponent_frame=root["marker"], tech_response=4,
                                           input_unlock=root["marker"] - 1, force_at=root["marker"]))
        path = self.profile.parent / "Edgeguard.mtlab"
        self.assertEqual(self.lab.command("export_situation", id=second, path=path)["exported_count"], 3)
        self.replay.unlink()
        recipient = LabSession(self.profile.parent / "friend", scan=False)
        self.addCleanup(recipient.close)
        recipient.command("open_replay", path=path)
        selected = recipient.selection()
        family = recipient.version_family(recipient.all_rows(), selected)
        self.assertEqual([r["title"] for r in family], ["Edgeguard", "Early recovery", "Solution"])
        self.assertEqual(family[0]["notes"], "Watch player two.")
        self.assertEqual(selected["parent_id"], family[1]["id"])
        self.assertEqual(selected["root_id"], family[0]["id"])
        self.assertEqual(recipient.settings_for(family[0])["speed"], 50)
        options = recipient.settings_for(family[0])
        self.assertEqual((options["input_unlock"], options["force_at"]), (root["marker"] - 1, root["marker"]))
        self.assertEqual(options["opponent_tracks"], pool)
        self.assertEqual(options["opponent_start"], "frame")
        self.assertEqual(options["opponent_frame"], root["marker"])
        self.assertEqual(options["tech_response"], 4)
        self.assertEqual([v["recordings"] for v in recipient.recording_matrix(selected)["versions"]], expected)
        self.assertFalse(recipient.remove_saved(selected["id"], expected_kind="version"))
        self.assertEqual(len(recipient.personal), 2)
        self.assertIn(second, self.lab.personal)

    def test_opponent_mix_draws_once_per_unique_track_and_retires_the_old_draft(self):
        lab, row = self.lab, self.original
        canonical = self.tape()
        self.edit(row, 2, 0x100, row["marker"])
        first = lab.save_version(row, "Jump")
        self.edit(lab.personal[first], 1, 0x200, row["marker"] + 1)
        lab.save_version(lab.personal[first], "Cover jump")
        lab.open_version(row["id"], practice=True)
        lab.arrival = None
        versions = lab.recording_matrix(row)["versions"]
        pool = list(dict.fromkeys(v["recordings"]["2"] for v in versions))
        self.assertEqual(len(pool), 2)
        lab.store_settings(row, dict(port=1, opponent_tracks=pool))
        lab.engine.last_status.update(replay_muted=2)
        with patch("session.secrets.choice", side_effect=lambda options: options[-1]) as draw:
            lab.finish_recorded_retry(dict(lab.engine.poll(), retry_event=1, retry_from_draft=True,
                                           retry_resume=False, armed_port=1))
            self.assertEqual(len(draw.call_args.args[0]), 2)
        self.assertEqual(lab.arrival["_replay_muted"], 2)
        self.assertEqual(lab.opponent_track_title, "Jump")
        active = RecordingTape(lab.engine.directory, lab.active[4])
        self.assertEqual(active.tracks[1].identity, versions[0]["recordings"]["1"])
        self.assertEqual(active.tracks[2].identity, pool[1])
        draft = lab.workspace.branch(lab.workspace.get(row, "practice"))
        self.assertTrue(draft.exists())
        with patch("session.secrets.choice", side_effect=lambda options: options[0]):
            lab.finish_recorded_retry(dict(lab.engine.poll(), retry_event=2, retry_from_draft=True,
                                           retry_resume=False, armed_port=1))
        self.assertFalse(draft.exists())
        self.assertEqual(lab.opponent_track_title, "Original")
        self.assertEqual(self.tape(), canonical)
        self.assertEqual(len(lab.personal), 2)

    def test_save_changes_replays_the_result_without_applying_another_response(self):
        lab, row = self.lab, self.original
        self.edit(row, 1, 0x100, row["marker"])
        lab.store_settings(row, dict(opponent_mode="random", di=6, opponent_start="clip"))
        child = lab.save_version(row, "Solution")
        self.assertEqual(lab.settings_for(row)["di"], 6)
        self.assertEqual(lab.settings_for(lab.personal[child])["di"], 0)
        lab.edit_settings(dict(opponent_mode="shield", opponent_start="frame", opponent_frame=row["marker"],
                               tech_response=4, opponent_tracks=["a" * 64]))
        self.edit(lab.personal[child], 2, 0x40, row["marker"] + 1)
        lab.save_version(lab.personal[child], "", replace=True)
        self.restart()
        saved = self.lab.settings_for(self.lab.personal[child])
        self.assertEqual(saved["opponent_tracks"], [])
        self.assertEqual(saved["opponent_mode"], "original")
        self.assertEqual(saved["opponent_start"], "input")
        self.assertEqual(saved["tech_response"], 0)
        self.assertEqual(self.lab.settings_for(row)["di"], 6)

    def test_invalid_portable_opponent_options_are_rejected(self):
        for values in (dict(opponent_tracks=["bad"]), dict(opponent_tracks=["a"*64]*257),
                       dict(opponent_frame=True), dict(opponent_frame=-124), dict(opponent_start="never")):
            with self.subTest(values=values), self.assertRaises(ValueError):
                self.lab.validated_settings(values, portable=True)

    def test_retry_after_restart_uses_the_named_recording_and_retires_its_draft(self):
        row = self.original
        expected = self.tape()
        self.edit(row, 2, 0x200, row["marker"])
        self.restart()
        self.assertNotEqual(self.tape(), expected)
        draft = self.lab.workspace.branch(self.lab.workspace.get(row, "practice"))
        current = self.lab.engine.poll()
        self.lab.finish_recorded_retry(dict(current, retry_event=1, retry_from_draft=True,
                                            retry_resume=False, frame_mode=True, replay_muted=4, armed_port=2))
        self.assertEqual(self.tape(), expected)
        self.assertFalse(draft.exists())
        self.assertFalse(self.lab.from_branch)
        self.assertIsNone(self.lab.restored_fork)
        self.assertTrue(self.lab.arrival["paused"] and self.lab.arrival["frame_mode"])
        self.assertEqual(self.lab.arrival["frame"], self.lab.playback_bounds(row)[0])
        self.assertEqual(self.lab.arrival["_replay_muted"], 4)
        # A new tape (including a hot rebind in the same native process) has
        # its own command directory. Its first event can again be numbered 1.
        self.edit(row, 2, 0x100, row["marker"])
        current = self.lab.engine.poll()
        self.lab.finish_recorded_retry(dict(current, retry_event=1, retry_from_draft=False,
                                            retry_resume=True, frame_mode=False))
        self.assertFalse(self.lab.branch_modified)
        self.assertFalse(self.lab.workspace.get(row, "practice")["paused"])
        self.lab.engine.last_status.update(takeover=-1, fork_port=-1)
        self.restart()
        self.assertEqual(self.tape(), expected)

    def test_immutable_draft_is_reused_until_another_player_changes_it(self):
        parent = self.original
        frame = parent["marker"]
        self.edit(parent, 2, 0x100, frame)
        child = self.lab.save_version(parent, "First option")
        self.lab.enter(parent["id"])
        self.edit(parent, 2, 0x200, frame)
        self.lab.enter(child)
        first_draft = self.lab.workspace.get(parent, "practice")["branch"]
        self.assertNotIn(parent["id"], self.lab.parked)
        self.lab.enter(parent["id"])
        private_engine = self.lab.engine
        original_tape = self.tape()
        self.lab.arrival = None
        self.lab.engine.last_status.update(armed_port=2, armed_from=frame + 1)
        with patch.object(self.lab.workspace, "capture", wraps=self.lab.workspace.capture) as capture:
            self.lab.enter(child)
            self.assertEqual(self.lab.workspace.get(parent, "practice")["branch"], first_draft)
            self.lab.enter(parent["id"])
            self.assertIs(self.lab.engine, private_engine)
            self.assertEqual(self.tape(), original_tape)
            self.assertEqual(self.lab.restored_fork, (frame, 2))
            capture.assert_not_called()
            self.edit(parent, 0, 0x400, frame)
            self.lab.enter(child)
            capture.assert_called_once()
        self.assertNotIn(parent["id"], self.lab.parked)
        self.assertNotEqual(self.lab.workspace.get(parent, "practice")["branch"], first_draft)
        self.lab.enter(parent["id"])
        self.assertIsNot(self.lab.engine, private_engine)
        self.assertNotEqual(self.tape(), original_tape)

    def test_comparison_retains_three_siblings_and_evicts_older_or_unusable_games(self):
        root = self.original["id"]
        cache = {}
        for identity, family, reusable in (("old", root, True), ("a", root, True),
                                           ("fresh-fork", root, False), ("b", root, True),
                                           ("c", root, True), ("unrelated", "other", True)):
            cache[identity] = dict(active=({"root_id": family},), reusable=reusable, engine=Mock())
        self.lab.parked = dict(cache)
        self.lab.trim_parked()
        self.assertEqual(list(self.lab.parked), ["a", "b", "c"])
        for identity, entry in cache.items():
            self.assertEqual(entry["engine"].stop.call_count, int(identity not in self.lab.parked))

    def test_named_parent_reopens_its_own_recording_after_saving_and_deleting_a_response(self):
        self.edit(self.original, 1, 0x200, self.original["marker"])
        identity = self.lab.save_version(self.original, "Jump")
        self.save_and_delete_child(self.lab.personal[identity])

    def test_save_changes_revises_only_the_named_variation_and_reopens_at_the_edited_frame(self):
        frame = self.original["marker"]
        original = self.tape()
        self.edit(self.original, 2, 0x100, frame)
        identity = self.lab.save_version(self.original, "Jump")
        row = self.lab.personal[identity]
        first_take = self.tape()
        # A paired child owns its fighter tracks. A standalone library copy can
        # also reference the exact same asset as the variation being revised.
        paired = self.lab.save_recording_pair(row, {1: self.original["id"], 2: identity}, "Pair")
        self.lab.open_version(paired, practice=True)
        paired_tape = self.tape()
        self.lab.keep("Library copy", "", row)
        copy = next(c for c in self.lab.personal.values() if c["kind"] == "custom")
        self.lab.open_version(identity, practice=True)
        self.lab.store_settings(row, dict(lead_seconds=1/60, end_offset=2/60))
        self.lab.notes[identity] = "Cover the jump"
        self.lab.recording_matrix(row)
        self.edit(row, 2, 0x200, frame + 1)
        self.lab.engine.last_status.update(frame_mode=True, replay_muted=4)
        self.lab.engine.proc = Mock(pid=42)
        params = dict(id=identity, target="game", pid=42, asset=row["asset"])
        self.lab.command("save_changes", **params)
        revised = self.lab.personal[identity]
        self.assertEqual(self.lab.selected_id, identity)
        self.assertEqual(len(self.lab.personal), 3)
        self.assertNotEqual(revised["asset"], row["asset"])
        self.assertEqual(revised["date"], row["date"])
        self.assertEqual(revised["parent_id"], self.original["id"])
        self.assertEqual(self.lab.library_row(revised)["notes"], "Cover the jump")
        self.assertEqual(self.lab.playback_bounds(revised)[::2], (frame - 1, frame + 2))
        self.assertEqual(self.lab.opening_position(revised)["frame"], frame + 1)
        self.assertTrue(self.lab.opening_position(revised)["frame_mode"])
        self.assertEqual(self.lab.arrival["_replay_muted"], 4)
        self.assertNotIn("_replay_muted", self.lab.opening_position(revised))
        self.assertFalse(self.lab.opening_position(revised).get("branch"))
        self.assertFalse(self.lab.from_branch or self.lab.branch_modified)
        self.assertIsNone(self.lab.last_recording_matrix)
        self.assertNotEqual(self.tape(), first_take)
        revised_tape = self.tape()
        with self.assertRaisesRegex(ValueError, "active variation changed"):
            self.lab.command("save_changes", **params)
        self.assertEqual(self.lab.personal[identity]["asset"], revised["asset"])
        self.assertEqual((self.lab.prepare(copy)[0] / "timeline.bin").read_bytes(), first_take)
        self.lab.open_version(paired, practice=True)
        self.assertEqual(self.tape(), paired_tape)
        self.lab.open_version(self.original["id"], practice=True)
        self.assertEqual(self.tape(), original)
        self.lab.open_version(identity, practice=True)
        self.restart()
        self.assertEqual(self.tape(), revised_tape)

    def test_original_cannot_be_replaced_and_failed_in_place_save_preserves_slots_and_asset(self):
        frame = self.original["marker"]
        self.edit(self.original, 1, 0x100, frame)
        with self.assertRaisesRegex(ValueError, "Original"):
            self.lab.save_version(self.original, "", replace=True)
        identity = self.lab.save_version(self.original, "Jump")
        row = self.lab.personal[identity]
        slot = self.lab.slots_dir(row) / "slot1.pad"
        slot.parent.mkdir(exist_ok=True, parents=True)
        slot.write_bytes(b"slot recording")
        self.edit(row, 2, 0x200, frame + 1)

        def fail_catalog(path, value):
            if path.name == "situations.json":
                raise OSError("Catalog unavailable")
            write_json(path, value)

        with patch("session.write_json", side_effect=fail_catalog), self.assertRaisesRegex(OSError, "Catalog unavailable"):
            self.lab.save_version(row, "", replace=True)
        self.assertEqual(self.lab.personal[identity], row)
        self.assertEqual(slot.read_bytes(), b"slot recording")
        self.assertEqual([p.name for p in (self.profile / "authored").iterdir()], [row["asset"]])
        self.lab.save_version(row, "", replace=True)
        self.assertNotEqual(self.lab.personal[identity]["asset"], row["asset"])

    def test_play_past_the_original_end_belongs_to_the_saved_child(self):
        row = self.original
        canonical = self.tape()
        extra_frame = row["last_frame"] + 3
        self.edit(row, 2, 0x100, extra_frame)
        child = self.lab.save_version(row, "Extended attempt")
        self.assertEqual(self.lab.personal[child]["last_frame"], extra_frame)
        self.assertGreater(len(self.tape()), len(canonical))
        self.lab.open_version(row["id"], practice=True)
        self.assertEqual(self.tape(), canonical)
        self.assertEqual(self.lab.arrival["frame"], row["last_frame"])

    def test_a_settled_wrong_frame_stays_hidden_until_the_saved_cursor_arrives(self):
        frame = self.original["marker"]
        self.lab.arrival = dict(frame=frame, paused=True)
        self.lab.engine.proc = Mock(pid=1)
        self.lab.engine.last_status.update(
            frame=self.original["last_frame"], ack=self.lab.presentation_ack,
            paused=True, ready=True, seeking=False,
        )
        state = self.lab.status()
        self.assertFalse(state["presentation_ready"])
        self.assertEqual((self.lab.restore_request["verb"], self.lab.restore_request["frame"]), ("seek", frame))

    def check_failed_save(self, writer, failed_file):
        row = self.original
        canonical = self.tape()
        self.edit(row, 2, 0x100, row["marker"])

        def fail_write(path, value):
            if path.name == failed_file:
                raise OSError("Write failed")
            write_json(path, value)

        with patch(writer, side_effect=fail_write), self.assertRaisesRegex(OSError, "Write failed"):
            self.lab.save_version(row, "Counter")
        self.assertEqual(self.lab.selected_id, row["id"])
        self.assertEqual(self.lab.personal, {})
        self.assertFalse(any((self.profile / "authored").iterdir()))

        other = next(mark for mark in self.lab.bookmarks.values() if mark["id"] != row["id"])
        self.lab.enter(other["id"], paused=True)
        self.assertEqual(canonical, self.tape())
        self.lab.enter(row["id"], paused=True)
        self.assertTrue(self.lab.opening_position(row).get("branch"))
        self.assertNotEqual(canonical, self.tape())
        first = row["first_frame"]
        offset = PAD_HEADER.size + (row["marker"] - first) * 32 + 2 * 8
        self.assertEqual(struct.unpack_from("<H", self.tape(), offset)[0], 0x100)

    def test_failed_catalog_write_keeps_the_draft_resumable(self):
        self.check_failed_save("session.write_json", "situations.json")

    def test_failed_cursor_write_keeps_the_draft_resumable(self):
        self.check_failed_save("situation_workspace.write_json", "positions.json")

    def test_interrupted_cursor_cleanup_can_restart_then_delete_the_child(self):
        row = self.original
        canonical = self.tape()
        self.edit(row, 2, 0x100, row["marker"])
        self.restart()
        draft = self.tape()
        self.assertNotEqual(draft, canonical)
        branch = self.lab.workspace.branch(self.lab.opening_position(row))
        self.edit(row, 2, 0x100, row["marker"])
        writes = []

        def interrupt_after_first_write(path, value):
            if writes:
                raise OSError("Workspace is read-only")
            write_json(path, value)
            writes.append(path)

        with patch("situation_workspace.write_json", side_effect=interrupt_after_first_write):
            child = self.lab.save_version(row, "Counter")
            self.assertEqual(self.tape(), draft)
            self.assertFalse(self.lab.opening_position(row).get("branch"))
            self.restart()
            self.assertEqual(self.lab.selected_id, child)
            self.assertEqual(self.tape(), draft)
            with self.assertRaisesRegex(OSError, "read-only"):
                self.lab.remove_saved(child, expected_kind="version")
            self.assertIn(child, self.lab.personal)
        self.assertFalse(self.lab.remove_saved(child, expected_kind="version"))
        self.restart()
        self.assertEqual(self.lab.selected_id, row["id"])
        self.assertEqual(self.tape(), canonical)
        self.assertEqual(self.lab.arrival["frame"], row["marker"])
        self.assertFalse(branch.exists())

    def test_restart_recovers_the_committed_asset_after_in_place_save_was_interrupted(self):
        frame = self.original["marker"]
        self.edit(self.original, 1, 0x100, frame)
        identity = self.lab.save_version(self.original, "Jump")
        row = self.lab.personal[identity]
        self.edit(row, 2, 0x200, frame + 1)
        self.restart()
        previous_branch = self.lab.workspace.branch(self.lab.opening_position(row))
        self.edit(row, 2, 0x400, frame + 2)
        writes = []

        def interrupt_cleanup(path, value):
            if writes:
                raise OSError("Cleanup interrupted")
            write_json(path, value)
            writes.append(path)

        with patch("situation_workspace.write_json", side_effect=interrupt_cleanup):
            self.lab.save_version(row, "", replace=True)
            saved_tape = self.tape()
            # Open a fresh workspace before an orderly shutdown can finish its journal.
            recovered = type(self.lab.workspace)(self.profile)
        revised = self.lab.personal[identity]
        self.assertEqual(recovered.get(revised, "practice")["frame"], frame + 2)
        self.assertFalse(recovered.get(revised, "practice").get("branch"))
        recovered.finish_publications()
        self.assertFalse(previous_branch.exists())
        self.restart()
        self.assertEqual(self.tape(), saved_tape)

    def legacy_parent_draft(self, copy_function):
        row = self.original
        self.edit(row, 2, 0x100, row["marker"])
        child = self.lab.save_version(row, "Counter")
        capture = self.profile / "authored" / child
        branch = self.lab.workspace.root / "old-attempt"
        shutil.copytree(capture, branch, copy_function=copy_function)
        saved = dict(frame=row["marker"], branch=branch.name, control=2, paused=True)
        self.lab.workspace.update(row, "practice", saved)
        return child, branch

    def test_deleting_a_legacy_child_clears_the_linked_parent_recording(self):
        row = self.original
        canonical = self.tape()
        child, branch = self.legacy_parent_draft(os.link)
        self.assertFalse(self.lab.remove_saved(child, expected_kind="version"))
        self.lab.enter(row["id"], paused=True)
        self.assertEqual(self.tape(), canonical)
        self.assertEqual(self.lab.arrival["frame"], row["marker"])
        self.assertFalse(branch.exists())

    def test_revising_a_legacy_child_repairs_its_unopened_parent_before_retiring_the_old_asset(self):
        original = self.tape()
        child, branch = self.legacy_parent_draft(os.link)
        row = self.lab.personal[child]
        self.edit(row, 1, 0x200, row["marker"] + 1)
        self.lab.save_version(row, "", replace=True)
        self.assertFalse(branch.exists())
        self.assertNotEqual(self.lab.personal[child]["asset"], row["asset"])
        self.lab.open_version(self.original["id"], practice=True)
        self.assertEqual(self.tape(), original)
        self.assertFalse(self.lab.from_branch)

    def test_opening_a_legacy_parent_recovers_it_and_keeps_its_child_playable(self):
        row = self.original
        canonical = self.tape()
        child, branch = self.legacy_parent_draft(os.link)
        saved_inputs = self.tape()
        self.lab.open_version(row["id"], practice=True)
        self.assertEqual(self.tape(), canonical)
        self.assertFalse(branch.exists())
        self.lab.open_version(child, practice=True)
        self.assertEqual(self.tape(), saved_inputs)

    def test_old_independent_draft_matching_child_inputs_still_resumes(self):
        child, branch = self.legacy_parent_draft(shutil.copyfile)
        child_tape = self.tape()
        self.assertFalse(self.lab.remove_saved(child, expected_kind="version"))
        self.lab.enter(self.original["id"], paused=True)
        self.assertEqual(self.tape(), child_tape)
        self.assertEqual(self.lab.workspace.branch(self.lab.opening_position(self.original)), branch)
