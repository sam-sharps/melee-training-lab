"""Library navigation and organization using the desktop app's actual Tk widgets."""

import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

try:
    import _tkinter
    import tkinter as tk
    from tkinter import ttk
    from trainer_ui import ALL_FOLDERS, BookmarkButtonsDialog, TrainerApp
except ModuleNotFoundError as exc:
    if exc.name not in ("_tkinter", "tkinter"):
        raise
    tk = None


@unittest.skipUnless(tk, "Tk unavailable")
class LibraryFilterTests(unittest.TestCase):
    def setUp(self):
        try:
            self.window = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(self.window.destroy)
        self.window.withdraw()
        self.window.attributes("-alpha", 0)
        self.window.geometry("300x530+32+32")
        self.window.deiconify()
        ui = self.ui = object.__new__(TrainerApp)
        ui.root = self.window
        ui.font = ("Segoe UI", 10)
        ui.style()
        ui.folder_id = ALL_FOLDERS
        ui.folder_names = {"folder-a": "Matchups", "folder-b": "Warmups"}
        ui.items = {
            "marth": dict(id="marth", kind="bookmark", title="Corner", folder_id="folder-a"),
            "high": dict(id="high", parent_id="marth", root_id="marth", kind="version",
                         title="Cover high", folder_id="folder-a"),
            "late": dict(id="late", parent_id="high", kind="version", title="Cover high late", folder_id="folder-a"),
            "fox": dict(id="fox", kind="custom", title="At the ledge", folder_id=None),
            "jump": dict(id="jump", parent_id="fox", kind="version", title="Cover high", folder_id=None),
            "single": dict(id="single", kind="custom", title="Cover high", folder_id="folder-a"),
        }
        ui.state = {"selected_id": "late"}
        ui.pending_selection = None
        ui.choose_situation = Mock()
        ui.send = Mock()
        page = ttk.Frame(self.window, padding=(8, 8, 8, 6))
        page.pack(fill="both", expand=True)
        ui.build_library(page)
        ui.update_folder_picker()
        ui.draw_library()
        self.pump()

    def pump(self):
        self.window.update_idletasks()
        for _ in range(100):
            if not self.window.tk.dooneevent(_tkinter.DONT_WAIT):
                break

    def pick_folder(self, identity):
        picker = self.ui.folder_picker
        picker.current(self.ui.folder_ids.index(identity))
        picker.event_generate("<<ComboboxSelected>>")
        self.pump()

    def test_independent_title_and_notes_follow_the_row_during_a_fast_switch(self):
        ui = self.ui
        ui.note_id = ui.note_timer = None
        ui.note_drafts, ui.queued_notes, ui.note_baseline = {}, {}, ""
        ui.build_details(ui.library.master.master)
        ui.display_note("fox", "")
        ui.display_title(ui.items["fox"])
        ui.title_edit.set("Low recovery")
        ui.note_editor.insert("1.0", "Time the reverse up B")
        self.pump()
        ui.display_note("late", "Try again")
        ui.display_title(ui.items["late"])
        self.assertEqual(ui.title_caption.get(), "Variation title")
        self.assertEqual(ui.title_edit.get(), "Cover high late")
        self.assertEqual(ui.note_editor.get("1.0", "end-1c"), "Try again")
        self.assertEqual(ui.send.call_count, 2)
        ui.send.assert_any_call("rename_situation", id="fox", title="Low recovery", inline=True)
        ui.send.assert_any_call("notes", id="fox", text="Time the reverse up B")
        ui.display_note("fox", "")
        ui.display_title(ui.items["fox"])
        self.assertEqual(ui.title_edit.get(), "Low recovery")
        self.assertEqual(ui.note_editor.get("1.0", "end-1c"), "Time the reverse up B")
        ui.title_edit.set("  ")
        ui.commit_title(leaving=True)
        self.assertEqual(ui.title_edit.get(), "Low recovery")
        self.assertEqual(ui.send.call_count, 2)

    def test_notes_are_searchable_without_changing_the_library_heading(self):
        ui = self.ui
        ui.items["fox"]["notes"] = "Test the reverse up B"
        ui.search.set("reverse")
        ui.draw_library()
        self.assertEqual(ui.library.get_children(), ("fox",))
        self.assertEqual(ui.library.set("fox", "situation").splitlines()[0], "At the ledge")

    def pick_type(self, label):
        picker = self.ui.kind_picker
        picker.set(label)
        picker.event_generate("<<ComboboxSelected>>")
        self.pump()

    def test_both_players_fit_the_bold_bookmark_heading(self):
        ui = self.ui
        ui.items = {"match": dict(id="match", kind="bookmark", player="Marth", opponent="Fox",
                                  player_name="WWWWWWWWWWWWWWWWW", opponent_name="MMMMMMMMMMMMMMMM")}
        ui.draw_library()
        names = ui.library.set("match", "situation").splitlines()[0]
        self.assertLessEqual(ui.library_heading_font.measure(names), ui.library_name_width)
        self.assertIn("… vs. M", names)

    def test_wide_names_share_the_row_and_remain_searchable_in_full(self):
        ui = self.ui
        first, second = "WWWWWWWWWWWWWWWW", "競技大会のさいごの相手です"
        ui.items = {"match": dict(id="match", kind="replay", title="Last game", player="Marth", opponent="Fox",
                                  stage="Battlefield", player_name=first, opponent_name=second,
                                  connect_code="TEST#42", opponent_code="FOXY#98")}
        self.window.geometry("260x530+32+32")
        ui.draw_library()
        self.pump()
        label = ui.library.set("match", "situation")
        title, names, matchup = label.splitlines()
        self.assertEqual((title, matchup), ("Last game", "Battlefield · Marth vs. Fox"))
        self.assertIn("…", names)
        left, right = names.split(" vs. ")
        self.assertTrue(left.startswith("W") and right.startswith("競"))
        _, _, width, height = ui.library.bbox("match", "situation")
        self.assertLessEqual(ui.library_font.measure(names), width - 4)
        self.assertGreaterEqual(height, 3 * ui.library_font.metrics("linespace"))
        for query in (second, first, "foxy#98", "test#42"):
            ui.search.set(query)
            self.assertEqual(ui.library.get_children(), ("match",))
        self.window.geometry("700x530+32+32")
        self.pump()
        self.assertEqual(ui.library.set("match", "situation").splitlines()[1], f"{first} vs. {second}")

    def test_all_folders_shows_the_assignment_in_the_row_and_picker(self):
        ui = self.ui
        ui.items["marth"].update(custom_title="Shield breaker at the ledge", player="Marth", opponent="Falco",
                                 player_name="A", opponent_name="B", stage="Battlefield")
        ui.draw_library()
        self.pump()
        ui.update_folder_picker()
        self.assertIn("✓ Matchups", ui.folder_picker["values"])
        self.assertEqual(ui.folder_picker.get(), "All folders")
        title, names, detail = ui.library.set("marth", "situation").splitlines()
        self.assertIn("[Matchups]", title)
        self.assertLessEqual(ui.library_font.measure(title), ui.library_name_width)
        self.assertEqual((names, detail), ("A vs. B", "Battlefield · Marth vs. Falco"))
        self.assertIn("[Matchups]", ui.library.set("single", "situation"))
        self.assertNotIn("Matchups", ui.library.set("fox", "situation"))
        self.pick_folder("folder-a")
        self.assertEqual(ui.folder_picker.get(), "Matchups")
        self.assertNotIn("[Matchups]", ui.library.set("marth", "situation"))
        self.pick_folder(ALL_FOLDERS)
        ui.search.set("matchups")
        self.assertEqual(ui.library.get_children(), ("marth", "high", "late", "single"))
        ui.choose_situation.assert_not_called()

    def test_hidden_family_is_only_listed_in_hidden_and_can_be_restored(self):
        ui = self.ui
        ui.fill_organize_menu()
        ui.organize_menu.invoke("Hide bookmark")
        ui.send.assert_called_once_with("set_bookmark_hidden", id="marth", hidden=True)
        for key in ("marth", "high", "late"):
            ui.items[key]["hidden"] = True
        ui.draw_library()
        self.pump()
        self.assertEqual(ui.library.get_children(), ("fox", "single"))
        self.pick_type("Saved variations")
        self.assertEqual(ui.library.get_children(), ("jump",))
        self.pick_type("Has variations")
        self.assertEqual(ui.library.get_children(), ("fox",))
        ui.search.set("late")
        self.assertFalse(ui.library.get_children())
        self.pick_type("Hidden")
        self.assertEqual(ui.library.get_children(), ("marth",))
        self.assertEqual(ui.library.selection(), ("marth",))
        ui.fill_organize_menu()
        ui.organize_menu.invoke("Restore bookmark")
        ui.send.assert_called_with("set_bookmark_hidden", id="marth", hidden=False)
        ui.choose_situation.assert_not_called()

    def test_bookmark_button_dialog_applies_only_the_chosen_presses(self):
        ui = self.ui
        ui.workspace = ttk.Frame(self.window)
        ui.form = None
        ui.practice = Mock()
        dialog = BookmarkButtonsDialog(ui)
        self.assertEqual(dialog.variables["0"].get(), "D-pad Down")
        second = dialog.body.grid_slaves(row=2, column=1)[0]
        third = dialog.body.grid_slaves(row=3, column=1)[0]
        self.assertTrue(third.instate(["disabled"]))
        second.set("D-pad Left")
        second.event_generate("<<ComboboxSelected>>")
        self.assertFalse(third.instate(["disabled"]))
        dialog.variables["2"].set("B")
        second.set("None")
        second.event_generate("<<ComboboxSelected>>")
        self.assertEqual(dialog.variables["2"].get(), "None")
        self.assertTrue(third.instate(["disabled"]))
        second.set("D-pad Down")
        second.event_generate("<<ComboboxSelected>>")
        dialog.variables["2"].set("D-pad Down")
        actions = dialog.body.grid_slaves(row=dialog.body.grid_size()[1] - 1)[0]
        save = next(b for b in actions.winfo_children() if b.cget("text") == "Save and scan")
        save.invoke()
        ui.send.assert_called_once_with("scan", bookmark_sequence=["Down", "Down", "Down"])

    def test_missing_replay_folder_can_be_relocated_without_losing_its_original_path(self):
        ui = self.ui
        ui.workspace = ttk.Frame(self.window)
        ui.form = None
        ui.practice = Mock()
        with TemporaryDirectory() as folder:
            root = Path(folder)
            main = str(root / "Slippi")
            old = str(root / "Old install" / "Replays")
            moved = str(root / "Melee Unlocked" / "Replays")
            extra = str(root / "Archive")
            for path in (main, moved, extra):
                Path(path).mkdir(parents=True)
            ui.state.update(settings={"replay_dir": main, "replay_dirs": [old], "connect_code": "FOX#1"},
                            scan={"missing_folders": [old], "errors": 1})
            ui.display_scan(ui.state["scan"])
            self.pump()
            self.assertTrue(ui.repair_folders.winfo_ismapped())
            ui.repair_folders.invoke()
            dialog = ui.form
            self.assertEqual(dialog.listbox.curselection(), (1,))
            self.assertIn("Missing", dialog.listbox.get(1))
            self.assertIn(old, dialog.listbox.get(1))
            with patch("trainer_ui.filedialog.askdirectory", side_effect=[extra, moved, main, extra]) as choose:
                dialog.locate.invoke()
                self.assertEqual(choose.call_args.kwargs["initialdir"], str(root))
                dialog.locate.invoke()
                self.assertEqual(dialog.listbox.get(1), moved)
                dialog.add.invoke()
                self.assertIn("already", dialog.error.get())
                dialog.add.invoke()
            self.assertEqual(dialog.listbox.get(0, "end"), (main, moved, extra))
            buttons = dialog.body.grid_slaves(row=dialog.body.grid_size()[1] - 1)[0]
            save = next(w for w in buttons.winfo_children() if w.cget("text") == "Save and scan")
            save.invoke()
            ui.send.assert_called_once_with("scan", replay_dir=main,
                                            replay_dirs=[moved, extra], folder_replacements={old: moved})
            ui.display_scan({"missing_folders": [], "errors": 0})
            self.pump()
            self.assertFalse(ui.repair_folders.winfo_ismapped())

    def test_relocated_bookmark_reopens_its_new_path_after_the_folder_dialog_closes(self):
        old = dict(id="mark", kind="bookmark", title="Marth vs Fox", path="/old/Game.slp")
        moved = dict(old, path="/new/Game.slp")
        desk = Mock(selected=old, opened_id="mark", opened_path=old["path"],
                    transition=None, pending_selection=None, form=Mock(), notice_until=0)
        state = {"situations": [moved], "selected_id": "mark"}
        TrainerApp.display(desk, state)
        desk.choose_situation.assert_not_called()
        desk.form = None
        TrainerApp.display(desk, state)
        desk.choose_situation.assert_called_once_with("mark")
        desk.choose_situation.reset_mock()
        state["engine"] = {"situation_id": "mark", "running": True}
        TrainerApp.display(desk, state)
        self.assertEqual(desk.opened_path, moved["path"])
        desk.choose_situation.assert_not_called()

    def test_removing_a_search_folder_promotes_the_remaining_folder_only_after_save(self):
        ui = self.ui
        ui.workspace = ttk.Frame(self.window)
        ui.form = None
        ui.practice = Mock()
        ui.state.update(settings={"replay_dir": "/old", "replay_dirs": ["/games"]},
                        scan={"missing_folders": ["/old"]})
        ui.source()
        ui.form.remove.invoke()
        ui.form.cancel()
        ui.send.assert_not_called()
        ui.source()
        dialog = ui.form
        self.assertEqual(dialog.listbox.size(), 2)
        with patch("trainer_ui.filedialog.askdirectory", return_value=""):
            dialog.locate.invoke()
        self.assertEqual(dialog.listbox.size(), 2)
        dialog.remove.invoke()
        self.assertEqual(dialog.listbox.get(0, "end"), ("/games",))
        dialog.save_folders({"connect_code": ""})
        ui.send.assert_called_once_with("scan", connect_code="", replay_dir="/games",
                                       replay_dirs=[], folder_replacements={})
        dialog.remove.invoke()
        self.assertTrue(dialog.locate.instate(["disabled"]))
        self.assertTrue(dialog.remove.instate(["disabled"]))

    def test_family_search_and_folder_show_each_matching_parent_once(self):
        ui = self.ui
        self.pick_type("Has variations")
        ui.search.set("cover high")
        self.pump()
        self.assertEqual(ui.library.get_children(), ("marth", "fox"))
        self.assertEqual(ui.count.get(), "2 results")
        self.assertEqual(ui.library.selection(), ("marth",))
        self.pick_folder("folder-a")
        self.assertEqual(ui.library.get_children(), ("marth",))
        self.assertEqual(ui.library.selection(), ("marth",))
        self.pick_type("Saved variations")
        self.assertEqual(ui.library.get_children(), ("high", "late"))
        self.assertEqual(ui.library.selection(), ("late",))
        self.pick_folder(None)
        self.assertEqual(ui.library.get_children(), ("jump",))
        self.assertEqual(ui.library.selection(), ())
        ui.clear_library_filters()
        self.pump()
        self.assertEqual(ui.library.get_children(), ("marth", "fox", "single"))
        self.assertEqual(ui.library.selection(), ("marth",))
        ui.choose_situation.assert_not_called()

    def test_deleting_a_familys_last_variation_removes_the_parent_from_results(self):
        ui = self.ui
        self.pick_type("Has variations")
        del ui.items["jump"]
        ui.draw_library()
        self.pump()
        self.assertEqual(ui.library.get_children(), ("marth",))
        self.assertEqual(ui.library.selection(), ("marth",))
        self.pick_folder(None)
        self.assertEqual(ui.library.get_children(), ())
        self.assertEqual(ui.empty_library_text.get(), "No situations with variations")
        self.assertTrue(ui.empty_search.winfo_ismapped())
        ui.choose_situation.assert_not_called()

    def test_moving_the_active_family_out_of_a_filtered_view_keeps_practice_open(self):
        ui = self.ui
        self.pick_folder("folder-a")
        ui.fill_organize_menu()
        move = ui.organize_menu.move_menu
        self.assertEqual(move.entrycget("Matchups", "state"), "disabled")
        move.invoke("Warmups")
        ui.send.assert_called_once_with("move_situation", id="marth", folder_id="folder-b")
        for key in ("marth", "high", "late"):
            ui.items[key]["folder_id"] = "folder-b"
        ui.draw_library()
        self.pump()
        self.assertEqual(ui.library.get_children(), ("single",))
        self.assertEqual(ui.library.selection(), ())
        self.pick_folder("folder-b")
        self.assertEqual(ui.library.selection(), ("marth",))
        self.assertEqual(ui.state["selected_id"], "late")
        ui.choose_situation.assert_not_called()

    def test_empty_folder_actions_and_picker_follow_its_stable_identity(self):
        ui = self.ui
        self.pick_folder("folder-b")
        self.assertEqual(ui.empty_library_text.get(), "No situations in this folder")
        self.assertTrue(ui.empty_search.winfo_ismapped())
        ui.fill_organize_menu()
        menu = ui.organize_menu
        self.assertEqual([menu.entrycget(i, "label") for i in range(menu.index("end") + 1)],
                         ["New folder…", "Rename folder…", "Delete folder…"])
        with patch("trainer_ui.LibraryNameDialog") as dialog:
            dialog.return_value.result = ("Shield pressure", False)
            menu.invoke("New folder…")
            ui.send.assert_called_once_with("create_folder", name="Shield pressure", situation_id=None)
            dialog.return_value.result = ("Dash dance", False)
            menu.invoke("Rename folder…")
            ui.send.assert_called_with("rename_folder", id="folder-b", name="Dash dance")
        ui.folder_names["folder-b"] = "Dash dance"
        ui.update_folder_picker()
        self.assertEqual(ui.folder_id, "folder-b")
        self.assertEqual(ui.folder_picker.get(), "Dash dance")
        with patch("trainer_ui.messagebox.askyesno", return_value=True):
            menu.invoke("Delete folder…")
        ui.send.assert_called_with("delete_folder", id="folder-b")
        del ui.folder_names["folder-b"]
        ui.update_folder_picker()
        ui.draw_library()
        self.pump()
        self.assertEqual(ui.folder_id, ALL_FOLDERS)
        self.assertEqual(ui.folder_picker.get(), "All folders")
        self.assertEqual(ui.library.selection(), ("marth",))
        ui.choose_situation.assert_not_called()

    def test_mouse_and_keyboard_rename_target_the_visible_row(self):
        ui = self.ui
        tree = ui.library
        x, y, width, height = tree.bbox("fox", "situation")
        with patch("tkinter.Menu.tk_popup") as popup, patch("trainer_ui.LibraryNameDialog") as dialog:
            dialog.return_value.result = ("New name", False)
            tree.event_generate("<Button-3>", x=x + width // 2, y=y + height // 2)
            popup.assert_called_once()
            ui.library_popup.invoke("Rename situation…")
            ui.send.assert_called_once_with("rename_situation", id="fox", title="New name")
            self.assertEqual(tree.selection(), ("marth",))
            tree.focus_force()
            self.pump()
            if self.window.tk.call("tk", "windowingsystem") == "aqua":
                # Aqua maps synthesized function keys to an unknown keysym.
                self.assertTrue(tree.bind("<Shift-F10>"))
                event = tk.Event()
                event.type = tk.EventType.KeyPress
                ui.library_context(event)
            else:
                tree.event_generate("<Shift-F10>")
            self.assertEqual(popup.call_count, 2)
            ui.library_popup.invoke("Rename situation…")
            ui.send.assert_called_with("rename_situation", id="marth", title="New name")
            self.pick_type("Saved variations")
            tree.focus_force()
            self.pump()
            if self.window.tk.call("tk", "windowingsystem") == "aqua":
                self.assertTrue(tree.bind("<F2>"))
                ui.rename_library_row()
            else:
                tree.event_generate("<F2>")
            ui.send.assert_called_with("rename_situation", id="late", title="New name")
        ui.choose_situation.assert_not_called()
