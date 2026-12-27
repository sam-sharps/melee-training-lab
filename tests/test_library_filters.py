"""Library navigation and organization using the desktop app's actual Tk widgets."""

from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

from desk import DeskTestCase, tk
from library_panel import ALL_FOLDERS
from trainer_ui import TrainerApp


class LibraryFilterTests(DeskTestCase):
    SIZE = "830x760"

    def setUp(self):
        super().setUp()
        self.folders = {"folder-a": "Matchups", "folder-b": "Warmups"}
        self.rows = {
            "marth": dict(id="marth", kind="bookmark", title="Corner", folder_id="folder-a"),
            "high": dict(id="high", parent_id="marth", root_id="marth", kind="version",
                         title="Cover high", folder_id="folder-a"),
            "late": dict(id="late", parent_id="high", kind="version", title="Cover high late", folder_id="folder-a"),
            "fox": dict(id="fox", kind="custom", title="At the ledge", folder_id=None),
            "jump": dict(id="jump", parent_id="fox", kind="version", title="Cover high", folder_id=None),
            "single": dict(id="single", kind="custom", title="Cover high", folder_id="folder-a"),
        }
        self.app.state = {"selected_id": "late"}
        self.app.choose_situation = Mock()
        self.library = self.app.library
        self.show()

    def show(self, scan=None):
        """Draw a new snapshot of the library."""
        self.app.items = self.rows
        self.library.display(dict(self.rows), dict(self.folders), scan or {})
        self.pump()

    def listed(self):
        return self.library.rows.get_children()

    def label(self, identity):
        return self.library.rows.set(identity, "situation")

    def organize(self, label):
        """Choose from the Organize menu, then return any form it opened."""
        self.library.fill_menu(self.library.organize_menu, self.library.picked())
        self.library.organize_menu.invoke(label)
        return self.app.form

    def pick_folder(self, identity):
        picker = self.library.folder_picker
        picker.current(self.library.folder_ids.index(identity))
        picker.event_generate("<<ComboboxSelected>>")
        self.pump()

    def pick_type(self, label):
        self.library.kind_picker.set(label)
        self.library.kind_picker.event_generate("<<ComboboxSelected>>")
        self.pump()

    def test_titled_situations_stand_out_and_can_be_filtered(self):
        self.rows["fox"].update(title="", player="Fox", opponent="Marth")
        self.rows["drill"] = dict(id="drill", kind="drill", title="Waveshine", folder_id=None)
        self.show()
        rows = self.library.rows
        fonts = {rows.itemcget(item, "text"): rows.itemcget(item, "font") for item in rows.find_withtag("heading")}
        self.assertEqual(fonts["Corner"], str(rows.heading_font))
        self.assertEqual(fonts["Fox vs. Marth"], str(rows.font))
        self.pick_type("Titled")
        self.assertEqual(self.listed(), ("marth", "single"))
        self.library.search.set("late")
        self.assertEqual(self.listed(), ("marth",))
        self.library.search.set("")
        self.pick_type("Untitled")
        self.assertEqual(self.listed(), ("fox",))
        self.rows["fox"]["title"] = "At the ledge"
        self.show()
        self.assertEqual(self.library.empty_text.get(), "No untitled situations")

    def test_an_untitled_situation_starts_empty_and_a_title_can_be_cleared(self):
        details, title = self.app.details, self.app.details.title
        fox = dict(self.rows["fox"], title="", player="Fox", opponent="Marth")
        details.display(fox, "")
        self.assertEqual((title.text(), str(title.widget["state"])), ("", "normal"))
        self.library.rename(fox)
        self.assertEqual(self.app.form.variables["name"].get(), "")
        self.app.form.cancel()
        details.display(self.rows["marth"], "")
        title.value.set("")
        title.save(leaving=True)
        self.assertEqual(self.sent(), [("rename_situation", dict(id="marth", title="", inline=True))])

    def test_title_and_notes_follow_the_row_during_a_fast_switch(self):
        details = self.app.details
        title, notes = details.title, details.notes
        details.display(self.rows["fox"], "")
        title.value.set("Low recovery")
        notes.widget.insert("1.0", "Time the reverse up B")
        self.pump()
        details.display(self.rows["late"], "Try again")
        self.assertEqual(title.caption.get(), "Variation title")
        self.assertEqual(title.text(), "Cover high late")
        self.assertEqual(notes.text(), "Try again")
        self.assertEqual(self.sent(), [
            ("rename_situation", dict(id="fox", title="Low recovery", inline=True)),
            ("notes", dict(id="fox", text="Time the reverse up B")),
        ])
        # Both edits are still on their way when the player returns.
        details.display(self.rows["fox"], "")
        self.assertEqual(title.text(), "Low recovery")
        self.assertEqual(notes.text(), "Time the reverse up B")
        details.display(self.rows["late"], "Try again")
        title.value.set("  ")
        title.save(leaving=True)
        self.assertEqual(title.text(), "Cover high late")
        self.assertEqual(self.app.send.call_count, 2)

    def test_notes_survive_returning_before_the_saved_snapshot_arrives(self):
        details = self.app.details
        details.display(self.rows["fox"], "")
        details.notes.widget.insert("1.0", "Cover the roll.")
        details.display(self.rows["late"], "")
        # The save is confirmed while its snapshot is hidden by another click.
        details.saved("notes", dict(id="fox", text="Cover the roll."), None)
        details.display(self.rows["fox"], "")
        self.assertEqual(details.notes.text(), "Cover the roll.")
        details.display(self.rows["fox"], "Cover the roll.")
        self.assertNotIn("fox", details.notes.drafts)

    def test_a_failed_title_save_says_so_and_keeps_what_was_typed(self):
        details = self.app.details
        details.display(self.rows["fox"], "")
        details.title.value.set("Low recovery")
        details.save()
        details.saved("rename_situation", dict(id="fox", title="Low recovery", inline=True), "Disk is full.")
        self.assertEqual(details.title.status.get(), "Could not save")
        details.display(self.rows["fox"], "")
        self.assertEqual(details.title.text(), "Low recovery")
        details.save()
        self.assertEqual(self.app.send.call_count, 2)

    def test_notes_are_searchable_without_changing_the_library_heading(self):
        self.rows["fox"]["notes"] = "Test the reverse up B"
        self.show()
        self.library.search.set("reverse")
        self.assertEqual(self.listed(), ("fox",))
        self.assertEqual(self.label("fox").splitlines()[0], "At the ledge")

    def test_search_highlights_the_visible_variation_or_its_visible_parent(self):
        first = dict(id="a", kind="bookmark", player="Marth", opponent="Falco", stage="Yoshi’s Story",
                     marker=300, path="same.slp", date="2026-05-19")
        self.rows = {"a": first, "b": dict(first, id="b", marker=450),
                     "c": dict(first, id="c", kind="version", parent_id="a", title="Jump to ledge")}
        self.app.state = {"selected_id": "c"}
        self.show()
        for search, expected in (("ledge jump", ("c",)), ("Yoshi Mark 1", ("a",)), ("no such note", ())):
            self.library.search.set(search)
            self.pump()
            self.assertEqual(self.listed(), expected)
            self.assertEqual(self.library.rows.selection(), expected)
            self.assertEqual(bool(self.library.empty.winfo_ismapped()), not expected)
        self.library.clear_filters()
        self.assertEqual(self.library.kind.get(), "All situations")
        self.assertEqual(self.listed(), ("a", "b"))

    def test_both_players_fit_an_untitled_heading(self):
        self.rows = {"match": dict(id="match", kind="bookmark", player="Marth", opponent="Fox",
                                   player_name="WWWWWWWWWWWWWWWWWWWW", opponent_name="MMMMMMMMMMMMMMMMMMM")}
        self.show()
        names = self.label("match").splitlines()[0]
        self.assertLessEqual(self.library.font.measure(names), self.library.name_width)
        self.assertIn("… vs. M", names)

    def test_wide_names_share_the_row_and_remain_searchable_in_full(self):
        first, second = "WWWWWWWWWWWWWWWWWWWW", "競技大会のさいごの相手です。よろしく"
        self.rows = {"match": dict(id="match", kind="replay", title="Last game", player="Marth", opponent="Fox",
                                   stage="Battlefield", player_name=first, opponent_name=second,
                                   connect_code="TEST#42", opponent_code="FOXY#98")}
        self.show()
        title, names, matchup = self.label("match").splitlines()
        self.assertEqual((title, matchup), ("Last game", "Battlefield · Marth vs. Fox"))
        self.assertIn("…", names)
        left, right = names.split(" vs. ")
        self.assertTrue(left.startswith("W") and right.startswith("競"))
        _, _, width, height = self.library.rows.bbox("match", "situation")
        self.assertLessEqual(self.library.font.measure(names), width - 4)
        self.assertGreaterEqual(height, 3 * self.library.font.metrics("linespace"))
        for query in (second, first, "foxy#98", "test#42"):
            self.library.search.set(query)
            self.assertEqual(self.listed(), ("match",))
        self.app.sidebar_width = 760
        self.resize("1400x760")
        self.pump()
        self.assertEqual(self.label("match").splitlines()[1], f"{first} vs. {second}")

    def test_all_folders_shows_the_assignment_in_the_row_and_picker(self):
        library = self.library
        self.rows["marth"].update(title="Shield breaker at the ledge", player="Marth", opponent="Falco",
                                  player_name="A", opponent_name="B", stage="Battlefield")
        self.show()
        library.update_folder_picker()
        self.assertIn("✓ Matchups", library.folder_picker["values"])
        self.assertEqual(library.folder_picker.get(), "All folders")
        title, names, detail = self.label("marth").splitlines()
        self.assertIn("[Matchups]", title)
        self.assertLessEqual(library.font.measure(title), library.name_width)
        self.assertEqual((names, detail), ("A vs. B", "Battlefield · Marth vs. Falco"))
        self.assertIn("[Matchups]", self.label("single"))
        self.assertNotIn("Matchups", self.label("fox"))
        self.pick_folder("folder-a")
        self.assertEqual(library.folder_picker.get(), "Matchups")
        self.assertNotIn("[Matchups]", self.label("marth"))
        self.pick_folder(ALL_FOLDERS)
        library.search.set("matchups")
        self.assertEqual(self.listed(), ("marth", "high", "late", "single"))
        self.app.choose_situation.assert_not_called()

    def test_hidden_family_is_only_listed_in_hidden_and_can_be_restored(self):
        self.organize("Hide bookmark")
        self.app.send.assert_called_once_with("set_bookmark_hidden", id="marth", hidden=True)
        for key in ("marth", "high", "late"):
            self.rows[key]["hidden"] = True
        self.show()
        self.assertEqual(self.listed(), ("fox", "single"))
        self.pick_type("Saved variations")
        self.assertEqual(self.listed(), ("jump",))
        self.pick_type("Has variations")
        self.assertEqual(self.listed(), ("fox",))
        self.library.search.set("late")
        self.assertFalse(self.listed())
        self.pick_type("Hidden")
        self.assertEqual(self.listed(), ("marth",))
        self.assertEqual(self.library.rows.selection(), ("marth",))
        self.organize("Restore bookmark")
        self.app.send.assert_called_with("set_bookmark_hidden", id="marth", hidden=False)
        self.app.choose_situation.assert_not_called()

    def test_bookmark_button_dialog_applies_only_the_chosen_presses(self):
        self.app.choose_bookmark_buttons()
        dialog = self.app.form
        self.assertEqual(dialog.variables["0"].get(), "D-pad Down")
        second, third = (dialog.body.grid_slaves(row=row, column=1)[0] for row in (2, 3))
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
        dialog.submit_button.invoke()
        self.app.send.assert_called_once_with("scan", bookmark_sequence=["Down", "Down", "Down"])
        self.assertIsNone(self.app.form)

    def test_missing_replay_folder_can_be_relocated_without_losing_its_original_path(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            main, old, moved, extra = (str(root / name) for name in (
                "Slippi", "Old install/Replays", "Melee Unlocked/Replays", "Archive"))
            for path in (main, moved, extra):
                Path(path).mkdir(parents=True)
            scan = {"missing_folders": [old], "errors": 1}
            self.app.state.update(settings={"replay_dir": main, "replay_dirs": [old]}, scan=scan)
            self.show(scan)
            self.assertTrue(self.library.repair_folders.winfo_ismapped())
            self.library.repair_folders.invoke()
            dialog = self.app.form
            self.assertEqual(dialog.listbox.curselection(), (1,))
            self.assertIn("Missing", dialog.listbox.get(1))
            self.assertIn(old, dialog.listbox.get(1))
            with patch("dialogs.filedialog.askdirectory", side_effect=[extra, moved, main, extra]) as choose:
                dialog.locate.invoke()
                self.assertEqual(choose.call_args.kwargs["initialdir"], str(root))
                dialog.locate.invoke()
                self.assertEqual(dialog.listbox.get(1), moved)
                dialog.add.invoke()
                self.assertIn("already", dialog.error.get())
                dialog.add.invoke()
            self.assertEqual(dialog.listbox.get(0, "end"), (main, moved, extra))
            dialog.submit_button.invoke()
            self.app.send.assert_called_once_with("scan", replay_dir=main, replay_dirs=[moved, extra],
                                                  folder_replacements={old: moved})
            self.show({"missing_folders": [], "errors": 0})
            self.assertFalse(self.library.repair_folders.winfo_ismapped())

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
        self.app.state.update(settings={"replay_dir": "/old", "replay_dirs": ["/games"]},
                              scan={"missing_folders": ["/old"]})
        self.app.source()
        self.app.form.remove.invoke()
        self.app.form.cancel()
        self.app.send.assert_not_called()
        self.app.source()
        dialog = self.app.form
        self.assertEqual(dialog.listbox.size(), 2)
        with patch("dialogs.filedialog.askdirectory", return_value=""):
            dialog.locate.invoke()
        self.assertEqual(dialog.listbox.size(), 2)
        dialog.remove.invoke()
        self.assertEqual(dialog.listbox.get(0, "end"), ("/games",))
        dialog.save_folders({})
        self.app.send.assert_called_once_with("scan", replay_dir="/games", replay_dirs=[], folder_replacements={})
        dialog.remove.invoke()
        self.assertTrue(dialog.locate.instate(["disabled"]))
        self.assertTrue(dialog.remove.instate(["disabled"]))

    def test_family_search_and_folder_show_each_matching_parent_once(self):
        library = self.library
        self.pick_type("Has variations")
        library.search.set("cover high")
        self.pump()
        self.assertEqual(self.listed(), ("marth", "fox"))
        self.assertEqual(library.count.get(), "2 results")
        self.assertEqual(library.rows.selection(), ("marth",))
        self.pick_folder("folder-a")
        self.assertEqual(self.listed(), ("marth",))
        self.assertEqual(library.rows.selection(), ("marth",))
        self.pick_type("Saved variations")
        self.assertEqual(self.listed(), ("high", "late"))
        self.assertEqual(library.rows.selection(), ("late",))
        self.pick_folder(None)
        self.assertEqual(self.listed(), ("jump",))
        self.assertEqual(library.rows.selection(), ())
        library.clear_filters()
        self.pump()
        self.assertEqual(self.listed(), ("marth", "fox", "single"))
        self.assertEqual(library.rows.selection(), ("marth",))
        self.app.choose_situation.assert_not_called()

    def test_deleting_a_familys_last_variation_removes_the_parent_from_results(self):
        self.pick_type("Has variations")
        del self.rows["jump"]
        self.show()
        self.assertEqual(self.listed(), ("marth",))
        self.assertEqual(self.library.rows.selection(), ("marth",))
        self.pick_folder(None)
        self.assertEqual(self.listed(), ())
        self.assertEqual(self.library.empty_text.get(), "No situations with variations")
        self.assertTrue(self.library.empty.winfo_ismapped())
        self.app.choose_situation.assert_not_called()

    def test_moving_the_active_family_out_of_a_filtered_view_keeps_practice_open(self):
        library = self.library
        self.pick_folder("folder-a")
        menu = library.organize_menu
        library.fill_menu(menu, library.picked())
        move = menu.nametowidget(menu.entrycget("Move to folder", "menu"))
        self.assertEqual(move.entrycget("Matchups", "state"), "disabled")
        move.invoke("Warmups")
        self.app.send.assert_called_once_with("move_situation", id="marth", folder_id="folder-b")
        for key in ("marth", "high", "late"):
            self.rows[key]["folder_id"] = "folder-b"
        self.show()
        self.assertEqual(self.listed(), ("single",))
        self.assertEqual(library.rows.selection(), ())
        self.pick_folder("folder-b")
        self.assertEqual(library.rows.selection(), ("marth",))
        self.app.choose_situation.assert_not_called()

    def test_empty_folder_actions_and_picker_follow_its_stable_identity(self):
        library = self.library
        self.pick_folder("folder-b")
        self.assertEqual(library.empty_text.get(), "No situations in this folder")
        self.assertTrue(library.empty.winfo_ismapped())
        library.fill_menu(library.organize_menu, library.picked())
        self.assertEqual(self.labels(library.organize_menu), ["New folder…", "Rename folder…", "Delete folder…"])
        form = self.organize("New folder…")
        form.variables["name"].set("matchups")
        form.submit_button.invoke()
        self.assertIn("already", form.error.get())
        form.variables["name"].set("Shield pressure")
        form.submit_button.invoke()
        self.app.send.assert_called_once_with("create_folder", name="Shield pressure", situation_id=None)
        form = self.organize("Rename folder…")
        self.assertEqual(form.variables["name"].get(), "Warmups")
        form.variables["name"].set("Dash dance")
        form.submit()
        self.app.send.assert_called_with("rename_folder", id="folder-b", name="Dash dance")
        self.folders["folder-b"] = "Dash dance"
        self.show()
        self.assertEqual(library.folder_id, "folder-b")
        self.assertEqual(library.folder_picker.get(), "Dash dance")
        self.organize("Delete folder…").submit()
        self.app.send.assert_called_with("delete_folder", id="folder-b")
        del self.folders["folder-b"]
        self.show()
        self.assertEqual(library.folder_id, ALL_FOLDERS)
        self.assertEqual(library.folder_picker.get(), "All folders")
        self.assertEqual(library.rows.selection(), ("marth",))
        self.app.choose_situation.assert_not_called()

    def test_a_new_folder_can_take_the_selected_family_with_it(self):
        form = self.organize("New folder…")
        form.variables["name"].set("Ledge")
        self.assertTrue(form.move.get())
        form.submit_button.invoke()
        self.app.send.assert_called_with("create_folder", name="Ledge", situation_id="marth")
        form = self.organize("New folder…")
        form.variables["name"].set("Ledge")
        form.move.set(False)
        form.submit_button.invoke()
        self.app.send.assert_called_with("create_folder", name="Ledge", situation_id=None)

    def test_only_what_the_player_made_or_opened_can_be_deleted(self):
        library = self.library
        library.fill_menu(library.context_menu, self.rows["marth"])
        self.assertNotIn("Delete", " ".join(self.labels(library.context_menu)))
        self.rows["high"]["root_id"] = "marth"
        library.fill_menu(library.context_menu, self.rows["high"])
        library.context_menu.invoke("Delete variation…")
        self.assertIn("“Cover high”", self.prompt())
        self.assertIn("Its variation stays in the library", self.prompt())
        self.app.form.cancel()
        self.app.send.assert_not_called()
        library.fill_menu(library.context_menu, self.rows["single"])
        library.context_menu.invoke("Delete situation…")
        self.app.form.submit_button.invoke()
        self.app.send.assert_called_once_with("delete", id="single", expected_kind="custom")

    def prompt(self):
        return self.app.form.body.grid_slaves(row=0)[0]["text"]

    def test_a_changed_library_keeps_the_rows_being_read_in_place(self):
        rows = self.library.rows
        self.rows = {f"r{i:02}": dict(id=f"r{i:02}", kind="custom", title=f"Row {i}") for i in range(40)}
        self.app.state = {"selected_id": "r00"}
        self.show()
        rows.yview_moveto(.5)
        self.pump()
        top, y = rows.view_anchor()
        added = dict(id="new", kind="custom", title="New")
        self.rows = {"new": added, **self.rows}
        self.show()
        self.assertEqual(rows.view_anchor(), (top, y))

    def test_mouse_and_keyboard_rename_target_the_visible_row(self):
        library, rows = self.library, self.library.rows
        aqua = self.window.tk.call("tk", "windowingsystem") == "aqua"
        x, y, width, height = rows.bbox("fox", "situation")

        def rename(expected):
            self.assertEqual(self.app.form.variables["name"].get(), expected)
            self.app.form.variables["name"].set("New name")
            self.app.form.submit()

        with patch("tkinter.Menu.tk_popup") as popup:
            rows.event_generate("<Button-3>", x=x + width // 2, y=y + height // 2)
            popup.assert_called_once()
            library.context_menu.invoke("Edit title…")
            rename("At the ledge")
            self.app.send.assert_called_once_with("rename_situation", id="fox", title="New name")
            self.assertEqual(rows.selection(), ("marth",))
            rows.focus_force()
            self.pump()
            if aqua:
                # Aqua maps synthesized function keys to an unknown keysym.
                self.assertTrue(rows.bind("<Shift-F10>"))
                event = tk.Event()
                event.type = tk.EventType.KeyPress
                library.show_context_menu(event)
            else:
                rows.event_generate("<Shift-F10>")
            self.assertEqual(popup.call_count, 2)
            library.context_menu.invoke("Edit title…")
            rename("Corner")
            self.app.send.assert_called_with("rename_situation", id="marth", title="New name")
            self.pick_type("Saved variations")
            rows.focus_force()
            self.pump()
            if aqua:
                self.assertTrue(rows.bind("<F2>"))
                library.rename(library.picked())
            else:
                rows.event_generate("<F2>")
            rename("Cover high late")
            self.app.send.assert_called_with("rename_situation", id="late", title="New name")
        self.app.choose_situation.assert_not_called()
