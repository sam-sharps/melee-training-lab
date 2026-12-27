"""The commands the desktop window can send to a session, one method each.

The window names an action and `command` runs `do_<action>` with the session locked. A handler returns
extra fields for the snapshot, or None. Pass target="game" to require the situation that is running.
"""

import uuid

import replay_store as slp
import situation_file
from engine_session import write_json

TRANSPORT = frozenset(("retry", "seek", "step", "backstep", "pause", "resume"))
# These read or change the attempt, so a retry from the controller has to be settled first.
USES_ATTEMPT = frozenset(("save_version", "save_changes", "save", "percent", "checkpoint", "control", "record",
                          "reload_corrections"))
# The window stays covered until the game reports the frame these lead to.
MOVES_GAME = frozenset(("seek", "retry", "control", "reload_corrections"))


class SessionCommands:
    def command(self, action, **params):
        handler = getattr(self, "do_" + action, None)
        if handler is None:
            raise ValueError(f"Unknown action: {action}")
        with self.lock:
            if action in TRANSPORT and self.hosted and self.arrival:
                # A queued shortcut from the previous selection must not
                # redirect an invisible startup seek or play past its cue.
                return self.snapshot()
            if action in USES_ATTEMPT and self.hosted and self.active and self.engine.running():
                # A controller retry can arrive between UI polls. Resolve it
                # before another action can capture or edit the outgoing attempt.
                self.finish_recorded_retry(self.engine.poll())
            if params.pop("target", None) == "game":
                if not self.active or not self.engine.running():
                    raise ValueError("The game has closed.")
                params["source"] = self.active[0]
            result = handler(**params)
            if self.hosted and action in MOVES_GAME:
                self.presentation_ack = self.engine.seq
            state = self.snapshot()
            return dict(state, **result) if result else state

    # Library

    def do_scan(self, **changes):
        self.edit_replay_folders(changes)
        self.scan_async()

    def do_open_replay(self, path):
        self.do_select(self.open_replay(path))

    def do_select(self, id):
        row = self.all_rows().get(id)
        if not row:
            raise ValueError("This situation is no longer in the library.")
        if self.selected_id != row["id"]:
            self.selected_id = row["id"]
            if not self.engine.running():
                self.use_settings(row)
            self.save_prefs()

    def do_new(self, title, player, opponent, stage, notes=""):
        title = title.strip()
        if (not title or stage not in slp.STAGES.values()
                or any(fighter not in slp.CHARACTERS for fighter in (player, opponent))):
            raise ValueError("Choose a title, stage and two fighters.")
        row = self.make_row(uuid.uuid4().hex, title, player, opponent, stage, notes)
        self.personal[row["id"]] = row
        self.store_rows()
        self.do_select(row["id"])

    def do_mark_moment(self, id, frame):
        mark = self.mark_moment(id, frame)
        return dict(marked_moment={"id": mark["id"], "title": mark["title"]})

    def do_notes(self, id, text):
        if id not in self.all_rows() or not isinstance(text, str):
            raise ValueError("Choose a situation for this note.")
        notes = {**self.notes, id: text}
        write_json(self.data / "notes.json", notes)
        self.notes = notes

    def do_rename_situation(self, id, title, inline=False):
        # `inline` tells the window which control the result belongs to.
        self.rename_situation(id, title)

    def do_create_folder(self, **params):
        return dict(created_folder_id=self.change_folder("create_folder", params))

    def do_rename_folder(self, **params):
        self.change_folder("rename_folder", params)

    def do_delete_folder(self, **params):
        self.change_folder("delete_folder", params)

    def do_move_situation(self, id, folder_id):
        self.move_situation(id, folder_id)

    def do_set_bookmark_hidden(self, id, hidden):
        self.set_bookmark_hidden(id, hidden)

    def do_export_situation(self, id, path):
        return dict(exported_count=situation_file.export_situation(self, id, path))

    def do_delete(self, id, expected_kind=None):
        if incomplete := self.remove_saved(id, expected_kind=expected_kind):
            return dict(delete_warning=f"Recording deleted. Cleanup is incomplete for {incomplete}.")

    # Variations

    def do_save(self, title, notes="", source=None):
        title = title.strip()
        if not title:
            raise ValueError("Give this situation a name.")
        self.keep(title, notes, source)

    def do_save_version(self, title="", frame=None, source=None):
        self.save_version(source or self.selection(), str(title).strip(), frame)

    def do_save_changes(self, id, asset, pid, source=None):
        row = self.personal.get(id)
        if (not row or row["kind"] != "version" or self.selected_id != id or not source or source["id"] != id
                or not source.get("asset") == row.get("asset") == asset or pid != self.engine.proc.pid):
            raise ValueError("The active variation changed. Select the variation you want to save.")
        self.save_version(row, row["title"], replace=True)

    def do_version(self, id, practice=None, frame=None):
        self.open_version(id, self.hosted if practice is None else practice, frame)

    def do_recording_matrix(self, id):
        self.recording_matrix(self.require_selected(id))

    do_opponent_matrix = do_recording_matrix

    def do_pair_recordings(self, id, sources=None, title="", frame=None):
        row = self.require_selected(id)
        if frame is not None and type(frame) is not int:
            raise ValueError("Choose a valid playback frame.")
        identity = self.save_recording_pair(row, sources, str(title))
        saved = dict(id=identity, title=self.personal[identity]["title"])
        # The catalog has committed. Retrying playback must only open this row.
        try:
            self.open_version(identity, True, frame)
        except (OSError, ValueError) as exc:
            saved["open_error"] = str(exc) or "The game could not open."
        self.recording_matrix(row)
        return dict(saved_pair=saved)

    def require_selected(self, identity):
        if identity != self.selected_id:
            raise ValueError("The selected situation has changed.")
        return self.selection()

    # Opening and leaving the game

    def do_enter(self, id=None, frame=None, paused=False):
        self.enter(id or self.selected_id, frame, paused)

    def do_leave(self):
        self.park_current()
        self.trim_parked()
        self.hosted = self.play_on_show = False
        self.presentation_ack = 0

    def do_presented(self, pid, situation_id, presentation_ack):
        """The window has shown the first frame, so a game waiting for that can start."""
        if (self.hosted and self.play_on_show and self.engine.running() and self.engine.proc.pid == pid
                and self.active and self.active[0]["id"] == situation_id
                and self.presentation_ack == presentation_ack):
            self.play_on_show = False
            self.engine.command("play")

    def do_reload_corrections(self, **params):
        self.reload_corrections(params)

    # Transport

    def do_pause(self):
        self.set_playing("pause")

    def do_resume(self):
        self.set_playing("play")

    def set_playing(self, verb):
        self.play_on_show = False
        sent = self.engine.command(verb)
        if self.hosted and self.restore_request:
            # Pressed while a seek is still landing. It decides what happens on arrival.
            self.restore_request.update(resume=verb == "play", ack=sent)
            self.presentation_ack = sent

    def do_step(self):
        self.play_on_show = False
        self.engine.command("step")

    def do_backstep(self):
        self.play_on_show = False
        self.engine.command("backstep")

    def do_retry(self):
        self.request_restore("retry")

    def do_seek(self, frame, source=None):
        frame = int(frame)
        if not self.engine.running():
            self.open(False)
        self.request_restore("inspectframe" if self.hosted else "seek", frame)

    def do_checkpoint(self):
        self.run("save")

    def do_restore_checkpoint(self):
        self.request_restore("loadcheckpoint")

    def run(self, *command):
        """Send one engine command and wait until the game has applied it."""
        return self.engine.wait_ack(self.engine.command(*command))

    # Practice settings

    def do_settings(self, source=None, **values):
        self.edit_settings(values)

    def do_clip_range(self, start, end, id=None, source=None):
        identity = id or (source["id"] if source else self.selected_id)
        row = self.all_rows().get(identity)
        if source and (not row or source["id"] != row["id"]):
            raise ValueError("The active practice situation has changed.")
        self.set_clip_range(row, start, end)

    def do_input_window(self, **params):
        self.change_input_window(params)

    def do_control(self, port):
        self.control(port)

    def do_replay_input(self, **params):
        self.set_replay_input(params)

    def do_percent(self, port, value):
        port, value = int(port), int(value)
        if port not in range(4) or value not in range(1000):
            raise ValueError("Set damage from 0 to 999 for an occupied fighter.")
        result = self.run("percent", port, value)
        self.branch_modified = True
        self.last_damage[port] = (result["frame"], value)

    # Short loops

    def do_record(self, port=None):
        if not self.engine.running():
            self.open(False)
            self.engine.wait_ack(self.engine.seq, 30)
        if self.engine.poll().get("seeking"):
            raise ValueError("Wait for the game to reach the selected frame before recording.")
        port = int(self.settings["port"] if port is None else port)
        self.run("recordport", port)
        self.recording_port = port
        self.branch_modified = True

    def do_finish_record(self):
        self.run("stoprecord")

    def do_cancel_record(self):
        self.run("cancelrecord")

    def do_clear_slot(self, slot, **target):
        self.practice_target(target)
        if type(slot) is not int or slot not in range(1, 7):
            raise ValueError("Choose a loop from 1 to 6.")
        before = self.engine.poll()
        self.run("clearslot", slot)
        self.engine.persist_slots()
        mode = self.settings["opponent_mode"]
        # A rewound attempt can still depend on its selected loop
        # even though the response is not active at this cursor.
        chosen = before.get("response_slot") or before.get("response_history", {}).get("slot")
        if (mode == "recorded" and self.settings["slot"] == slot
                or mode == "random" and (chosen == slot or not self.slot_lengths(self.active[0]))):
            self.edit_settings({"opponent_mode": "original"})

    def do_weight(self, slot, value):
        slot, value = int(slot), int(value)
        if slot not in range(1, 7) or not 0 <= value <= 100:
            raise ValueError("Use a slot weight from 0 to 100.")
        running = self.engine.running()
        row = self.active[0] if self.active and running else self.selection()
        self.prefs.setdefault("weights", {}).setdefault(row["id"], {})[str(slot)] = value
        self.save_prefs()
        if running:
            self.engine.command("weight", slot, value)

    # Frame inputs

    def do_edit_port(self, owner, pid, port):
        # Queued panel navigation can arrive after the previous native game closes.
        if (self.active and self.engine.running() and self.active[0]["id"] == owner
                and self.engine.proc.pid == pid):
            occupied = {p["port"] for p in self.active[4]["players"]}
            if type(port) is not int or (port != -1 and port not in occupied):
                raise ValueError("Choose one of the fighters for the input editor.")
            self.run("editport", port)

    def do_literal_pad(self, enabled, **target):
        self.paused_edit_target(target)
        self.run("literalpad", int(bool(enabled)))

    def do_release_input(self, **params):
        self.edit_frame_input("release_input", params)

    def do_patch_inputs(self, **params):
        self.edit_frame_input("patch_inputs", params)

    def do_discard_inputs(self, **params):
        self.discard_inputs(params)
