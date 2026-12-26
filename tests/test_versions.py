import os
import struct
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch
from engine_session import read_json, write_json
import unittest

from session import LabSession
from situation_workspace import PAD_HEADER, STREAMS, SituationWorkspace


class ForkTests(unittest.TestCase):
    def test_parked_draft_survives_locating_its_replay_folder(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            old = root / "old.slp"
            old.write_bytes(b"match")
            row = dict(id="throw", path=str(old))
            stamp = old.stat().st_mtime_ns
            workspace = SituationWorkspace(root)
            workspace.update(row, "practice", {"frame": 101, "branch": "attempt"})
            new = old.rename(root / "moved.slp")
            workspace.update(row, "preview", {"frame": 93})
            self.assertEqual(workspace.entries["throw"]["source"], [str(old), 5, stamp])
            # Copying between drives can change timestamps on the same verified replay.
            os.utime(new, ns=(stamp, stamp + 10_000_000_000))
            moved = dict(row, path=str(new), original_path=str(old), original_mtime_ns=stamp,
                         indexed_mtime_ns=new.stat().st_mtime_ns)
            first_park = dict(row, id="second bookmark")
            workspace.update(first_park, "practice", {"frame": 201})
            reopened = SituationWorkspace(root)
            self.assertEqual(reopened.get(moved, "practice"), {"frame": 101, "branch": "attempt"})
            self.assertEqual(reopened.get(moved, "preview"), {"frame": 93})
            relocated_park = dict(moved, id=first_park["id"])
            self.assertEqual(reopened.get(relocated_park, "practice"), {"frame": 201})
            reopened.update(relocated_park, "preview", {"frame": 230})
            self.assertEqual(reopened.entries[first_park["id"]]["source"], [str(old), 5, stamp])
            os.utime(new, ns=(stamp, stamp + 20_000_000_000))
            self.assertEqual(reopened.get(moved, "practice"), {})

    def test_opening_prefers_saved_attempt_then_last_loaded_legacy_cursor(self):
        with TemporaryDirectory() as tmp:
            lab = LabSession(Path(tmp), scan=False)
            self.addCleanup(lab.close)
            row = dict(lab.make_row("from-viewer", "", "Marth", "Falco", "Dream Land", ""),
                       asset="match", first_frame=-123, last_frame=1200, marker=900)
            lab.workspace.update(row, "preview", {"frame": 730, "loaded": False})
            self.assertEqual(lab.opening_position(row), {})
            lab.workspace.update(row, "preview", {"frame": 730, "playing": True, "loaded": True})
            self.assertEqual(lab.opening_position(row), {"frame": 730, "paused": True})
            attempt = {"frame": 755, "branch": "first-take", "armed_port": 1}
            lab.workspace.update(row, "practice", attempt)
            self.assertEqual(lab.opening_position(row), attempt)

    def test_rename_updates_only_named_variation_and_survives_restart(self):
        with TemporaryDirectory() as tmp:
            lab = LabSession(Path(tmp), scan=False)
            self.addCleanup(lab.close)
            original = lab.make_row("original", "Match", "Fox", "Marth", "Battlefield", "")
            child = dict(original, id="child", kind="version", root_id="original",
                         parent_id="original", asset="captured-inputs", title="Jump")
            response = dict(child, id="response", title="Counter", parent_id="child", asset="counter-inputs")
            lab.personal.update({r["id"]: r for r in (original, child, response)})
            lab.store_rows()
            lab.selected_id = "child"
            lab.active = (dict(child, notes="visible notes"), None, None, 3, {})
            with self.assertRaises(ValueError):
                lab.command("rename_version", id="original", title="Accident")
            with self.assertRaises(ValueError):
                lab.command("rename_version", id="response", title="Stale")
            with self.assertRaises(ValueError):
                lab.command("rename_version", id="child", title="  ")
            with patch("session.write_json", side_effect=OSError("disk error")), self.assertRaises(OSError):
                lab.command("rename_version", id="child", title="Not saved")
            self.assertEqual(lab.personal["child"]["title"], "Jump")
            updated = lab.command("rename_version", id="child", title="  Short hop → bair  ")
            self.assertEqual(updated["selected_id"], "child")
            self.assertEqual(lab.active[0], dict(child, title="Short hop → bair", notes="visible notes"))
            reopened = LabSession(Path(tmp), scan=False)
            self.addCleanup(reopened.close)
            self.assertEqual(reopened.personal["child"], dict(child, title="Short hop → bair"))
            self.assertEqual(reopened.personal["response"], response)

    def test_fidelity_reader_of_saved_variation_owns_an_independent_reference(self):
        with TemporaryDirectory() as tmp:
            data = Path(tmp)
            lab = LabSession(data, scan=False)
            self.addCleanup(lab.close)
            run = data / "practice"
            run.mkdir()
            lab.engine.directory = run
            identity = "a" * 32
            authored = data / "authored" / identity
            authored.mkdir(parents=True)
            source = authored / "reference.csv"
            source.write_bytes(b"frame,port\n0,1\n")
            root = next(iter(lab.builtins.values()))
            row = dict(root, id=identity, asset=identity, kind="version", parent_id=root["id"], root_id=root["id"])
            lab.personal[identity] = row
            reference = lab.init_run(row, authored, None, None)
            self.assertFalse(reference.samefile(source))
            with reference.open("rb") as worker:
                warning = lab.remove_saved(identity)
                self.assertFalse(warning)
                self.assertFalse(authored.exists())
                self.assertEqual(worker.read(), b"frame,port\n0,1\n")

    def test_directory_cleanup_retries_only_windows_sharing_violations(self):
        path = Path("authored") / ("a" * 32)
        locked = PermissionError("File is in use")
        locked.winerror = 32
        with patch("session.shutil.rmtree", side_effect=[locked, None]) as remove:
            LabSession.remove_recording_directory(path)
            self.assertEqual([call.args for call in remove.call_args_list], [(path,), (path,)])
        with patch("session.shutil.rmtree", side_effect=PermissionError("Access denied")) as remove:
            with self.assertRaises(PermissionError):
                LabSession.remove_recording_directory(path)
            remove.assert_called_once_with(path)

    def test_cleanup_error_keeps_committed_selection_and_children(self):
        with TemporaryDirectory() as tmp:
            lab = LabSession(Path(tmp), scan=False)
            self.addCleanup(lab.close)
            root = next(iter(lab.builtins.values()))
            removed = dict(root, id="choice", kind="version", parent_id=root["id"], root_id=root["id"])
            child = dict(removed, id="counter", parent_id=removed["id"])
            lab.personal = {row["id"]: row for row in (removed, child)}
            lab.selected_id = removed["id"]
            lab.active = (removed, None, None, None, {})
            old = lab.engine = Mock()
            old.stop.side_effect = ValueError("The last recording could not be flushed.")
            old.running.return_value = False
            lab.workspace.discard = Mock(side_effect=OSError("Disk unavailable"))
            state = lab.command("delete", id=removed["id"], expected_kind="version")
            self.assertIn("saved position", state["delete_warning"])
            self.assertIn("old game", state["delete_warning"])
            self.assertEqual(state["selected_id"], root["id"])
            self.assertFalse(state["engine"]["running"])
            self.assertEqual(lab.personal[child["id"]]["parent_id"], root["id"])
            self.assertNotIn(removed["id"], read_json(Path(tmp) / "situations.json", {}))
            self.assertEqual(read_json(Path(tmp) / "preferences.json", {})["selected_id"], root["id"])

    def test_deleting_selected_variation_reparents_and_preserves_other_recordings(self):
        with TemporaryDirectory() as tmp:
            data = Path(tmp)
            lab = LabSession(data, scan=False)
            self.addCleanup(lab.close)
            replay = data / "match.slp"
            replay.write_bytes(b"replay")
            root = dict(lab.make_row("bookmark", "Match", "Marth", "Fox", "Battlefield", ""),
                        kind="bookmark", path=str(replay))
            lab.bookmarks[root["id"]] = root
            branch_id = "a" * 32
            child_id = "b" * 32
            branch = dict(root, id=branch_id, asset=branch_id, kind="version",
                          title="Jump", root_id=root["id"], parent_id=root["id"])
            branch.pop("path")
            child = dict(branch, id=child_id, asset=child_id, title="Counter", parent_id=branch_id)
            copy = dict(branch, id="standalone", kind="custom")
            copy.pop("parent_id")
            copy.pop("root_id")
            lab.personal.update({r["id"]: r for r in (branch, child, copy)})
            for row in (branch, child):
                asset = data / "authored" / row["asset"]
                asset.mkdir(parents=True)
                (asset / "timeline.bin").write_bytes(row["title"].encode())
                slots = lab.slots_dir(row)
                slots.mkdir(parents=True)
                (slots / "slot1.pad").write_bytes(b"slot")
                lab.workspace.update(row, "preview", {"frame": 210})
            lab.selected_id = branch_id
            lab.notes.update({branch_id: "discard", child_id: "keep"})
            lab.prefs["weights"] = {branch_id: {"1": 25}, child_id: {"1": 50}}
            with self.assertRaises(ValueError):
                lab.command("delete", id=root["id"], expected_kind="version")
            with self.assertRaises(ValueError):
                lab.command("delete", id=child_id, expected_kind="version")
            result = lab.command("delete", id=branch_id, expected_kind="version")
            self.assertEqual(result["selected_id"], root["id"])
            self.assertEqual([(r["id"], r["depth"]) for r in result["versions"]], [(root["id"], 0), (child_id, 1)])
            self.assertEqual(read_json(data / "situations.json", {})[child_id]["parent_id"], root["id"])
            self.assertEqual((data / "authored" / child_id / "timeline.bin").read_bytes(), b"Counter")
            self.assertEqual((data / "authored" / branch_id / "timeline.bin").read_bytes(), b"Jump")
            self.assertEqual(replay.read_bytes(), b"replay")
            self.assertFalse(lab.slots_dir(branch).exists())
            self.assertEqual((lab.slots_dir(child) / "slot1.pad").read_bytes(), b"slot")
            self.assertNotIn(branch_id, lab.workspace.entries)
            self.assertEqual(lab.workspace.get(child, "preview"), {"frame": 210})
            self.assertEqual(lab.notes, {child_id: "keep"})
            self.assertEqual(lab.prefs["weights"], {child_id: {"1": 50}})

    def test_first_practice_uses_preview_cue_for_start_and_retry(self):
        with TemporaryDirectory() as tmp:
            data = Path(tmp)
            write_json(
                data / "preferences.json",
                {"settings": {"lead_seconds": 12, "replay_dir": str(data / "missing")}},
            )
            lab = LabSession(data)
            try:
                row = lab.make_row(
                    "old-bookmark",
                    "Marth vs. Falco",
                    "Marth",
                    "Falco",
                    "Battlefield",
                    "",
                )
                row.update(marker=800, path=str(data / "legacy.slp"), last_frame=1500)
                lab.bookmarks[row["id"]] = row
                lab.prepare = Mock(
                    return_value=(
                        data,
                        {"players": [{"port": 0}, {"port": 1}], "first_frame": -123},
                    )
                )
                lab.engine = Mock()
                lab.engine.running.return_value = False
                lab.enter(row["id"])
                self.assertEqual(lab.engine.launch.call_args.args[5], 440)
                self.assertTrue(lab.engine.launch.call_args.args[3]["hold_arrival"])
                self.assertEqual(lab.arrival["frame"], 440)
                commands = [command for batch in lab.engine.command_batch.call_args_list
                            for command in batch.args[0]]
                self.assertEqual(commands[:2], [("preload", -123, 980), ("cue", 440)])
                self.assertIn(("anchor", 440), commands)
                self.assertEqual(lab.preview_range(row), (-123, 440, 980))
            finally:
                lab.close()

    def test_complete_parent_suffix_survives_nested_captures(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, a, b, run = (root / n for n in ("original", "a", "b", "live"))
            source.mkdir()
            run.mkdir()
            for key, _, stride in STREAMS:
                head = (
                    PAD_HEADER.pack(b"MLABPAD1", -2, 9)
                    if key == "timeline.bin"
                    else b""
                )
                (source / key).write_bytes(head + b"R" * (9 * stride))
            # Missing per-frame RNG in an older source still permits replaying the recorded fork.
            (source / "seeds.bin").unlink()

            def record(count, value, stage_through):
                for _, key, stride in STREAMS:
                    head = (
                        PAD_HEADER.pack(b"MLABPAD1", -2, count)
                        if key == "attempt.bin"
                        else b""
                    )
                    (run / key).write_bytes(head + value * (count * stride))
                (run / "attempt-limits.bin").write_bytes(
                    struct.pack("<ii", count - 3, stage_through)
                )

            record(6, b"A", 0)
            self.assertEqual(
                SituationWorkspace.capture_into(a, run, source, 3), (-2, 6)
            )
            self.assertEqual((a / "seeds.bin").read_bytes(), b"A" * 24 + bytes(12))
            record(3, b"B", -1)
            SituationWorkspace.capture_into(b, run, a, 0)
            for key, _, stride in STREAMS:
                if key == "seeds.bin":
                    continue
                head = 16 if key == "timeline.bin" else 0
                self.assertEqual(
                    (b / key).read_bytes()[head:],
                    b"B" * (3 * stride) + b"A" * (3 * stride) + b"R" * (3 * stride),
                )
            self.assertEqual((b / "limits.bin").read_bytes(), struct.pack("<ii", 0, -1))
            (run / "attempt.bin").write_bytes(b"bad")
            with self.assertRaises((ValueError, struct.error)):
                SituationWorkspace.capture_into(root / "broken", run, a, 0)
            self.assertFalse((root / "broken").exists())

    def test_copy_is_a_new_root_and_deleting_parent_preserves_version(self):
        with TemporaryDirectory() as tmp:
            lab = LabSession(Path(tmp), scan=False)
            try:
                lab.command(
                    "new",
                    title="Setup",
                    player="Marth",
                    opponent="Falco",
                    stage="Battlefield",
                    notes="",
                )
                parent = lab.selection()
                child = dict(
                    parent,
                    id="recorded",
                    kind="version",
                    title="Jump",
                    parent_id=parent["id"],
                    root_id=parent["id"],
                    fork_frame=33,
                    fork_port=0,
                    recorded_end=40,
                )
                lab.personal[child["id"]] = child
                copy = lab.keep("Standalone", "", child)
                new_root = lab.all_rows()[copy]
                self.assertTrue(
                    {"parent_id", "root_id", "fork_frame", "recorded_end"}.isdisjoint(
                        new_root
                    )
                )
                self.assertEqual(
                    [r["id"] for r in lab.version_family(lab.all_rows(), new_root)],
                    [copy],
                )
                lab.command("delete", id=parent["id"])
                self.assertEqual(
                    [r["id"] for r in lab.version_family(lab.all_rows(), child)],
                    ["recorded"],
                )
            finally:
                lab.close()

    def test_saved_descendants_remain_discoverable_without_source_file(self):
        rows = {
            "a": {
                "id": "a",
                "title": "One",
                "parent_id": "missing",
                "root_id": "missing",
            },
            "b": {"id": "b", "title": "Two", "parent_id": "a", "root_id": "missing"},
            "unrelated": {"id": "unrelated", "title": "Other"},
        }
        self.assertEqual(
            [
                (row["id"], row["depth"])
                for row in LabSession.version_family(rows, rows["b"])
            ],
            [("a", 0), ("b", 1)],
        )


class VariationPickerTests(unittest.TestCase):
    def test_editing_and_discarding_preserve_header_and_viewport_bounds(self):
        try:
            import tkinter as tk
            from trainer_ui import TrainerApp
            window = tk.Tk()
        except (ImportError, RuntimeError) as exc:
            self.skipTest(str(exc))
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(window.destroy)
        window.attributes("-alpha", 0)
        with TemporaryDirectory() as tmp:
            lab = LabSession(Path(tmp), scan=False)
            self.addCleanup(lab.close)
            with patch("trainer_ui.SessionWorker.start"):
                ui = TrainerApp(window, lab)
            window.after_cancel(ui.tick_job)
            original = dict(lab.make_row("original", "Marth vs. Falco", "Marth", "Falco", "Battlefield", ""),
                            kind="bookmark", path=str(Path(tmp) / "original.slp"))
            saved = dict(original, id="child", kind="version", parent_id="original", root_id="original", title="Jump")
            for row in (original, saved):
                lab.personal[row["id"]] = row
                lab.selected_id = row["id"]
                state = lab.snapshot()
                engine = dict(situation_id=row["id"], situation=row, running=True, paused=True, frame=0)
                for width in (900, 1120, 1520):
                    with self.subTest(row=row["id"], width=width):
                        window.geometry(f"{width}x740+15000+15000")
                        baseline = None
                        for dirty in (False, True, False):
                            ui.display(dict(state, engine=dict(engine, modified_attempt=dirty)))
                            # On Windows the native map/resize notifications
                            # arrive on the event queue after idle layout.
                            if window.tk.call("tk", "windowingsystem") == "win32":
                                window.update()
                            else:
                                window.update_idletasks()
                            self.assertTrue(ui.practice.winfo_ismapped())
                            self.assertEqual(bool(ui.version_box.winfo_ismapped()), dirty or row is saved)
                            bounds = [(w.winfo_rootx(), w.winfo_rooty(), w.winfo_width(), w.winfo_height())
                                      for w in (ui.match_heading, ui.version_bar, ui.recordings_button, ui.player.canvas)]
                            if baseline is None:
                                baseline = bounds
                            else:
                                self.assertEqual(bounds, baseline)

    def test_stale_deletion_result_preserves_the_newer_practice_switch(self):
        import queue
        try:
            from trainer_ui import TrainerApp
        except ImportError as exc:
            self.skipTest(str(exc))
        desk = Mock()
        desk.closing = False
        desk.mode, desk.pending, desk.pending_selection = "practice", 1, "next"
        desk.transition = ("switch", "next")
        desk.waiting_for_preview = desk.form = None
        desk.state = {"engine": {"ready": True}}
        desk.next_full_poll = 0
        desk.mask_action.return_value = False
        desk.worker.results = queue.Queue()
        desk.worker.results.put(("delete", {"id": "removed", "expected_kind": "version"},
                                 {"selected_id": "parent", "engine": {"running": False}}, None))
        TrainerApp.service_events(desk)
        desk.show_preview.assert_not_called()
        desk.display.assert_not_called()
        self.assertEqual(desk.transition, ("switch", "next"))

    def test_delete_is_contextual_and_cancel_does_not_submit(self):
        from types import MethodType, SimpleNamespace

        try:
            import tkinter as tk
            from tkinter import ttk
            from trainer_ui import TrainerApp
            window = tk.Tk()
        except (ImportError, RuntimeError) as exc:
            self.skipTest(str(exc))
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(window.destroy)
        window.withdraw()
        root = dict(id="original", kind="bookmark", title="Marth vs. Fox", root_id="original", depth=0)
        branch = dict(id="child", kind="version", title="Jump", root_id="original", depth=1)
        ui = SimpleNamespace(
            workspace=ttk.Frame(window), form=None, closing=False, selected=root, practice=Mock(),
            transition=None, pending_selection=None, items={r["id"]: r for r in (root, branch)}, state={},
            player=Mock(), input_overlay=Mock(port=None), send=Mock(), flush_notes=Mock(),
            version_bar=ttk.Frame(window), rename_id=None, rename_editor=None,
        )
        ui.version_label = ttk.Label(ui.version_bar, text="Variation")
        ui.version_box = ttk.Combobox(ui.version_bar)
        ui.recordings_button = ttk.Button(ui.version_bar)
        ui.recordings_button.grid(row=0, column=2)
        ui.match_heading = window
        ui.header = ttk.Frame(window)
        ui.fit_version_bar = MethodType(TrainerApp.fit_version_bar, ui)
        ui.close_rename = MethodType(TrainerApp.close_rename, ui)
        ui.rename_variation_btn = ttk.Button(ui.version_bar, command=lambda: TrainerApp.rename_variation(ui))
        ui.delete_variation_btn = ttk.Button(ui.version_bar, command=lambda: TrainerApp.delete(ui))
        ui.confirm = MethodType(TrainerApp.confirm, ui)

        def choose(row):
            ui.selected = row
            TrainerApp.display_versions(ui, [root, branch], row["id"])

        TrainerApp.display_versions(ui, [root], root["id"])
        self.assertEqual(ui.version_bar.winfo_manager(), "grid")
        self.assertEqual(ui.recordings_button.winfo_manager(), "grid")
        self.assertFalse(ui.version_box.winfo_manager())
        ui.state = dict(engine=dict(situation_id="original", modified_attempt=True))
        TrainerApp.display_versions(ui, [root], root["id"])
        self.assertEqual(ui.version_label.cget("text"), "Unsaved variation · From")
        self.assertEqual(ui.version_box.get(), "Original")
        self.assertEqual(ui.version_box.winfo_manager(), "grid")
        ui.state = dict(engine=dict(situation_id="child", modified_attempt=True))
        choose(branch)
        self.assertEqual(ui.version_label.cget("text"), "Unsaved changes · In")
        self.assertEqual(ui.version_box.get(), "Jump")
        ui.state = {}
        choose(root)
        self.assertEqual(ui.version_label.cget("text"), "Variation")
        self.assertEqual(ui.version_box.winfo_manager(), "grid")
        self.assertEqual(tuple(ui.version_box["values"]), ("Original", "Jump"))
        self.assertFalse(ui.delete_variation_btn.winfo_manager())
        self.assertFalse(ui.rename_variation_btn.winfo_manager())
        choose(branch)
        self.assertEqual(ui.delete_variation_btn.winfo_manager(), "grid")
        ui.rename_variation_btn.invoke()
        edit, save, cancel = ui.rename_editor.winfo_children()[1:]
        self.assertEqual(edit.get(), "Jump")
        cancel.invoke()
        ui.send.assert_not_called()
        ui.rename_variation_btn.invoke()
        edit, save, cancel = ui.rename_editor.winfo_children()[1:]
        edit.delete(0, "end")
        edit.insert(0, "New name")
        save.invoke()
        ui.send.assert_called_once_with("rename_version", id="child", title="New name")
        ui.send.reset_mock()
        ui.delete_variation_btn.invoke()
        ui.form.cancel()
        ui.send.assert_not_called()
        self.assertIsNone(ui.form)

        ui.delete_variation_btn.invoke()
        buttons = [w for parent in ui.form.body.winfo_children() for w in parent.winfo_children()]
        next(b for b in buttons if b.cget("text") == "Delete variation").invoke()
        ui.send.assert_called_once_with("delete", id="child", expected_kind="version")
        self.assertIsNone(ui.form)
