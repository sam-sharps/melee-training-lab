"""Library, native playback and practice sessions for the desktop trainer."""

import csv
from contextlib import contextmanager, nullcontext
import hashlib
import math
import os
import secrets
import shutil
import struct
import threading
import time
import uuid
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

import advanced_drills
import replay_store as slp
import replay_sources
import situation_file
from slippi_setup import discover_slippi
from audit_status import AuditStatus
from drills import Feedback, PRESETS
from frame_inputs import BUTTONS, PAD, PAD_BUTTONS, validated_pad
from engine_session import Engine, native_display_supported, profile_directory, read_json, write_json
from game_states import state_directory
from fighter_recordings import RecordingTape, write_pair
from situation_workspace import SituationWorkspace, source_version
from preview_settings import (
    DEFAULT_PREVIEW,
    PREVIEW_SPEEDS,
    clip_offsets,
    clip_timing,
    elapsed_time,
    input_window,
    load_preview_preferences,
    preview_frames,
)

TIMELINE_CACHE_VERSION = 5

MODES = {
    "original": 0,
    "neutral": 1,
    "shield": 2,
    "di_left": 3,
    "di_right": 4,
    "recorded": 5,
    "random": 6,
    "tech": 7,
    "grab": 8,
    "jump_oos": 9,
    "shine_oos": 10,
    "roll_in_oos": 11,
    "roll_out_oos": 12,
    "tech_in": 13,
    "tech_out": 14,
    "getup_attack": 15,
    "mash": 16,
    "sdi_up": 17,
    "shieldgrab": 18,
}
RESPONSES = {
    "di": [
        "Use opponent response",
        "No DI",
        "Toward player",
        "Away from player",
        "Up",
        "Down",
        "Random",
    ],
    "sdi": [
        "Use opponent response",
        "Up",
        "Down",
        "Toward player",
        "Away from player",
        "Random",
    ],
    "tech_response": [
        "Use opponent response",
        "In place",
        "Toward player",
        "Away from player",
        "Random",
    ],
    "getup": [
        "Use opponent response",
        "Stand",
        "Attack",
        "Roll toward player",
        "Roll away",
        "Random",
    ],
    "shield_response": [
        "Use opponent response",
        "Shield grab",
        "Jump",
        "Shine (Fox or Falco)",
        "Roll toward player",
        "Roll away",
    ],
}
DEFAULTS = {
    "replay_dir": str(Path.home() / "Documents" / "Slippi"),
    "replay_dirs": [],
    "connect_code": "",
    "controller": "wii_u",
    "bookmark_sequence": list(slp.DEFAULT_SEQUENCE),
    "lead_seconds": 6.0,
    "lookback_seconds": DEFAULT_PREVIEW["lookback_seconds"],
    "preview_speed": DEFAULT_PREVIEW["speed"],
    "takeover_offset": -3.0,
    "input_unlock": None,
    "force_at": None,
    "end_offset": 3.0,
    "port": 0,
    "opponent_mode": "original",
    "opponent_tracks": [],
    "opponent_start": "input",
    "opponent_frame": 0,
    "slot": 1,
    "loop": False,
    "speed": 100,
    "boxes": False,
    "feedback": "auto",
    "resync": True,
}
DEFAULTS.update({name: 0 for name in RESPONSES})
PLAY_SAVED_INPUTS = {
    key: DEFAULTS[key] for key in ("input_unlock", "force_at", "opponent_mode", "opponent_tracks", "opponent_start", "opponent_frame", *RESPONSES)
}
MACHINE_SETTINGS = {"replay_dir", "replay_dirs", "connect_code", "controller", "bookmark_sequence"}
# The preview and practice share clip boundaries but offer different playback rates.
TIMING_KEYS = {
    "lookback_seconds": "lookback_seconds",
    "cue_seconds": "lead_seconds",
    "end_offset": "end_offset",
    "speed": "preview_speed",
}
# The engine reserves INT_MAX for immediate controller restoration on retries.
# A later-than-playable frame keeps both ports on source inputs through every loop.
WATCH_HANDOFF = 2147483646
CHECKPOINT_BUSY = "Checkpoint unavailable during a stage load; retry the seek"


def now():
    return datetime.now().astimezone().isoformat(timespec="seconds")


@dataclass(frozen=True)
class PreviewHandoff:
    engine: Engine
    source: tuple
    assist: bool


@dataclass(frozen=True)
class FighterPair:
    tracks: dict
    reference: RecordingTape
    original: RecordingTape | None
    fork: int | None
    actor: int
    donors: dict
    tapes: dict

    def write(self, directory):
        return write_pair(directory, self.tracks, self.reference, original_available=self.original is not None)


class FighterReference:
    """Look up a single frame in the exporter's frame-sorted, immutable CSV."""

    def __init__(self, path):
        self.data = path.read_bytes()
        end = self.data.find(b"\n")
        self.first = end + 1 if end >= 0 else len(self.data)
        header = self.data[:self.first].decode("ascii", errors="replace")
        self.fields = next(csv.reader([header]), [])
        self._motions = {}

    def _state_left(self, frame, row, offset):
        """Count to the next recorded transition, never to a gap or the EOF."""
        port = row["port"]
        if not port or not row["character"] or not row["state"]:
            return None
        cached = self._motions.get(port)
        if cached:
            start, through, transition = cached
            if start <= frame <= through:
                return transition - frame if transition is not None else None
        # Only scan the current action. Repeated UI polls and forward steps
        # within it are constant time, even on a very long recording.
        who = port.encode("ascii", "replace")
        motion = (row["character"].encode("ascii", "replace"), row["state"].encode("ascii", "replace"))
        through, transition = frame, None
        while offset < len(self.data):
            end = self.data.find(b"\n", offset)
            if end < 0:
                end = len(self.data)
            fields = self.data[offset:end].rstrip(b"\r").split(b",", 4)
            offset = end + 1
            try:
                next_frame = int(fields[0])
            except ValueError:
                break
            if len(fields) < 4 or next_frame > through + 1:
                break
            if fields[1] != who:
                continue
            if next_frame != through + 1 or not fields[2].isdigit() or not fields[3].isdigit():
                break
            if (fields[2], fields[3]) != motion:
                transition = through + 1
                break
            through += 1
        self._motions[port] = frame, through, transition
        return transition - frame if transition is not None else None

    def get(self, frame, default=None, *, timing=False):
        if not self.fields or self.fields[0] != "frame":
            return default
        data = self.data
        key = f"{int(frame)},".encode("ascii")
        low, high = self.first, len(data)
        while low < high:
            middle = (low + high) // 2
            start = max(low, data.rfind(b"\n", low, middle) + 1)
            comma = data.find(b",", start, start + 20)
            try:
                candidate = int(data[start:comma]) if comma >= 0 else None
            except ValueError:
                candidate = None
            if candidate is None:
                # A truncated or malformed row should not hide a valid nearby frame.
                low = data.find(b"\n" + key) + 1
                break
            if candidate < frame:
                newline = data.find(b"\n", start)
                low = newline + 1 if newline >= 0 else len(data)
            else:
                high = start
        rows = []
        while data.startswith(key, low):
            end = data.find(b"\n", low)
            end = len(data) if end < 0 else end
            rows.append(data[low:end].decode("ascii", errors="replace"))
            low = end + 1
        if not rows:
            return default
        result = list(csv.DictReader(rows, fieldnames=self.fields))
        if timing and self.fields[:4] == ["frame", "port", "character", "state"]:
            for row in result:
                row["state_left"] = self._state_left(frame, row, low)
        return result


class LabSession:
    def __init__(self, data_dir=None, *, scan=True):
        self.data = Path(data_dir) if data_dir is not None else profile_directory()
        self.data.mkdir(parents=True, exist_ok=True)
        self.db = self.data / "library.sqlite3"
        self.audit = AuditStatus()
        self.prefs = read_json(self.data / "preferences.json", {})
        defaults = {**DEFAULTS, **discover_slippi()}
        self.settings = dict(defaults, **self.prefs.get("settings", {}))
        self.default_settings = dict(
            defaults, **self.prefs.get("default_settings", self.settings)
        )
        # A diagnostic choice on one replay must not become a global default.
        self.default_settings.update(resync=True, **PLAY_SAVED_INPUTS)
        self.opponent_track_title = ""
        self.personal = read_json(self.data / "situations.json", {})
        self.restore_replay_names()
        self.notes = read_json(self.data / "notes.json", {})
        self.library_layout = read_json(self.data / "library-layout.json", {
            "titles": {}, "folders": {}, "membership": {},
        })
        self.workspace = SituationWorkspace(self.data, self.personal)
        self.parked = {}
        self.hosted = False
        self.arrival = None
        self.presentation_ack = 0
        self.play_on_show = False
        self.restore_request = None
        self.failed_restore = None
        self.consumed_retry = None
        self.branch_modified = False
        self.loaded_branch = None
        self.recording_port = None
        self.from_branch = False
        self.restored_fork = None
        self.last_damage = {}
        self.builtins = {}
        for slug, (title, player, opponent, stage, notes) in PRESETS.items():
            row = self.make_row("drill-" + slug, title, player, opponent, stage, notes)
            row.update(kind="drill", drill=slug)
            row["practice_settings"] = advanced_drills.settings_for(slug)
            self.builtins[row["id"]] = row
        self.bookmarks = {}
        self.selected_id = self.prefs.get("selected_id")
        self.settings_id = None
        # Old releases saved the currently selected settings and one preview
        # preference for the entire library. Only that selected ID is known.
        # Resolve this in memory; a read-only library scan never writes prefs.
        if "situation_settings" not in self.prefs:
            saved = self.prefs.get("settings", {})
            baseline = self.prefs.get("default_settings", DEFAULTS)
            overrides = {
                k: v for k, v in saved.items()
                if k in DEFAULTS and k not in MACHINE_SETTINGS
                and v != baseline.get(k, DEFAULTS[k])
            }
            old_preview = load_preview_preferences(self.data)
            for key, value in old_preview.items():
                if value != DEFAULT_PREVIEW[key]:
                    overrides[TIMING_KEYS[key]] = value
            self.prefs["situation_settings"] = (
                {self.selected_id: overrides} if self.selected_id and overrides else {}
            )
        # Hiding a mark leaves the current game open, but it should not be
        # automatically reopened the next time the desk starts.
        previous = self.personal.get(self.selected_id, {})
        if previous.get("root_id", self.selected_id) in self.library_layout.get("hidden", {}):
            self.selected_id = None
        initial = self.all_rows().get(self.selected_id)
        if initial:
            self.use_settings(initial)
        self.scan = dict(
            running=False, files=0, marks=0, message="Choose your Slippi replay folder."
        )
        self.engine = Engine(self.data)
        self.lock = threading.RLock()
        self.prepare_lock = threading.Lock()
        self.preload_cancel = threading.Event()
        self.preload_thread = None
        self.scan_thread = None
        self.scan_request = None
        self.active = None
        self.fback = Feedback(None, 0)
        self.fidelity = "Open a replay to compare the native simulation."
        self.fidelity_report = None
        self.checking = False
        self.check_frame = None
        self.last_check = 0
        self.manual = False
        self.last_assist = None
        self.handoff_fidelity = ""
        self.handoff_checked = None
        self.reference = {}
        self.sources = {}
        self.recording_index = {}
        self.last_recording_matrix = None
        self.poster_cache = None
        self.awaiting_poster_cache = False
        if scan:
            self.scan_async()

    @staticmethod
    def make_row(identity, title, player, opponent, stage, notes):
        return dict(
            id=identity,
            kind="custom",
            title=title,
            player=player,
            opponent=opponent,
            stage=stage,
            date=now(),
            marker=0,
            port=0,
            first_frame=-123,
            last_frame=28800,
            notes=notes,
        )

    def all_rows(self):
        rows = {**self.bookmarks, **self.personal, **self.builtins}
        return {identity: self.library_row(row) for identity, row in rows.items()}

    def restore_replay_names(self):
        # Older imports and saved variations omitted identities from the library
        # row. Their immutable setup still has them, even if the .slp is gone.
        assets = {}
        for row in self.personal.values():
            if "player_name" in row:
                continue
            asset = row.get("asset")
            if asset:
                if asset not in assets:
                    setup = read_json(self.data / "authored" / asset / "setup.json", {})
                    assets[asset] = setup.get("players", [])
                row.update(replay_sources.replay_names(assets[asset], row.get("port")))
            if "name" in row and "player_name" not in row:
                # Standalone copies of old bookmarks retained these two fields.
                row["player_name"] = row.get("name") or row.get("connect_code") or ""

    def library_row(self, row):
        identity = row["id"]
        root = row.get("root_id", identity)
        title = self.library_layout["titles"].get(identity)
        return dict(row, title=title or row["title"], custom_title=title,
                    folder_id=self.library_layout["membership"].get(root),
                    hidden=root in self.library_layout.get("hidden", {}),
                    notes=self.notes.get(identity, row.get("notes", "")))

    @staticmethod
    def copy_situation(source, **changes):
        # Folder membership belongs to the family. Name overrides belong to a
        # single library item. Neither is part of a copied recording.
        row = dict(source, **changes)
        row.pop("custom_title", None)
        row.pop("folder_id", None)
        row.pop("hidden", None)
        return row

    def save_library_layout(self, **changes):
        updated = {**self.library_layout, **changes}
        write_json(self.data / "library-layout.json", updated)
        self.library_layout = updated

    def situation_family_id(self, identity):
        row = self.all_rows().get(identity)
        if not row:
            raise ValueError("This situation is no longer in the library.")
        return row.get("root_id", identity)

    def folder_name(self, name, current=None):
        name = name.strip() if isinstance(name, str) else ""
        if not name:
            raise ValueError("Enter a name for the folder.")
        if any(other != current and label.casefold() == name.casefold()
               for other, label in self.library_layout["folders"].items()):
            raise ValueError("A folder with that name already exists.")
        return name

    def change_folder(self, action, params):
        folders = self.library_layout["folders"].copy()
        membership = self.library_layout["membership"].copy()
        if action == "create_folder":
            identity = uuid.uuid4().hex
            folders[identity] = self.folder_name(params.get("name"))
            if params.get("situation_id") is not None:
                membership[self.situation_family_id(params["situation_id"])] = identity
        else:
            identity = params["id"]
            if identity not in folders:
                raise ValueError("This folder is no longer in the library.")
            if action == "rename_folder":
                folders[identity] = self.folder_name(params.get("name"), identity)
            else:
                del folders[identity]
                membership = {root: folder for root, folder in membership.items() if folder != identity}
        self.save_library_layout(folders=folders, membership=membership)
        return identity

    def move_situation(self, identity, folder):
        root = self.situation_family_id(identity)
        membership = self.library_layout["membership"].copy()
        if folder is None:
            membership.pop(root, None)
        elif folder in self.library_layout["folders"]:
            membership[root] = folder
        else:
            raise ValueError("This folder is no longer in the library.")
        self.save_library_layout(membership=membership)

    def set_bookmark_hidden(self, identity, hidden):
        root = self.situation_family_id(identity)
        marks = self.library_layout.get("hidden", {}).copy()
        if root not in self.bookmarks and root not in marks:
            raise ValueError("Choose a match bookmark to hide.")
        if hidden:
            marks[root] = True
        else:
            marks.pop(root, None)
        self.save_library_layout(hidden=marks)

    def settings_for(self, row):
        if not row:
            return self.settings.copy()
        settings = dict(
            self.default_settings, port=row.get("port", 0), lead_seconds=DEFAULT_PREVIEW["cue_seconds"]
        )
        saved_settings = (
            row.get("practice_settings", {}),
            self.workspace.get(row, "practice").get("settings", {}),
            self.prefs["situation_settings"].get(row["id"], {}),
        )
        for saved in saved_settings:
            settings.update({k: v for k, v in saved.items() if k in DEFAULTS})
        # The unified transport inherits an explicit practice speed first, then
        # the old preview choice for a row which only had preview preferences.
        explicit = self.prefs["situation_settings"].get(row["id"], {})
        # Only migrate deliberate edits from the original timing tool. Its
        # built-in -3 second default was never a lock on ordinary playback.
        if "takeover_offset" in explicit and "input_unlock" not in explicit and "marker" in row:
            settings["input_unlock"] = row["marker"] + round(explicit["takeover_offset"] * 60)
        if "speed" not in explicit and "preview_speed" in explicit and settings["speed"] == 100:
            settings["speed"] = explicit["preview_speed"]
        for key in MACHINE_SETTINGS:
            settings[key] = self.settings[key]
        if row.get("path") or row.get("asset"):
            settings["lead_seconds"] = max(-settings["end_offset"], settings["lead_seconds"])
            settings["takeover_offset"] = min(
                settings["end_offset"], max(-settings["lead_seconds"], settings["takeover_offset"])
            )
        # Old practice saves had only a cue. Visual trims explicitly persist
        # the chosen preload duration independently of how far away the cue is.
        if not any("lookback_seconds" in saved for saved in saved_settings):
            settings["lookback_seconds"] = max(settings["lookback_seconds"], settings["lead_seconds"])
        return settings

    def remember_preview(self, identity, checkpoint):
        row = self.all_rows().get(identity)
        if not row or not checkpoint or not checkpoint.get("loaded"):
            return
        self.workspace.update(
            row,
            "preview",
            dict(
                frame=int(checkpoint["frame"]),
                playing=bool(checkpoint.get("playing")),
                loaded=True,
                trimmed=bool(checkpoint.get("trimmed")),
            ),
        )

    def use_settings(self, row):
        self.settings = self.settings_for(row)
        self.settings_id = row["id"]

    def selection(self):
        row = self.all_rows().get(self.selected_id)
        if not row:
            raise ValueError("Choose a situation from the library.")
        return row

    def save_prefs(self):
        row = self.all_rows().get(self.selected_id)
        self.prefs.update(
            settings=self.settings_for(row),
            default_settings=self.default_settings,
            selected_id=self.selected_id,
        )
        write_json(self.data / "preferences.json", self.prefs)

    def store_rows(self):
        write_json(self.data / "situations.json", self.personal)

    def open_replay(self, path):
        if Path(path).suffix.lower() == situation_file.EXTENSION:
            return situation_file.import_situation(self, path)
        asset, setup = slp.import_replay(path, self.data / "authored")
        situation_file.remember_source(path, self.data / "authored" / asset)
        identity = "replay-" + asset
        if identity not in self.personal:
            player, opponent = setup["players"]
            first, last = setup["first_frame"], setup["last_frame"]
            row = dict(id=identity, kind="replay", asset=asset, title=Path(path).stem,
                       player=player["character"], opponent=opponent["character"],
                       **replay_sources.replay_names(setup["players"], player["port"]),
                       stage=setup["stage"], stage_id=setup["stage_id"], date=setup.get("date") or now(),
                       port=player["port"], opponent_port=opponent["port"],
                       occupied_ports=[player["port"], opponent["port"]], first_frame=first,
                       last_frame=last, marker=first, notes="",
                       practice_settings={"lead_seconds": 0, "takeover_offset": 0,
                                          "end_offset": (last - first) / 60})
            personal = {**self.personal, identity: row}
            write_json(self.data / "situations.json", personal)
            self.personal = personal
        return identity

    @staticmethod
    def is_replay_moment(replay, row):
        # Older standalone copies retained replay_id after gaining their own ID.
        return (row.get("kind") == "custom" and row.get("replay_id") == replay["id"]
                and row["id"] == f"moment-{replay['asset']}-{row['marker']}")

    def mark_moment(self, identity, frame):
        source = self.personal.get(identity)
        if not source or source["kind"] != "replay" or identity != self.selected_id:
            raise ValueError("Choose a frame in the open replay.")
        if type(frame) is not int or not source["first_frame"] <= frame <= source["last_frame"]:
            raise ValueError("Choose a frame inside the replay.")
        mark_id = f"moment-{source['asset']}-{frame}"
        if mark_id not in self.personal:
            when = elapsed_time(frame - source["first_frame"], precise=True)
            title = f"{source['player']} vs. {source['opponent']} · {when}"
            # A mark starts its own variation family on the original inputs.
            # Sharing the immutable tape also preserves it when the replay row is removed.
            row = self.copy_situation(source, id=mark_id, kind="custom", title=title, notes="",
                                      marker=frame, replay_id=identity, date=now())
            del row["practice_settings"]
            personal = {**self.personal, mark_id: row}
            write_json(self.data / "situations.json", personal)
            self.personal = personal
        return self.personal[mark_id]

    def accept_scan(self, result, *, provisional=False):
        rows = {}
        for mark in result["markers"]:
            row = dict(
                mark,
                kind="bookmark",
                marker=mark["frame"],
                player=mark["character"],
                opponent=mark["opponent_character"],
                player_name=mark.get("player_name", mark.get("name") or mark.get("connect_code") or ""),
                opponent_name=mark.get("opponent_name", mark["opponent"]),
            )
            row["title"] = f"{row['player']} vs. {row['opponent']}"
            rows[row["id"]] = row
        with self.lock:
            self.bookmarks = rows
            self.scan.update(
                files=result["games"] + len(result["errors"]),
                marks=len(rows),
                errors=len(result["errors"]),
                skipped=result["skipped"],
            )
            if self.selected_id not in self.all_rows() and rows and (not provisional or not self.selected_id):
                hidden = self.library_layout.get("hidden", {})
                self.selected_id = next((key for key in rows if key not in hidden), None)
            if (self.selected_id in rows and self.settings_id != self.selected_id
                    and not self.engine.running()):
                self.use_settings(rows[self.selected_id])

    def rebind_replay_paths(self, markers):
        locations = {os.path.normcase(m["original_path"]):
                     {k: m[k] for k in ("path", "original_path", "original_mtime_ns", "indexed_mtime_ns")}
                     for m in markers if m.get("original_path")}
        if not locations:
            return

        def located(row):
            source = row.get("path")
            if source:
                replacement = locations.get(os.path.normcase(row.get("original_path", source)))
                if replacement:
                    return {**row, **replacement}
            return row

        personal = {key: located(row) for key, row in self.personal.items()}
        if personal != self.personal:
            write_json(self.data / "situations.json", personal)
            self.personal = personal
        if self.active:
            self.active = (located(self.active[0]), *self.active[1:])
        for entry in self.parked.values():
            if entry.get("active"):
                entry["active"] = (located(entry["active"][0]), *entry["active"][1:])

    def edit_replay_folders(self, params):
        moves = params.pop("folder_replacements", {})
        previous = self.prefs.get("pending_replay_moves", {})
        if not moves and not previous:
            self.edit_settings(params)
            return
        current = replay_sources.configured_folders(self.settings)
        updated = replay_sources.configured_folders({**self.settings, **params})
        if (not isinstance(moves, dict) or
                any(old not in current or new not in updated or not isinstance(new, str)
                    or not Path(new).is_dir() for old, new in moves.items())):
            raise ValueError("Choose a current replay folder and its new location.")
        # Save the repair alongside the folder settings. An interrupted scan or
        # a second move must still be able to recover the original bookmarks.
        combined = {old: moves.get(new, new) for old, new in previous.items()}
        pending = {old: new for old, new in {**combined, **moves}.items() if new in updated}
        if pending:
            self.prefs["pending_replay_moves"] = pending
        else:
            self.prefs.pop("pending_replay_moves", None)
        try:
            self.edit_settings(params)
        except (ValueError, OSError):
            if previous:
                self.prefs["pending_replay_moves"] = previous
            else:
                self.prefs.pop("pending_replay_moves", None)
            raise

    def scan_async(self):
        folders = tuple(replay_sources.configured_folders(self.settings))
        with self.lock:
            self.scan["missing_folders"] = [p for p in folders if p and not Path(p).is_dir()]
            request = (folders, self.settings["connect_code"], tuple(self.settings["bookmark_sequence"]),
                       tuple(self.prefs.get("pending_replay_moves", {}).items()))
            self.scan_request = request
            if self.scan.get("running"):
                return
            if not self.db.is_file() and not any(Path(folder).is_dir() for folder in request[0] if folder):
                self.scan_request = None
                self.scan["message"] = "Choose a folder containing replays."
                return
            self.scan.update(running=True, message="Reading replay library…")
            self.scan_thread = threading.Thread(target=self.scan_worker, daemon=True)
            self.scan_thread.start()

    def scan_worker(self):
        class Superseded(Exception):
            pass

        def progress(done, total):
            with self.lock:
                if request != self.scan_request:
                    raise Superseded
                self.scan.update(files=done, total=total, message=f"Checking replays · {done:,} / {total:,}")

        while True:
            with self.lock:
                request = self.scan_request
                if request is None:
                    self.scan["running"] = False
                    return
                folders, code, sequence, moves = request
                self.scan.update(files=0, total=0, message="Reading replay library…")
            try:
                if moves:
                    audited_markers = read_json(self.audit.report_path, {}).get("markers", {})
                    replay_sources.relocate_folders(self.db, dict(moves), code, audited_markers, sequence)
                cached = replay_sources.load_library(self.db, folders, code, sequence)
                with self.lock:
                    if request != self.scan_request:
                        continue
                    self.rebind_replay_paths(cached["markers"])
                    self.accept_scan(cached, provisional=True)
                result = replay_sources.scan_library(folders, self.db, code, progress, sequence)
                with self.lock:
                    if request != self.scan_request:
                        continue
                    self.rebind_replay_paths(result["markers"])
                    self.accept_scan(result)
                    missing = [p for p in folders if p and not Path(p).is_dir()]
                    self.scan["missing_folders"] = missing
                    if moves:
                        pending = {old: new for old, new in moves if new in missing}
                        if pending:
                            self.prefs["pending_replay_moves"] = pending
                        else:
                            self.prefs.pop("pending_replay_moves", None)
                        self.save_prefs()
                    msg = f"{result['games']:,} games · {len(result['markers']):,} bookmarks"
                    if result["errors"]:
                        msg += f" · {len(result['errors'])} unreadable paths"
                    if not any(folders):
                        msg = "Choose a folder containing replays."
                    self.scan["message"] = msg
                    if not self.preload_cancel.is_set():
                        self.preload_originals()
            except Superseded:
                continue
            except Exception as exc:
                with self.lock:
                    if request != self.scan_request:
                        continue
                    self.scan.update(message=str(exc), errors=max(1, self.scan.get("errors", 0)))
            with self.lock:
                if request == self.scan_request:
                    self.scan_request = None
                    self.scan["running"] = False
                    return

    def preload_originals(self):
        # Cancel the last queue on a rescan. The importer also serves foreground
        # requests, so yield the lock between matches instead of batching them.
        self.preload_cancel.set()
        self.preload_cancel = cancel = threading.Event()
        hidden = self.library_layout.get("hidden", {})
        rows = sorted((r for r in self.bookmarks.values() if r["id"] not in hidden),
                      key=lambda r: r["id"] != self.selected_id)
        sources = {}
        for row in rows:
            sources.setdefault(row["path"], row)

        def prepare_all():
            for row in sources.values():
                if cancel.wait(0.025):
                    break
                try:
                    self.prepare(row)
                except (OSError, ValueError):
                    # Selecting this particular game surfaces its importer error.
                    continue

            with self.lock:
                cache = self.poster_cache
                candidates = rows + [r for r in self.personal.values() if r.get("root_id") not in hidden]
                self.awaiting_poster_cache = cache is None
            if cache and native_display_supported() and not cancel.is_set():
                cache.fill(candidates, cancel)
                if not cancel.is_set():
                    cache.fill_scrub(candidates, cancel)

        self.preload_thread = threading.Thread(target=prepare_all, daemon=True)
        self.preload_thread.start()

    def attach_poster_cache(self, cache):
        # A very small library can finish importing before the preview widget exists.
        with self.lock:
            self.poster_cache = cache
            if self.awaiting_poster_cache and not self.preload_cancel.is_set():
                self.awaiting_poster_cache = False
                self.preload_originals()

    def timing_for(self, row):
        settings = self.settings_for(row)
        return {k: settings[field] for k, field in TIMING_KEYS.items()}

    def set_timing(self, row, *, lookback_seconds=None, cue_seconds=None,
                   end_offset=None, speed=None):
        if not row or not row.get("id"):
            raise ValueError("Choose a situation from the library.")
        with self.lock:
            timing = self.timing_for(row)
            previous_cue = timing["cue_seconds"]
            previous_window = timing["lookback_seconds"]
            changes = dict(lookback_seconds=lookback_seconds, cue_seconds=cue_seconds,
                           end_offset=end_offset, speed=speed)
            timing.update({k: v for k, v in changes.items() if v is not None})
            timing = clip_timing(**timing)
            if (lookback_seconds is not None and timing["lookback_seconds"] < timing["cue_seconds"]
                    and previous_cue <= previous_window):
                raise ValueError("Enter a start time within the preload duration.")
            fields = {TIMING_KEYS[k]: timing[k] for k, v in changes.items() if v is not None}
            self.store_settings(row, fields)
            return timing

    def set_clip_range(self, row, start, end):
        """Set both inclusive endpoints on this source without moving its D-pad mark."""
        if not row or not row.get("id") or not (row.get("path") or row.get("asset")):
            raise ValueError("Choose a recorded situation from the library.")
        with self.lock:
            fields = clip_offsets(row, start, end)
            fields["lookback_seconds"] = self.timing_for(row)["lookback_seconds"]
            _, old_start, old_end = self.preview_range(row)
            if (old_start, old_end) == (start, end):
                return self.timing_for(row)
            self.store_settings(row, fields)
            if self.active and self.active[0]["id"] == row["id"] and self.engine.running():
                self.update_practice_bounds(row, anchor=start != old_start, keep_control=True)
            return self.timing_for(row)

    def store_settings(self, row, values):
        # Save deliberate edits immediately, independent of the parked playhead
        # and recorded inputs. A later visit may restore a much older playhead.
        identity = row["id"]
        stored = self.prefs["situation_settings"]
        before = stored.get(identity, {})
        self.prefs["situation_settings"] = {**stored, identity: {**before, **values}}
        try:
            self.save_prefs()
        except OSError:
            self.prefs["situation_settings"] = stored
            raise
        if identity == self.settings_id:
            # The armed fighter can differ from the bookmark's owner. Editing
            # a slot, speed or another tool must not silently switch players.
            port = self.settings["port"]
            self.use_settings(row)
            if "port" not in values and self.active and self.active[0]["id"] == identity:
                self.settings["port"] = port

    def preview_range(self, row):
        timing = self.timing_for(row)
        return preview_frames(row, timing, timing["end_offset"])

    def version_cue(self, row, frame=None):
        if frame is None:
            if not (row.get("asset") or row.get("path")):
                return self.playback_bounds(row)[0]
            _, cue, end = self.preview_range(row)
            # A full Slippi game usually begins on a black transition.
            # Open on the first playable frame while retaining pre-game frames for scrubbing.
            if row.get("kind") == "replay" and cue == row["first_frame"] and cue < 0 <= end:
                return 0
            return cue
        return min(row["last_frame"], max(row["first_frame"], int(frame)))

    @staticmethod
    def version_family(rows, selected):
        if not selected:
            return []
        root_id = selected.get("root_id", selected["id"])
        related = {k: v for k, v in rows.items() if v.get("root_id", k) == root_id}
        children = {}
        for row in related.values():
            parent = row.get("parent_id")
            if parent not in related:
                parent = (
                    root_id if root_id in related and row["id"] != root_id else None
                )
            children.setdefault(parent, []).append(row)
        family = []

        def visit(parent, depth):
            for row in sorted(
                children.get(parent, ()), key=lambda r: r.get("date", "")
            ):
                family.append(
                    dict(
                        row,
                        root_id=root_id,
                        parent_id=row.get("parent_id"),
                        depth=depth,
                    )
                )
                visit(row["id"], depth + 1)

        visit(None, 0)
        return family

    def bounds(self, row, settings=None):
        settings = self.settings if settings is None else settings
        first, last = row["first_frame"], row["last_frame"]
        marker = min(last, max(first, row["marker"]))

        def point(seconds):
            bounded = min((last - marker) / 60, max((first - marker) / 60, seconds))
            return marker + round(60 * bounded)

        end = point(settings["end_offset"])
        start = min(end, point(-settings["lead_seconds"]))
        handoff = min(end, max(start, point(settings["takeover_offset"])))
        unlock, _ = input_window(settings, start, end)
        if unlock is not None:
            handoff = unlock
        return start, handoff, end

    def practice_loop(self, row):
        # Reviewing a full match should finish on its final frame. As soon
        # as either handle is trimmed, the range becomes a practice loop.
        if row.get("kind") == "replay":
            start, _, end = self.bounds(row)
            return (start, end) != (row["first_frame"], row["last_frame"])
        return bool(row.get("path") or row.get("asset") or self.settings["loop"])

    def slots_dir(self, row):
        return self.data / "recordings" / row["id"]

    def slot_lengths(self, row):
        directory = self.slots_dir(row)
        lengths = {}
        for slot in range(1, 7):
            # MLABSLO1 has a 12-byte header followed by one raw pad per frame.
            # Use stat instead of reading all six streams on every UI poll.
            try:
                size = (directory / f"slot{slot}.pad").stat().st_size
            except OSError:
                continue
            frames, remainder = divmod(size - situation_file.SLOT_HEADER.size, PAD.size)
            if frames > 0 and not remainder:
                lengths[slot] = frames
        return lengths

    def weights_for(self, row):
        overrides = self.prefs.get("weights", {}).get(row.get("id"), {})
        return {**row.get("slot_weights", {}), **overrides}

    def playback_bounds(self, row, settings=None):
        settings = self.settings if settings is None else settings
        start, handoff, end = self.bounds(row, settings)
        if not row.get("path") and not row.get("asset"):
            start, handoff = -1, 0
            end = max(180, end) if settings["loop"] else row["last_frame"]
        return start, handoff, end

    def prepare(self, row):
        with self.prepare_lock:
            return self._prepare(row)

    def _prepare(self, row):
        if row.get("asset"):
            directory = self.data / "authored" / row["asset"]
            setup = read_json(directory / "setup.json", None)
            if not setup:
                raise ValueError("This saved situation is missing its starting setup.")
        elif row.get("path"):
            path = Path(row["path"])
            stat = path.stat()
            token = f"{path.resolve()}|{stat.st_size}|{stat.st_mtime_ns}|v{TIMELINE_CACHE_VERSION}"
            directory = (
                self.data / "imports" / hashlib.sha256(token.encode()).hexdigest()[:24]
            )
            setup = read_json(directory / "setup.json", None)
            if not setup:
                setup = slp.export_timeline(path, directory)
                write_json(directory / "setup.json", setup)
        else:
            directory = self.data / "empty"
            directory.mkdir(exist_ok=True)
            stage = next((i for i, s in slp.STAGES.items() if s == row["stage"]), None)
            if stage is None:
                raise ValueError("This stage has no supported native setup.")
            setup = dict(
                stage_id=stage,
                seed=1337,
                first_frame=-123,
                last_frame=28800,
                players=[
                    dict(
                        port=i,
                        character_id=slp.CHARACTERS.index(name),
                        costume=0,
                        stocks=4,
                    )
                    for i, name in enumerate((row["player"], row["opponent"]))
                ],
            )
        if row.get("drill") and not row.get("asset") and not row.get("path"):
            advanced_drills.prepare(row["drill"], setup, self.slots_dir(row))
        slp.require_two_fighters(setup)
        return directory, setup

    def request_restore(self, verb, frame=None):
        ack = self.engine.command(verb, frame)
        if self.hosted:
            self.presentation_ack = ack
            self.play_on_show = False
            self.failed_restore = None
            self.restore_request = dict(
                directory=self.engine.directory,
                verb=verb,
                frame=frame,
                ack=ack,
                deadline=None,
                next_attempt=0.0,
            )

    def finish_recorded_retry(self, state):
        event = state.get("retry_event") if state else None
        if type(event) is not int or not event:
            return state
        key = (self.engine.directory, event)
        if self.consumed_retry == key:
            return state
        row = self.active[0]
        start, gate, _ = self.playback_bounds(row)
        saved = self.source_position(row, start, state.get("takeover"), state.get("armed_port", -1))
        saved.update(paused=not state["retry_resume"], frame_mode=bool(state.get("frame_mode")))
        saved.update(armed_from=state.get("armed_from", gate), handoff=gate)
        # Remove the durable scratch tape before a later reopen can select it
        # again. The SLP or named variation owns the actual retry inputs.
        if state.get("retry_from_draft"):
            self.start_opponent_attempt(row, saved, state, retry=True)
            self.consumed_retry = key
            return self.engine.poll()

        self.workspace.update(row, "practice", saved)
        self.branch_modified = False
        self.last_damage.clear()
        self.handoff_checked = None
        self.handoff_fidelity = ""
        self.engine.command("ackretry", event)
        self.consumed_retry = key
        return state

    def recover_restore(self, state):
        """Retry the same native restoration without losing branch or controller ownership."""
        if not state:
            return state
        state = self.finish_recorded_retry(state)
        pending = self.restore_request
        ack = state.get("ack", 0)
        key = (self.engine.directory, ack)
        if pending and (
            pending["directory"] != self.engine.directory
            or pending["ack"] != self.presentation_ack
            # A follow-up command (e.g. speed, Pause) can be acknowledged
            # alongside a busy seek. Losing its target here retries the clip
            # from the beginning, potentially discarding a live attempt.
            or (ack > pending["ack"] and state.get("error") != CHECKPOINT_BUSY)
        ):
            self.restore_request = pending = None
        if pending is None:
            if (
                self.arrival
                or not state.get("loop")
                or state.get("error") != CHECKPOINT_BUSY
                or self.failed_restore == key
            ):
                return state
            # An adapter Retry can hit a streaming boundary without a desktop
            # command to resend. Both transports use the cue on a recorded
            # clip; only Retry also clears an edited attempt. Drills can have
            # a distinct manual checkpoint and retain their automatic lap.
            row = self.active[0] if getattr(self, "active", None) else {}
            self.request_restore("retry" if row.get("path") or row.get("asset") else "repeat")
            pending = self.restore_request
        if ack < pending["ack"]:
            return dict(state, seeking=True, error="")
        error = state.get("error")
        if error == CHECKPOINT_BUSY:
            now = time.monotonic()
            if pending["deadline"] is None:
                pending["deadline"] = now + 4
            if now < pending["deadline"]:
                if now >= pending["next_attempt"]:
                    pending["ack"] = self.engine.command(
                        pending["verb"], pending["frame"]
                    )
                    if pending.get("resume"):
                        pending["ack"] = self.engine.command("play")
                    self.presentation_ack = pending["ack"]
                    pending["next_attempt"] = now + 0.12
                return dict(state, seeking=True, error="")
        if error:
            self.failed_restore = key
        if error or (state.get("ready") and not state.get("seeking")):
            self.restore_request = None
        return state

    def status(self):
        stat = self.engine.poll()
        running = self.engine.running()
        if self.hosted and running:
            stat = self.recover_restore(stat)
        if (running and self.active and self.recording_port is not None and stat.get("ready")
                and not stat.get("recording") and not stat.get("seeking") and not self.arrival):
            # Finish, a controller retry, a backstep or a scrub can all end a
            # recording. The native recorder has disarmed the regular player.
            self.engine.persist_slots()
            self.recording_port = None
            if self.manual and stat.get("armed_port", -1) < 0 and stat.get("takeover", -1) < 0:
                gate = stat.get("armed_from", self.active[4]["first_frame"])
                stat = self.engine.wait_ack(self.engine.command("arm_at", self.settings["port"], gate))
        if (running and self.arrival and stat.get("ready") and not stat.get("seeking")
                and stat.get("ack", 0) >= self.presentation_ack):
            arrival = self.arrival
            if stat.get("error") == "Native match ended before the selected frame":
                arrival["frame"] = min(arrival["frame"], stat["frame"])
                self.request_restore("seek", arrival["frame"])
                stat = dict(stat, seeking=True, error="")
            elif not stat.get("error"):
                # The native tape can be shorter than stale saved metadata.
                # Validate every arrival, including a parked source with a
                # pending headless seek, before exposing controls or pixels.
                arrival["frame"] = max(stat.get("first", arrival["frame"]),
                                       min(stat.get("last", arrival["frame"]), arrival["frame"]))
                if stat.get("frame") != arrival["frame"] or not stat.get("paused"):
                    self.request_restore("seek", arrival["frame"])
                    stat = dict(stat, seeking=True)
                else:
                    self.finish_arrival()
                    stat = self.engine.poll()
        if running:
            label = (
                "Starting native Melee"
                if not stat
                else "Seeking"
                if stat.get("seeking") and not stat.get("frame_transport")
                else "Paused"
                if stat.get("frame_transport")
                else "Recording"
                if stat.get("recording")
                else "Paused"
                if stat.get("paused")
                else "Practicing"
                if stat.get("takeover", -1) >= 0
                else "Watching"
            )
        elif self.engine.key:
            label = f"Game closed (exit {self.engine.proc.returncode})"
        else:
            label = "Ready"
        result = dict(
            stat,
            running=running,
            status=label,
            fidelity=self.fidelity,
            fidelity_report=self.fidelity_report,
            detail=stat.get("error", "") if running else "",
            frame=stat.get("frame"),
            hosted=self.hosted and running,
            presentation_ack=self.presentation_ack,
            play_on_show=self.play_on_show,
            presentation_ready=bool(
                running
                and stat.get("ready")
                and (not stat.get("seeking") or stat.get("frame_transport"))
                and not stat.get("error")
                and not self.arrival
                and stat.get("ack", 0) >= self.presentation_ack
            ),
        )
        if self.active and running:
            result["pid"] = self.engine.proc.pid
            result["issued"] = self.engine.seq
            result["resync_active"] = self.last_assist
            result["opponent_track_title"] = self.opponent_track_title
            if stat.get("recording"):
                result["recording_port"] = self.recording_port
            first_edit, _ = self.fork_origin(stat)
            result["first_edit"] = first_edit
            result["modified_attempt"] = bool(self.from_branch or self.branch_modified
                or stat.get("recording") or first_edit is not None)
            active_row = self.active[0]
            result["situation_id"] = active_row["id"]
            result["scrub_start"] = (
                self.preview_range(active_row)[0]
                if active_row.get("path") or active_row.get("asset")
                else self.playback_bounds(active_row)[0]
            )
            result["situation"] = self.library_row(active_row)
            result["participants"] = [
                dict(
                    port=p["port"],
                    character=(p.get("character") or slp.CHARACTERS[p["character_id"]]),
                    name=p.get("name") or p.get("code", ""),
                    costume=p.get("costume", 0),
                )
                for p in self.active[4]["players"]
            ]
        if self.active and running and stat:
            if not self.from_branch:
                self.check_fidelity(stat)
            actual = stat.get("takeover_frame", -1)
            if (
                self.manual
                and actual >= self.active[4]["first_frame"]
                and stat.get("takeover", -1) >= 0
            ):
                if actual != self.active[3]:
                    self.active = (*self.active[:3], actual, self.active[4])
                if not self.from_branch:
                    self.check_handoff(stat)
            result["handoff_fidelity"] = self.handoff_fidelity
            result["fighters"] = stat.get("fighters") or self.engine.last_fighters()
            # File publishing and the status heartbeat are asynchronous. Compare
            # fighters against the exact live sample rather than its later heartbeat.
            live_frame = (
                int(result["fighters"][0]["frame"])
                if result["fighters"]
                else stat["frame"]
            )
            if isinstance(self.reference, FighterReference) and stat.get("paused") and result["presentation_ready"]:
                result["source_fighters"] = self.reference.get(live_frame, [], timing=True)
            else:
                result["source_fighters"] = self.reference.get(live_frame, [])
            result["drill_feedback"] = self.fback.update(self.engine.directory)
        if not running:
            row = self.all_rows().get(self.selected_id)
            label = self.audit.describe(
                row, self.settings, self.bounds(row)[1] if row else 0
            )
            if label:
                result["fidelity"] = label
        return result

    def check_handoff(self, stat):
        target = self.active[3] - 1
        run = self.engine.directory
        key = (run, target)
        if self.handoff_checked == key or target < self.active[4]["first_frame"]:
            return
        if stat["frame"] < target or not self.active[2].is_file():
            return
        self.handoff_checked = key
        self.handoff_fidelity = (
            f"Checking the state before takeover at frame {target:,}…"
        )
        ref = self.active[2]

        def compare():
            try:
                result = slp.compare_fidelity(ref, run / "observed.csv", target, target)
                fields = result.get("field_mismatches", {})
                if result["status"] == "match":
                    verdict = f"All recorded fighter fields match at frame {target:,}, just before takeover."
                elif result["status"] == "diverged":
                    ordered = sorted(
                        fields,
                        key=lambda f: (
                            f not in ("state", "stocks", "percent", "x", "y"),
                            f,
                        ),
                    )
                    verdict = (
                        f"Takeover differs at frame {target:,}: {', '.join(ordered)}."
                    )
                else:
                    verdict = f"No complete independent comparison for takeover frame {target:,}."
                write_json(
                    run / "handoff-check.json", dict(frame=target, result=result)
                )
                with self.lock:
                    if self.handoff_checked == key:
                        self.handoff_fidelity = verdict
                        if (
                            result["compared_rows"] == 0
                            and self.engine.running()
                            and not stat.get("takeover", -1) >= 0
                        ):
                            self.handoff_checked = None
            except (ValueError, OSError, csv.Error):
                with self.lock:
                    if self.handoff_checked == key:
                        self.handoff_checked = None

        threading.Thread(target=compare, daemon=True).start()

    def check_fidelity(self, stat):
        if self.checking or not self.active or not self.active[2].is_file():
            return
        limit = int(stat.get("verified_through", stat["frame"]))
        fork, _ = self.fork_origin(stat)
        if fork is not None:
            limit = min(limit, fork - 1)
        first = self.active[4]["first_frame"]
        if (
            limit < first
            or limit == self.check_frame
            or time.monotonic() - self.last_check < 3
        ):
            return
        if self.fidelity_report and self.fidelity_report.get("status") == "diverged":
            return
        self.checking = True
        self.last_check = time.monotonic()
        self.check_frame = limit
        run = self.engine.directory
        ref = self.active[2]

        def check():
            try:
                report = slp.compare_fidelity(ref, run / "observed.csv", first, limit)
                d = report.get("first_divergence")
                if d:
                    msg = f"Diverged at frame {d['frame']} · P{d['port'] + 1} {d['field']} · replay {float(d['expected']):g}, native {float(d['actual']):g}"
                elif report["status"] == "match":
                    msg = f"Matched through frame {limit:,} · {report['compared_rows']:,} fighter samples"
                else:
                    msg = f"Partial check · {report['compared_rows']:,} / {report['expected_rows']:,} fighter samples"
                with self.lock:
                    if self.engine.directory == run:
                        self.fidelity_report = report
                        self.fidelity = msg
            except (OSError, ValueError, TypeError, KeyError) as exc:
                with self.lock:
                    if self.engine.directory == run:
                        self.fidelity = f"Comparison pending · {exc}"
            finally:
                with self.lock:
                    if self.engine.directory == run:
                        self.checking = False

        threading.Thread(target=check, daemon=True).start()

    def snapshot(self):
        with self.lock:
            rows = self.all_rows()
            row = rows.get(self.selected_id, {})
            game_row = self.active[0] if self.active and self.engine.running() else row
            saved_practice = self.workspace.get(row, "practice")
            engine = self.status()
            slot_frames = self.slot_lengths(game_row) if game_row else {}
            active_practice = (
                engine if self.hosted and engine.get("situation_id") == row.get("id") else {}
            )
            family = self.version_family(rows, row)
            matrix = getattr(self, "last_recording_matrix", None)
            if (not matrix or not row or matrix["root_id"] != row.get("root_id", row["id"])
                    or [(v["id"], v["title"]) for v in matrix["versions"]]
                    != [(v["id"], v["title"]) for v in family]):
                matrix = None
            return dict(
                situations=list(rows.values()),
                marked_frames=sorted({r["marker"] for r in self.personal.values()
                                      if self.is_replay_moment(row, r)})
                              if row.get("kind") == "replay" else [],
                library_folders=[{"id": key, "name": name} for key, name in
                                 sorted(self.library_layout["folders"].items(), key=lambda p: p[1].casefold())],
                versions=family,
                recording_matrix=dict(matrix, id=row["id"]) if matrix else None,
                selected_id=self.selected_id,
                settings=dict(self.settings),
                library_settings=self.settings_for(row),
                resume=self.workspace.get(row, "preview"),
                has_practice=bool(saved_practice),
                has_practice_attempt=bool(
                    saved_practice.get("branch") or saved_practice.get("control") is not None
                    or saved_practice.get("fork_port", -1) >= 0 or saved_practice.get("recording")
                    or active_practice.get("takeover", -1) >= 0 or active_practice.get("recording")
                    or active_practice.get("modified_attempt")
                ),
                scan=dict(self.scan),
                engine=engine,
                slots=list(slot_frames),
                slot_frames=slot_frames,
                notes=row.get("notes", ""),
                catalog=dict(
                    fighters=list(slp.CHARACTERS),
                    stages=list(slp.STAGES.values()),
                    responses=RESPONSES,
                    measurements={
                        "auto": "Situation default",
                        "off": "Off",
                        **{
                            k: (
                                "Projectile reflections"
                                if k == "laser-powershield"
                                else v[0]
                            )
                            for k, v in PRESETS.items()
                        },
                    },
                ),
                occupied_ports=(
                    [p["port"] for p in self.active[4]["players"]]
                    if self.active and self.engine.running()
                    else row.get("occupied_ports", [])
                ),
                weights=self.weights_for(game_row),
                capabilities=dict(modes=list(MODES)),
            )

    def init_run(self, row, directory, branch, saved):
        self.opponent_track_title = (saved or {}).get("opponent_track_title", "")
        self.last_assist = self.settings["resync"]
        self.recording_port = None
        self.from_branch = bool(branch)
        self.loaded_branch = saved["branch"] if branch else None
        self.restored_fork = (
            (saved["fork_frame"], saved["fork_port"])
            if branch and saved.get("fork_port", -1) >= 0
            else None
        )
        # A re-opened attempt is the native input source. Only new edits to
        # that source need another export when parking.
        self.branch_modified = False
        self.last_damage = {}
        self.handoff_fidelity = ""
        self.handoff_checked = None
        ref = directory / "reference.csv"
        self.reference = FighterReference(ref) if ref.is_file() else {}
        if row.get("asset") and self.reference:
            # A fidelity worker can outlive its game. Give it a separate
            # file so that its Windows read handle cannot pin a deleted version.
            ref = self.engine.directory / "expected-fighters.csv"
            ref.write_bytes(self.reference.data)
        self.fback = self.feedback_for(row)
        self.fidelity = (
            "Checking original replay frames…"
            if ref.exists()
            else "Playing the saved version's inputs."
            if row.get("kind") == "version"
            else "Created in native Melee."
        )
        self.fidelity_report = None
        self.check_frame = None
        self.checking = False
        # Give the renderer the first frame before comparing the recorded history.
        self.last_check = time.monotonic()
        return ref

    def input_limits(self, row):
        cue, _, end = self.playback_bounds(row)
        unlock, force = input_window(self.settings, cue, end)
        return (row["first_frame"] if unlock is None else unlock,
                2147483647 if force is None else force)

    def arm_player(self, row, port):
        gate, _ = self.input_limits(row)
        return ("arm_at", port, gate) if gate > row["first_frame"] else ("arm", port)

    def response_commands(self, row, *, draft=None):
        """A base track spans the match. Only reactions and loops have a trigger."""
        s = self.settings
        start, _, end = self.playback_bounds(row)
        at = 2147483647  # INT_MAX waits for the player's first gameplay input.
        if s.get("opponent_start") == "clip":
            at = start + 1
        elif s.get("opponent_start") == "frame":
            at = max(start + 1, min(s["opponent_frame"], end))
        commands = [("opponent", MODES[s["opponent_mode"]]), ("responseat", at)]
        commands.append(("forceat", self.input_limits(row)[1]))
        commands.extend((name, s[name]) for name in RESPONSES)
        if row.get("path") or row.get("asset"):
            mixing = bool(s.get("opponent_tracks"))
            if draft is None:
                draft = self.from_branch
            commands.extend([("mixtracks", int(mixing)),
                             ("retrybase", 2 if mixing or draft else 1)])
        return commands

    def practice_commands(self, row, start, end, practice, *, loop=True, draft=False):
        settings = self.settings
        commands = [
            ("anchor", start), ("end", end), ("loop", int(loop and self.practice_loop(row))),
            ("boxes", int(settings["boxes"])), ("speed", settings["speed"]),
        ]
        if not practice and (row.get("path") or row.get("asset")):
            commands.append(("retrybase", 2 if draft else 1))
        commands.extend(
            ("weight", slot, value)
            for slot, value in self.weights_for(row).items()
        )
        commands.append(("slot", settings["slot"]))
        if practice:
            commands.extend(self.response_commands(row, draft=draft))
        else:
            commands.append(("forceat", 2147483647))
            commands.append(("opponent", 0))
            commands.extend((name, 0) for name in RESPONSES)
            commands.append(("handoff", WATCH_HANDOFF))
        return commands

    def branch_points(self, row):
        forks, cursors = [], []
        for sibling in self.version_family(self.all_rows(), row):
            saved = self.workspace.get(sibling, "practice")
            for fork in (saved.get("fork_frame"), sibling.get("fork_frame")):
                if type(fork) is int:
                    forks.append(fork - 1)
            if sibling["id"] != row["id"]:
                frame = saved.get("frame")
                cursors.append(frame if type(frame) is int else self.version_cue(sibling))
        return tuple(dict.fromkeys(n for n in sorted(forks) + cursors if row["first_frame"] <= n <= row["last_frame"]))[:8]

    @contextmanager
    def native_tape(self, row, saved, settings, hosted, initial):
        directory, config = self.prepare(row)
        branch = self.workspace.branch(saved or {})
        ports = sorted(p["port"] for p in config["players"])
        port = settings["port"] if not hosted else (saved or {}).get("control")
        if port not in ports:
            port = (saved or {}).get("armed_port")
        if port not in ports:
            port = ports[0]
        setup = dict(config, adapter=settings["controller"] == "wii_u", embedded=hosted, hold_arrival=hosted)
        context = nullcontext(branch or directory)
        if not branch and saved and initial > row["last_frame"]:
            context = self.workspace.source_through(directory, initial)
        with context as source:
            if (hosted and (row.get("asset") or row.get("path")) and (source / "timeline.bin").is_file()
                    and all(path.is_file() for path in Engine.runtime())):
                try:
                    descriptor = self.engine.state_files(row["id"], source, setup, settings["resync"], draft=bool(branch))
                except OSError:
                    # The input tape can still open when its disk cache is unavailable.
                    pass
                else:
                    setup.update(state_files=descriptor, branch_points=self.branch_points(row),
                                 warm_point=self.preview_range(row)[0])
            yield directory, branch, source, setup, port

    def activate_tape(self, row, directory, branch, setup, saved, handoff):
        reference = self.init_run(row, directory, branch, saved)
        active_setup = {k: v for k, v in setup.items() if k not in ("state_files", "branch_points", "warm_point")}
        self.active = (row, directory, reference, handoff, active_setup)
        if self.from_branch:
            self.fidelity = "Resumed your recorded practice attempt."

    def switch_position(self, row, frame, paused, settings):
        if frame is not None:
            return {"frame": int(frame), "paused": bool(paused)}
        self.recover_published_draft(row, self.personal.values())
        return self.opening_position(row, settings) or {"frame": self.version_cue(row), "paused": bool(paused)}

    def supports_tape_switch(self):
        return bool(getattr(self, "hosted", False) and self.active and self.engine.running()
                    and self.engine.poll().get("state_protocol") == 1)

    def departure_state(self, *, saving=False):
        """Resolve the last transport command before saving or leaving a game."""
        state = self.engine.poll()
        if not self.hosted or self.arrival or not state.get("ready"):
            return state
        # The UI can enqueue a switch directly after Pause, Step or a scrub.
        # Sending holdtape in the same native poll would cancel queued steps,
        # and we would remember the previous play/pause state.
        if "ack" in state and state["ack"] < self.engine.seq:
            state = self.engine.poll_ack(self.engine.seq, .12) or state
        state = self.recover_restore(state)
        if self.arrival or not state.get("seeking"):
            return state
        pending = self.restore_request
        scrub = pending and pending["verb"] == "inspectframe"
        row, _, _, handoff, _ = self.active
        # A clean scrub only needs a cursor. Use the requested frame directly
        # so a quick switch doesn't wait for the entire invisible traversal.
        # Never persist a startup seek or an in-progress simulation frame.
        if (scrub and not saving and (row.get("path") or row.get("asset"))
                and not self.from_branch and not self.needs_input_export(state)
                and not state.get("replay_muted")):
            cursor = self.version_cue(row, pending["frame"])
            paused = not pending.get("resume")
            self.save_practice_position(row, handoff, dict(state, frame=cursor, frame_mode=paused), paused)
            return state
        if scrub or state.get("frame_transport") or self.from_branch or self.needs_input_export(state):
            # An editable take must arrive before exporting both the played
            # prefix and any recorded future that the user rewound past.
            deadline = time.monotonic() + 20
            while state.get("seeking") and self.engine.running() and time.monotonic() < deadline:
                time.sleep(.01)
                state = self.recover_restore(self.engine.poll())
            if state.get("seeking"):
                raise ValueError("The current attempt is still seeking. Try again in a moment.")
        return state

    def remember_current_tape(self, *, closing=False):
        row, _, _, handoff, _ = self.active
        state = self.departure_state()
        if self.arrival or not state.get("ready") or state.get("seeking"):
            return
        paused = bool(state.get("paused") or state.get("frame_mode")) and not self.play_on_show
        export = self.needs_input_export(state)
        try:
            commands = [("holdtape", 1)]
            if export:
                commands.append(("export",))
            boundary = self.engine.wait_ack(self.engine.command_batch(commands), 30 if export else 12)
            saved = self.save_practice_position(row, handoff, boundary, paused, exported=export)
            if not self.needs_input_export(boundary):
                # A tape switch captures its own outgoing checkpoint atomically.
                if closing and boundary.get("state_saved_frame") != boundary["frame"]:
                    # Input recordings remain usable if the optional disk cache is unavailable.
                    self.engine.wait_ack(self.engine.command("savestate"))
            elif saved.get("branch") and saved["branch"] != self.loaded_branch:
                # Only the materialized edited inputs may own this snapshot. Rebind
                # the same game to the private tape before leaving its saved cursor.
                if self.switch_running_tape(row, position=saved, remember=False):
                    deadline = time.monotonic() + 15
                    while self.engine.running() and time.monotonic() < deadline:
                        current = self.engine.poll()
                        if (current.get("ready") and not current.get("seeking")
                                and current.get("frame") == saved["frame"]):
                            if current.get("state_saved_frame") != saved["frame"]:
                                self.engine.wait_ack(self.engine.command("savestate"))
                            break
                        time.sleep(.005)
            return saved
        except (OSError, ValueError):
            if self.engine.running():
                commands = [("holdtape", 0)]
                if not paused:
                    commands.append(("play",))
                self.engine.command_batch(commands)
            raise

    def switch_running_tape(self, row, frame=None, paused=True, *, remember=True, position=None):
        if not self.supports_tape_switch() or not (row.get("path") or row.get("asset")):
            return False
        settings = self.settings_for(row)
        saved = position if position is not None else self.switch_position(row, frame, paused, settings)
        start, handoff, end = self.playback_bounds(row, settings)
        initial = int(saved["frame"])
        with self.native_tape(row, saved, settings, True, initial) as (directory, branch, source, setup, port):
            descriptor = setup.get("state_files")
            if (not descriptor or descriptor[0] != self.engine.state_world or
                    self.active[4].get("adapter") != setup["adapter"]):
                return False
            if remember:
                self.remember_current_tape()
            try:
                state = self.engine.switch_tape(row["id"], source, self.slots_dir(row), setup, port, initial, end, settings["resync"])
            except (OSError, ValueError):
                # The departure position is durable. An incompatible stage
                # allocation or interrupted switch can use a clean native boot.
                self.engine.stop()
                self.active = self.arrival = None
                self.selected_id = row["id"]
                self.open(False, row, hosted=True, saved=saved)
                self.save_prefs()
                return True
        self.selected_id = row["id"]
        self.settings, self.settings_id = settings, row["id"]
        self.settings["port"] = port
        self.arrival = dict(saved)
        self.restore_request = self.failed_restore = None
        self.play_on_show = self.manual = False
        self.activate_tape(row, directory, branch, setup, saved, handoff)
        commands = self.practice_commands(row, start, end, False, loop=False, draft=self.from_branch)
        low, _, high = self.preview_range(row)
        if low <= initial <= high:
            commands.extend([("preload", low, high), ("cue", initial)])
        if (state.get("ready") and state.get("paused") and not state.get("seeking")
                and not state.get("error") and state.get("frame") == initial):
            self.finish_arrival(commands)
            # Give the game one short chance to acknowledge the restored controls
            # before the worker sends this frame to the desktop.
            self.engine.poll_ack(self.presentation_ack, .045)
        else:
            self.presentation_ack = self.engine.command_batch(commands)
        self.save_prefs()
        return True

    def open(self, practice, row=None, *, hosted=False, saved=None):
        row = row or self.selection()
        self.hosted = hosted
        self.arrival = None
        self.presentation_ack = 0
        self.play_on_show = False
        self.use_settings(row)
        start, handoff, end = self.playback_bounds(row)
        initial = int(saved.get("frame", start)) if saved else start
        if (
            self.engine.running()
            and self.active
            and self.engine.key != row["id"]
            and row.get("path")
            and row["path"] == self.active[0].get("path")
            and self.last_assist == self.settings["resync"]
        ):
            self.engine.rebind_slots(row["id"], self.slots_dir(row))
            self.engine.command("human", self.settings["port"])
            self.fback = Feedback(row.get("drill"), self.settings["port"])
        new = (
            not self.engine.running()
            or self.engine.key != row["id"]
            or self.last_assist != self.settings["resync"]
        )
        if new:
            warm = None
            if hosted and (row.get("path") or row.get("asset")):
                low, _, high = self.preview_range(row)
                if low <= initial <= high:
                    warm = (low, high)
            with self.native_tape(row, saved, self.settings, hosted, initial) as (directory, branch, source, setup, port):
                self.settings["port"] = port
                cache = getattr(self, "poster_cache", None)
                if cache and hosted:
                    cache.yield_to_game()
                self.engine.launch(row["id"], source, self.slots_dir(row), setup, port, initial,
                                   end, self.settings["resync"])
            self.activate_tape(row, directory, branch, setup, saved, handoff)
        elif self.active[3] != handoff:
            self.handoff_checked = None
            self.handoff_fidelity = ""
            self.active = (row, self.active[1], self.active[2], handoff, self.active[4])
        self.manual = practice
        c = self.engine.command
        if hosted and new and warm:
            # Populate checkpoints on the way to the paused cursor. Playback
            # will populate the rest without traversing it before first paint.
            self.engine.command_batch([("preload", *warm), ("cue", initial)])
        self.engine.command_batch(self.practice_commands(row, start, end, practice,
                                                        loop=not (hosted and new), draft=self.from_branch))
        if hosted and new:
            # Startup already seeks once, and parks exactly on the requested frame.
            self.arrival = dict(saved or {}, frame=initial)
            self.presentation_ack = self.engine.seq
            return
        c("watch")
        if practice:
            c(*self.arm_player(row, self.settings["port"]))
        c("play")

    def control(self, port):
        if not self.active or not self.engine.running():
            raise ValueError("Select a situation before choosing a fighter.")
        row, directory, reference, _, setup = self.active
        state = self.engine.poll()
        if not state.get("ready") or state.get("seeking"):
            raise ValueError("The game is still loading the selected frame.")
        if port is not None and port not in [p["port"] for p in setup["players"]]:
            raise ValueError("Choose a fighter who is in this match.")
        if state.get("recording"):
            self.engine.wait_ack(self.engine.command("cancelrecord"))
            self.engine.persist_slots()
            self.recording_port = None
        # The native command is applied between two ticks. Keep the cursor,
        # pause mode, and both recorded input histories in the same process.
        self.manual = port is not None
        if self.manual:
            changed = self.settings["port"] != port
            self.store_settings(row, {"port": port, **({"opponent_tracks": []} if changed else {})})
            if changed:
                self.opponent_track_title = ""
            commands = self.response_commands(row)
            commands.append(self.arm_player(row, port))
        else:
            commands = [("opponent", 0), *((name, 0) for name in RESPONSES), ("disarm",)]
        settled = self.engine.wait_ack(self.engine.command_batch(commands))
        if self.manual:
            self.fback = self.feedback_for(row)
        self.active = (row, directory, reference, settled["frame"] + 1, setup)
        self.handoff_fidelity = ""
        self.handoff_checked = None

    def practice_target(self, params):
        if not self.active or not self.engine.running():
            raise ValueError("Open a situation first.")
        row = self.active[0]
        if (params.get("id", row["id"]) != row["id"]
                or ("pid" in params and params["pid"] != self.engine.proc.pid)):
            raise ValueError("The game changed. Choose the current situation.")
        state = self.engine.poll()
        if self.arrival or not state.get("ready") or state.get("seeking"):
            raise ValueError("Wait for the current frame to load.")
        if state.get("recording"):
            raise ValueError("Finish the slot recording first.")
        return row

    def restart_practice(self, params):
        """Start a fresh attempt from the clip with the requested input gate."""
        row = self.practice_target(params)
        port = params.get("port", self.settings["port"])
        if type(port) is not int or port not in {p["port"] for p in self.active[4]["players"]}:
            raise ValueError("Choose a fighter in this match.")
        if port != self.settings["port"]:
            self.store_settings(row, {"port": port, "opponent_tracks": []})
        start, handoff, _ = self.playback_bounds(row)
        # Include the player and gate in the arrival itself. A warm switch can
        # finish synchronously, before the caller gets another chance to arm.
        position = self.source_position(row, start, None, port)
        position.update(paused=False, armed_from=self.input_limits(row)[0], handoff=handoff)
        self.start_opponent_attempt(row, position, self.engine.poll())

    def start_opponent_attempt(self, row, position, state, *, retry=False):
        if self.settings.get("opponent_tracks"):
            try:
                self.pair_for_practice(row, position)
            except (OSError, ValueError) as exc:
                # A D-pad retry is already waiting inside the native process.
                # Fall back to its own inputs. Keep the user's choices in
                # case the other recordings are only temporarily unavailable.
                if not retry:
                    raise
                position["opponent_track_title"] = f"Using saved inputs ({exc})"
        live = dict(position, _replay_muted=state.get("replay_muted", 0))
        self.engine.persist_slots()
        if not self.switch_running_tape(row, position=live, remember=False):
            self.engine.stop()
            self.active = self.arrival = None
            self.open(False, row, hosted=True, saved=live)
        # Do not let an older, unsaved take return after the requested restart.
        self.workspace.update(row, "practice", position)

    def reload_corrections(self, params):
        row = self.practice_target(params)
        if not self.hosted or not (row.get("path") or row.get("asset")):
            raise ValueError("Open a recorded situation to change replay corrections.")
        if self.last_assist == self.settings["resync"]:
            return
        # Corrections change the simulated world, so cached native states from
        # the other mode cannot be reused. Commit the draft before stopping.
        self.play_on_show = False
        state = self.engine.wait_ack(self.engine.command("pause"))
        if not state.get("paused") or state.get("seeking"):
            raise ValueError("Pause on the frame to reload.")
        position = self.save_practice_position(row, self.active[3], state, True)
        self.engine.stop()
        self.active = self.arrival = None
        self.open(False, row, hosted=True, saved=dict(position, _replay_muted=state.get("replay_muted", 0)))

    def set_replay_input(self, params):
        if (not self.active or not self.engine.running() or self.active[0]["id"] != params.get("id")
                or self.engine.proc.pid != params.get("pid")):
            raise ValueError("The selected game changed. Choose a fighter in the current situation.")
        row = self.active[0]
        if not (row.get("path") or row.get("asset")):
            raise ValueError("Choose a situation with a recording.")
        port, enabled = params.get("port"), params.get("enabled")
        if type(port) is not int or port not in {p["port"] for p in self.active[4]["players"]}:
            raise ValueError("Choose a fighter who is in this match.")
        if type(enabled) is not bool:
            raise ValueError("Choose whether to play this fighter’s recorded inputs.")
        state = self.engine.poll()
        if self.arrival or not state.get("ready") or state.get("seeking"):
            raise ValueError("Wait for the situation to finish loading.")
        if state.get("recording"):
            raise ValueError("Finish the slot recording before changing replay inputs.")
        if "replay_muted" not in state:
            raise ValueError("Update the native game to change a fighter’s recorded inputs.")
        # Change only the input source. The next simulated tick owns the
        # fork, even when the player first lets the controller stay neutral.
        seq = self.engine.command("replayinput", port, int(enabled))
        self.engine.wait_ack(seq)

    def finish_arrival(self, prefix=()):
        saved = self.arrival
        port = saved.get("control")
        commands = [*prefix, ("loop", int(self.practice_loop(self.active[0])))]
        for index, damage in saved.get("damage", {}).items():
            commands.append(("percent", int(index), damage))
            self.last_damage[int(index)] = (saved["frame"], damage)
        armed = saved.get("armed_port", -1)
        if port is None and armed < 0:
            armed = min(p["port"] for p in self.active[4]["players"])
        self.manual = port is not None or armed >= 0
        if self.manual:
            commands.extend(self.response_commands(self.active[0]))
            handoff = saved.get("handoff", saved["frame"] + 1)
            # A saved attempt is now the tape being watched. Reconnect the
            # chosen side without replacing its future with a held/neutral pad.
            selected_port = port if port is not None else armed
            self.settings["port"] = selected_port
            if self.settings.get("input_unlock") is not None:
                commands.append(self.arm_player(self.active[0], selected_port))
            elif port is None and saved.get("armed_port", -1) >= 0:
                commands.append(("arm_at", armed, saved.get("armed_from", self.active[4]["first_frame"])))
            else:
                commands.append(("arm", selected_port))
            # Only a private draft resumes an existing timed response. A
            # named variation or Retry starts from its own saved inputs.
            history = saved.get("response_history")
            if (self.from_branch and isinstance(history, dict)
                    and all(type(history.get(k)) is int for k in ("origin", "through", "slot"))):
                commands.append(("responsehistory", history["origin"], history["through"]))
                if self.settings["opponent_mode"] == "random":
                    commands.append(("responseslot", history["slot"]))
            self.active = (*self.active[:3], handoff, self.active[4])
        if saved.get("frame_mode") and not self.engine.poll().get("frame_mode"):
            commands.append(("framemode",))
        commands.extend(("replayinput", p, 0) for p in range(4)
                        if saved.get("_replay_muted", 0) & (1 << p))
        commands.append(("endwarm",))
        self.presentation_ack = self.engine.command_batch(commands)
        self.play_on_show = not saved.get("paused", False)
        self.arrival = None

    def park_current(self):
        if self.supports_tape_switch():
            self.remember_current_tape(closing=True)
            self.engine.wait_ack(self.engine.command("flushstates"), 30)
            self.engine.stop()
            self.active = self.arrival = None
            self.hosted = False
            return
        if not self.engine.running() or not self.active:
            self.engine.stop()
            self.active = None
            return
        row, _, _, handoff, _ = self.active
        status = self.departure_state()
        # A rapid browse during initial loading must never replace a real saved
        # position with a frame from the invisible startup traversal.
        if (
            not self.hosted
            or not status.get("ready")
            or status.get("seeking")
            or self.arrival
            or status.get("error") == CHECKPOINT_BUSY
        ):
            self.engine.stop()
            self.active = None
            self.arrival = None
            return
        paused = bool(status["paused"] or status.get("frame_mode")) and not self.play_on_show
        export = self.needs_input_export(status)
        try:
            commands = [("park", 1), ("export",)] if export else [("park", 1)]
            status = self.engine.wait_ack(self.engine.command_batch(commands), 30 if export else 12)
            saved = self.save_practice_position(row, handoff, status, paused, exported=export)
        except Exception:
            commands = [("park", 0)]
            if not paused and not self.play_on_show:
                commands.append(("play",))
            self.engine.command_batch(commands)
            raise
        self.park_engine(saved)

    def park_engine(self, saved, *, source_arrival=False):
        row = self.active[0]
        self.parked[row["id"]] = dict(
            engine=self.engine,
            active=self.active,
            reference=self.reference,
            feedback=self.fback,
            fidelity=self.fidelity,
            report=self.fidelity_report,
            modified=self.branch_modified and not source_arrival,
            from_branch=self.from_branch and not source_arrival,
            origin=None if source_arrival else self.restored_fork,
            damage={} if source_arrival else self.last_damage,
            saved=saved,
            reusable=not saved.get("branch") or self.loaded_branch == saved["branch"],
            source_version=source_version(row),
            source_arrival=source_arrival,
            assist=self.last_assist,
        )
        self.engine = Engine(self.data)
        self.active = None
        self.reference = {}
        self.arrival = None
        self.presentation_ack = 0
        self.play_on_show = False
        self.hosted = False
        self.checking = False
        self.handoff_checked = None
        self.handoff_fidelity = ""

    def fork_origin(self, state):
        local = (
            (state["fork_frame"], state["fork_port"])
            if state.get("fork_port", -1) >= 0
            else None
        )
        if state.get("edited_port", -1) >= 0:
            edit = (state["edited_frame"], state["edited_port"])
            if not local or edit[0] < local[0]:
                local = edit
        retained = None
        if state.get("retained_fork_port", -1) >= 0:
            retained = (state["retained_fork_frame"], state["retained_fork_port"])
        origins = [origin for origin in (local, retained, self.restored_fork) if origin]
        return min(origins, key=lambda origin: origin[0]) if origins else (None, -1)

    def frame_edit_owner(self, params):
        if (not self.active or not self.engine.running() or self.active[0]["id"] != params.get("owner")
                or self.engine.proc.pid != params.get("pid")):
            raise ValueError("The selected game changed. Choose the frame again.")
        return self.finish_recorded_retry(self.engine.poll())

    def paused_edit_target(self, params):
        state = self.frame_edit_owner(params)
        frame = params.get("frame")
        settled = state.get("paused") and not state.get("seeking") and state.get("frame") == frame
        rebuilding = type(frame) is int and state.get("frame_edit_target") == frame
        if type(frame) is not int or not state.get("ready") or not (settled or rebuilding):
            raise ValueError("Pause on the frame you want to change.")
        return state

    def finish_frame_command(self, commands, frame):
        status = self.engine.wait_ack(self.engine.command_batch(commands))
        deadline = time.monotonic() + 15
        while status.get("seeking") and self.engine.running() and time.monotonic() < deadline:
            time.sleep(0.01)
            status = self.engine.poll()
        if status.get("error"):
            raise ValueError(status["error"])
        if not status.get("paused") or status.get("frame") != frame or status.get("seeking"):
            raise ValueError("The game did not settle on the requested edit frame.")
        return status

    def edit_frame_input(self, action, params):
        state = self.paused_edit_target(params)
        frame, port = params["frame"], params.get("port")
        if type(port) is not int or port not in {p["port"] for p in self.active[4]["players"]}:
            raise ValueError("Choose one of the fighters for the input edit.")
        before = tuple(state["pads"][port])
        if action == "edit_inputs":
            pad = validated_pad(params.get("pad"))
            if before == pad:
                return
            command = ("editinput", frame, port, *pad)
        else:
            if action == "release_input":
                buttons = BUTTONS.get(params.get("button"))
                if not buttons:
                    raise ValueError("Choose a GameCube button to release.")
                pad, axes = (0, *before[1:]), 0
            else:
                buttons, axes = params.get("buttons"), params.get("axes")
                if (type(buttons) is not int or buttons < 0 or buttons & ~PAD_BUTTONS
                        or type(axes) is not int or not 0 <= axes <= 63 or not (buttons or axes)):
                    raise ValueError("Choose a valid button, stick or trigger to edit.")
                pad = validated_pad(params.get("pad"))
            command = ("patchinput", frame, port, buttons, pad[0] & buttons, axes, *pad[1:])
        self.play_on_show = False
        status = self.finish_frame_command([command], frame)
        if before != tuple(status["pads"][port]):
            self.branch_modified = True

    def discard_inputs(self, params):
        state = self.paused_edit_target(params)
        origin = self.fork_origin(state)
        if origin[0] is None:
            raise ValueError("This playback has no custom inputs to discard.")
        frame = origin[0] if params.get("first") else params["frame"]
        port = state.get("armed_port", -1)
        if port < 0:
            port = state.get("takeover", -1)
        if port < 0 and self.manual:
            port = self.settings["port"]
        self.play_on_show = False
        if self.from_branch:
            self.discard_restored_inputs(frame, port, origin, state)
            return
        # Discard restores the tape at the cut. Keep the user's timing for
        # the next input and for every subsequent Retry.
        gate, _ = self.input_limits(self.active[0])
        result = self.finish_frame_command([("discardfrom", frame, port), ("inputfrom", gate)], frame)
        self.branch_modified = self.fork_origin(result)[1] >= 0
        self.last_damage = {p: info for p, info in self.last_damage.items() if info[0] < frame}
        if state.get("recording"):
            self.engine.persist_slots()
        self.handoff_checked = None
        self.handoff_fidelity = ""

    def discard_restored_inputs(self, frame, port, origin, state):
        # A cold session was launched from its private draft. Rebuilding its
        # suffix requires the selected replay or named variation as the source.
        row, source = self.active[:2]
        keep_prefix = origin[0] is not None and origin[0] < frame
        saved = self.source_position(row, frame, None, port)
        saved["frame"] = frame
        if keep_prefix:
            saved.update(fork_frame=origin[0], fork_port=origin[1])
        gate, _ = self.input_limits(row)
        saved.update(armed_port=port, armed_from=gate, handoff=gate)
        engine = self.engine
        freeze = "holdtape" if self.supports_tape_switch() else "park"
        try:
            parked = engine.wait_ack(engine.command(freeze, 1))
            if parked.get("frame") != state["frame"] or parked.get("seeking"):
                raise ValueError("The playhead moved before the cut. Pause on the frame and try again.")
            engine.persist_slots()
            if keep_prefix:
                exported = engine.wait_ack(engine.command("export"), 30)
                saved["branch"] = self.workspace.capture(
                    engine.directory, source, exported["frame"], discard_from=frame, first_edit=origin[0]
                )
            self.workspace.update(row, "practice", saved)
        except BaseException:
            if saved.get("branch"):
                shutil.rmtree(self.workspace.root / saved["branch"], ignore_errors=True)
            if engine.running():
                engine.command(freeze, 0)
            raise

        if freeze == "holdtape" and self.switch_running_tape(row, position=saved, remember=False):
            return

        # The new position is durable before retiring the old process. An
        # opening failure can be retried from the library using this position.
        self.active = None
        self.arrival = self.restore_request = self.failed_restore = None
        self.play_on_show = self.hosted = False
        self.presentation_ack = 0
        try:
            engine.stop()
            self.open(False, row, hosted=True, saved=saved)
        except (OSError, ValueError) as exc:
            self.active = self.arrival = None
            self.hosted = self.play_on_show = False
            self.engine.stop()
            raise ValueError(f"The cut was saved. Reopen the situation to continue. {exc}") from exc

    def needs_input_export(self, status):
        # The restored fork describes an edit already on the loaded tape.
        # The native fork, retained transport edits and live control describe
        # changes made since this process opened it.
        return bool(self.branch_modified or status.get("recording")
                    or any(status.get(key, -1) >= 0 for key in
                           ("takeover", "fork_port", "edited_port", "retained_fork_port"))
                    or (self.from_branch and status["frame"] > status.get("last", status["frame"])))

    def save_practice_position(self, row, handoff, status, paused, *, exported=False):
        self.engine.persist_slots()
        frame = status["frame"]
        fork, actor = self.fork_origin(status)
        loop_start, _, end = self.playback_bounds(row)
        saved = dict(
            loop_range=[loop_start, end],
            frame_mode=bool(status.get("frame_mode")),
            frame=frame,
            paused=paused,
            handoff=handoff,
            fork_frame=fork,
            fork_port=actor,
            control=status["takeover"] if status["takeover"] >= 0 else None,
            armed_port=status.get("armed_port", -1),
            armed_from=status.get("armed_from", frame + 1),
            settings={
                k: v
                for k, v in self.settings.items()
                if k not in MACHINE_SETTINGS
            },
        )
        fresh_branch = None
        if self.opponent_track_title:
            saved["opponent_track_title"] = self.opponent_track_title
        if self.needs_input_export(status):
            # A final physical input may land after the first status poll but
            # before the park command. Capture the acknowledged boundary.
            if not exported:
                self.engine.wait_ack(self.engine.command("export"), 30)
            saved["branch"] = self.workspace.capture(
                self.engine.directory, self.engine.directory, frame
            )
            fresh_branch = saved["branch"]
        elif self.loaded_branch:
            saved["branch"] = self.loaded_branch
        if saved.get("branch"):
            if status.get("response_history"):
                saved["response_history"] = status["response_history"]
            saved["damage"] = {
                str(p): value
                for p, (f, value) in self.last_damage.items()
                if f == frame
            }
        try:
            self.workspace.update(row, "practice", saved)
        except OSError:
            if fresh_branch:
                shutil.rmtree(self.workspace.root / fresh_branch, ignore_errors=True)
            raise
        return saved

    def trim_parked(self):
        # Prefer recently visited members of the current comparison. Keep
        # the last unrelated match only when there is spare room.

        row = self.active[0] if self.active else self.all_rows().get(self.selected_id, {})
        family = row.get("root_id", row.get("id"))
        recent = [key for key in reversed(self.parked) if self.parked[key].get("reusable")]
        siblings = [key for key in recent if self.parked[key]["active"][0].get("root_id", key) == family]
        keep = set((siblings + recent[:1])[:3])
        for key in list(self.parked):
            if key not in keep:
                self.parked.pop(key)["engine"].stop()

    def source_position(self, row, frame, controlled, armed):
        settings = self.settings_for(row)
        start, _, end = self.playback_bounds(row, settings)
        frame = self.version_cue(row, frame)
        port = controlled if controlled is not None and controlled >= 0 else armed
        if port < 0:
            port = settings["port"]
        return dict(frame=frame, paused=True, loop_range=[start, end], control=None,
                    armed_port=port, armed_from=row["first_frame"], handoff=frame + 1,
                    fork_frame=None, fork_port=-1,
                    settings={k: v for k, v in settings.items() if k not in MACHINE_SETTINGS})

    def recover_published_draft(self, row, children):
        saved = self.workspace.get(row, "practice")
        if not saved.get("branch"):
            return
        timeline = self.workspace.root / saved["branch"] / "timeline.bin"
        for child in children:
            if child.get("kind") != "version" or child.get("parent_id") != row["id"]:
                continue
            try:
                # Old saves hard-linked the child's immutable timeline into
                # the parent draft. Identical input values alone prove nothing.
                copied_child = timeline.samefile(self.data / "authored" / child["asset"] / "timeline.bin")
            except (OSError, KeyError):
                continue
            if copied_child:
                position = self.source_position(row, saved["frame"], saved.get("control"),
                                                saved.get("armed_port", -1))
                self.workspace.update(row, "practice", position)
                return

    def opening_position(self, row, settings=None):
        saved = self.workspace.get(row, "practice")
        if saved:
            if settings is None and self.settings_id != row["id"]:
                settings = self.settings_for(row)
            return self.resume_in_range(row, saved, settings)
        # Earlier desks kept a separate playhead for replays opened in the viewer.
        previous = self.workspace.get(row, "preview")
        if previous.get("loaded") and type(previous.get("frame")) is int:
            return {"frame": self.version_cue(row, previous["frame"]), "paused": True}
        return {}

    def resume_in_range(self, row, saved, settings=None):
        if (
            not (row.get("path") or row.get("asset"))
            or "frame" not in saved
            or saved.get("branch")
            or saved.get("control") is not None
        ):
            return saved
        start, handoff, end = self.playback_bounds(row, settings)
        if saved.get("loop_range") == [start, end]:
            return saved
        updated = dict(saved)
        if not start <= saved["frame"] <= end:
            updated["frame"] = start
        if (
            saved.get("armed_port", -1) >= 0
            and saved.get("armed_from") == saved.get("handoff")
        ):
            updated.update(armed_from=handoff, handoff=handoff)
        return updated

    def adopt_preview(self, preview, row, frame, paused):
        engine = preview.engine
        if (engine.key != row["id"] or preview.assist != self.settings["resync"]
                or not engine.running()):
            return False
        state = engine.poll()
        if (not state.get("promotable") or not state.get("ready") or state.get("seeking")
                or state.get("parked") or state.get("error") or state.get("frame") is None):
            return False
        directory, setup = preview.source
        start, handoff, end = self.playback_bounds(row)
        target = state["frame"] if frame is None else int(frame)
        if not start <= target <= end:
            target = start
        # A playing preview owns its cursor until the native promotion boundary.
        # A specific scrubbed frame, on the other hand, must land exactly.
        seek = target != state["frame"] or (frame is not None and not state.get("paused"))
        port = min(p["port"] for p in setup["players"])
        adapter = self.settings["controller"] == "wii_u"
        commands = [("human", port), *self.practice_commands(row, start, end, True), self.arm_player(row, port)]
        commands.append(("pause",) if paused or seek else ("play",))
        try:
            promoted = engine.promote(row["id"], self.slots_dir(row), adapter, commands)
        except (ValueError, OSError):
            # Startup may still be in flight, or the selected process may have
            # exited between the UI transfer and our command acknowledgement.
            return False
        self.settings["port"] = port
        self.engine = engine
        self.hosted = True
        self.manual = True
        self.arrival = self.restore_request = self.failed_restore = None
        self.play_on_show = False
        self.presentation_ack = promoted["ack"]
        reference = self.init_run(row, directory, None, None)
        # Leave the immediate presentation path clear. The next regular fidelity
        # check still covers the complete captured prefix beginning at first_frame.
        self.last_check = time.monotonic()
        setup = dict(setup, adapter=adapter, embedded=True)
        self.active = (row, directory, reference, handoff, setup)
        if seek:
            self.request_restore("inspectframe", target)
            self.play_on_show = not paused
        return True

    def enter(self, identity, frame=None, paused=False, *, preview=None):
        try:
            self._enter(identity, frame, paused, preview)
        finally:
            if preview and self.engine is not preview.engine:
                preview.engine.stop()

    def _enter(self, identity, frame, paused, preview):
        row = self.all_rows().get(identity)
        if not row:
            raise ValueError("Choose a situation from the library.")
        row = self.copy_situation(row)
        if (
            self.engine.running()
            and self.active
            and self.active[0]["id"] == identity
            and frame is None
            and preview is None
        ):
            return
        if not preview and self.switch_running_tape(row, frame, paused):
            return
        self.park_current()
        self.selected_id = identity
        self.use_settings(row)
        self.save_prefs()
        if preview and self.adopt_preview(preview, row, frame, paused):
            warm = self.parked.pop(identity, None)
            if warm:
                warm["engine"].stop()
            self.trim_parked()
            return
        if preview and frame is None and preview.engine.key == identity:
            state = preview.engine.poll()
            if state.get("ready") and not state.get("seeking") and "frame" in state:
                start, _, end = self.playback_bounds(row)
                frame = state["frame"] if start <= state["frame"] <= end else start
        warm = self.parked.pop(identity, None)
        # A fresh fork must be reopened on its exported inputs. An engine
        # already playing that exact private tape can resume at once.
        if (warm and frame is None and warm.get("reusable", not warm["saved"].get("branch"))
                and warm["engine"].running()
                and warm.get("assist", self.settings["resync"]) == self.settings["resync"]
                and ("adapter" not in warm["active"][4] or
                     warm["active"][4]["adapter"] == (self.settings["controller"] == "wii_u"))
                and ("source_version" not in warm or warm["source_version"] == source_version(row))):
            self.engine = warm["engine"]
            self.active = (row, *warm["active"][1:])
            self.reference, self.fback = warm["reference"], warm["feedback"]
            self.fidelity, self.fidelity_report = warm["fidelity"], warm["report"]
            self.branch_modified, self.from_branch = (
                warm["modified"],
                warm["from_branch"],
            )
            self.restored_fork = warm["origin"]
            self.last_damage = warm["damage"]
            self.loaded_branch = warm["saved"].get("branch")
            self.opponent_track_title = warm["saved"].get("opponent_track_title", "")
            self.last_assist = self.settings["resync"]
            self.manual = (
                warm["saved"]["control"] is not None
                or warm["saved"].get("armed_port", -1) >= 0
            )
            self.hosted = True
            start, _, end = self.playback_bounds(row)
            state = self.engine.poll()
            commands = [("park", 0)]
            # A parked process can still have the previous attempt's routing.
            # The saved inputs remain its tape when the situation reopens.
            commands.extend(("replayinput", port, 1) for port in range(4)
                            if state.get("replay_muted", 0) & (1 << port))
            if state.get("loop_start") != start:
                commands.append(("anchor", start))
            if state.get("end") != end:
                commands.append(("end", end))
            if state.get("loop") != self.practice_loop(row):
                commands.append(("loop", int(self.practice_loop(row))))
            resume = self.resume_in_range(row, warm["saved"])
            if resume["frame"] != warm["saved"]["frame"]:
                commands.append(("seek", resume["frame"]))
            armed = resume.get("armed_port", -1)
            source_ready = False
            if warm.get("source_arrival"):
                self.arrival = dict(resume)
                self.restore_request = self.failed_restore = None
                self.fback = self.feedback_for(row)
                source_ready = (state.get("parked") and state.get("paused") and not state.get("seeking")
                                and state.get("frame") == resume["frame"] and not state.get("error"))
            elif armed < 0 and resume.get("control") is None:
                port = min(p["port"] for p in self.active[4]["players"])
                self.settings["port"] = port
                self.manual = True
                commands.append(self.arm_player(row, port))
            elif armed >= 0 and resume != warm["saved"]:
                commands.append(("arm_at", armed, resume["armed_from"]))
                self.active = (*self.active[:3], resume["handoff"], self.active[4])
            if source_ready:
                # The parent's private headless catch-up finished while the
                # child was open. Unpark and arm it at the same tick boundary.
                self.finish_arrival(commands)
            else:
                self.presentation_ack = self.engine.command_batch(commands)
                self.play_on_show = not warm.get("source_arrival") and not warm["saved"]["paused"]
                if not warm.get("source_arrival") and state.get("frame") == resume["frame"] and not state.get("seeking"):
                    # A resident game normally acknowledges on the next input
                    # poll. Return the settled frame in the selection reply.
                    self.engine.poll_ack(self.presentation_ack, .045)
        else:
            if warm:
                warm["engine"].stop()
            if frame is not None:
                saved = {"frame": int(frame), "paused": bool(paused)}
            else:
                self.recover_published_draft(row, self.personal.values())
                saved = self.opening_position(row)
            if not saved:
                saved = {"frame": self.version_cue(row), "paused": bool(paused)}
            self.open(False, row, hosted=True, saved=saved)
        self.trim_parked()

    def feedback_for(self, row):
        kind = self.settings["feedback"]
        if kind == "auto":
            kind = row.get("drill")
        if kind == "off":
            kind = None
        return Feedback(kind, self.settings["port"], preset=kind == row.get("drill"))

    @staticmethod
    def validated_settings(values, *, portable=False):
        normalized = {}
        for name, val in values.items():
            if name not in DEFAULTS or (portable and name in MACHINE_SETTINGS):
                raise ValueError("Unknown setting: " + name)
            if name in ("lookback_seconds", "lead_seconds", "takeover_offset", "end_offset"):
                val = float(val)
                if (
                    not math.isfinite(val)
                    or abs(val) > 86400
                    or (name == "lookback_seconds" and val < 0)
                ):
                    raise ValueError("Enter a valid duration in seconds.")
            elif name == "opponent_start":
                if val not in ("input", "clip", "frame"):
                    raise ValueError("Choose when the opponent starts responding.")
            elif name in ("input_unlock", "force_at") and val is None:
                pass
            elif name in ("opponent_frame", "input_unlock", "force_at"):
                if type(val) is not int or not -123 <= val <= 5_184_000:
                    raise ValueError("Choose a frame in the replay.")
            elif name == "opponent_tracks":
                if not isinstance(val, list) or len(val) > 256 or any(
                    not isinstance(v, str) or len(v) != 64 or any(c not in "0123456789abcdef" for c in v)
                    for v in val
                ):
                    raise ValueError("Choose saved fighter recordings from this situation.")
                val = list(dict.fromkeys(val))
            elif name == "bookmark_sequence":
                val = list(slp.bookmark_sequence(val))
            elif name == "replay_dirs":
                if not isinstance(val, (list, tuple)) or any(not isinstance(folder, str) for folder in val):
                    raise ValueError("Choose replay folders from the folder list.")
                val = list(dict.fromkeys(folder.strip() for folder in val if folder.strip()))
            elif name in ("port", "speed", "preview_speed", "slot"):
                val = int(val)
                choices = {
                    "port": range(4),
                    "speed": (25, *PREVIEW_SPEEDS),
                    "preview_speed": PREVIEW_SPEEDS,
                    "slot": range(1, 7),
                }
                if val not in choices[name]:
                    raise ValueError("Unsupported " + name)
            elif name in RESPONSES:
                val = int(val)
                if val not in range(len(RESPONSES[name])):
                    raise ValueError("Unknown defensive response.")
            elif (
                name == "feedback" and val not in ("auto", "off") and val not in PRESETS
            ):
                raise ValueError("Unknown training measurement.")
            elif name == "opponent_mode" and val not in MODES:
                raise ValueError("Unknown opponent behavior.")
            elif name in ("loop", "boxes", "resync"):
                val = bool(val)
            normalized[name] = val
        return normalized

    def change_input_window(self, params):
        row = self.practice_target(params)
        key = params.get("point")
        if key not in ("input_unlock", "force_at", "both") or not (row.get("path") or row.get("asset")):
            raise ValueError("Choose a point on this recording.")
        cue, _, end = self.playback_bounds(row)
        unlock, force = input_window(self.settings, cue, end)
        frame = params.get("frame")
        if "delta" in params:
            frame = unlock if key == "input_unlock" else force
            delta = params["delta"]
            if frame is None or type(delta) is not int or abs(delta) != 1:
                raise ValueError("Set a frame before adjusting it.")
            frame = max(cue + 1, min(end, frame + delta))
        if frame is not None:
            if type(frame) is not int or not cue <= frame <= end or cue >= end:
                raise ValueError("Choose a frame inside the clip.")
            frame = max(cue + 1, frame)
        changes = {key: frame} if key != "both" else dict(input_unlock=frame, force_at=frame)
        # Crossing the other boundary carries it along, so even an exact
        # handoff can be nudged earlier or later without an inverted window.
        if frame is not None:
            if key == "input_unlock" and force is not None and frame > force:
                changes["force_at"] = frame
            if key == "force_at" and unlock is not None and frame < unlock:
                changes["input_unlock"] = frame
        self.edit_settings(changes)

    def edit_settings(self, values):
        normalized = self.validated_settings(values)
        row = self.all_rows().get(self.settings_id)
        if row and "takeover_offset" in normalized and "input_unlock" not in normalized:
            normalized["input_unlock"] = row["marker"] + round(60 * normalized["takeover_offset"])
        if row and normalized.keys() & {"lead_seconds", "lookback_seconds", "end_offset"}:
            updated = {**self.settings_for(row), **normalized}
            clip_timing(updated["lookback_seconds"], updated["lead_seconds"],
                        updated["end_offset"], updated["preview_speed"])
        machine = {k: v for k, v in normalized.items() if k in MACHINE_SETTINGS}
        self.settings.update(machine)
        self.default_settings.update(machine)
        scoped = {k: v for k, v in normalized.items() if k not in MACHINE_SETTINGS}
        if row and scoped:
            self.store_settings(row, scoped)
        else:
            if row is None:
                self.settings.update(scoped)
                self.default_settings.update(scoped)
            self.save_prefs()
        if self.engine.running() and self.active:
            row = self.active[0]
            if "feedback" in values or "port" in values:
                self.fback = self.feedback_for(row)
            c = self.engine.command
            if "loop" in values:
                c("loop", int(self.practice_loop(row)))
            for key, verb in (
                ("slot", "slot"),
                ("speed", "speed"),
                ("boxes", "boxes"),
            ):
                if key in values:
                    c(verb, self.settings[key])
            if self.manual and (values.keys() & (RESPONSES.keys() | {
                "opponent_mode", "opponent_start", "opponent_frame", "opponent_tracks"
            })):
                self.engine.command_batch(self.response_commands(row))
            if values.keys() & {"lead_seconds", "takeover_offset", "end_offset", "loop"}:
                self.update_practice_bounds(row, anchor="lead_seconds" in values)
            if self.manual and values.keys() & {"input_unlock", "force_at"}:
                unlock, force = self.input_limits(row)
                self.engine.command_batch([("inputfrom", unlock), ("forceat", force)])
            if "port" in values:
                c("human", self.settings["port"])

    def update_practice_bounds(self, row, *, anchor, keep_control=False):
        start, handoff, end = self.playback_bounds(row)
        changes = []
        if row.get("kind") == "replay":
            changes.append(("loop", int(self.practice_loop(row))))
        if anchor:
            changes.append(("anchor", start))
        if self.manual and self.settings.get("opponent_start") in ("clip", "frame"):
            changes.extend(self.response_commands(row))
        changes.append(("end", end))
        # Re-arming can stop a recording or erase a physical input that lands
        # between the status poll and this command. A visual trim only moves
        # clip boundaries. The existing player's gate lasts for this attempt.
        if self.manual and any(self.settings.get(key) is not None for key in ("input_unlock", "force_at")):
            unlock, force = self.input_limits(row)
            changes.extend([("inputfrom", unlock), ("forceat", force)])
        elif self.active[3] != handoff and not (keep_control and self.manual):
            self.active = (*self.active[:3], handoff, self.active[4])
            self.handoff_checked = None
            self.handoff_fidelity = ""
            if self.manual and self.engine.poll().get("armed_port", -1) >= 0:
                changes.append(("arm_at", self.settings["port"], handoff))
        self.engine.command_batch(changes)

    def copy_practice_settings(self, source, row):
        settings = {k: v for k, v in self.settings_for(source).items() if k not in MACHINE_SETTINGS}
        # Capturing a shorter source can also move the new row's marker. Keep
        # the parent's actual selected frames wherever the recording includes them.
        if (source.get("path") or source.get("asset")) and row["marker"] != source["marker"]:
            _, start, end = self.preview_range(source)
            first, last = row["first_frame"], row["last_frame"]
            settings.update(clip_offsets(row, min(last, max(first, start)), min(last, max(first, end))))
        return settings

    def keep(self, title, notes, source=None):
        source = source or self.selection()
        identity = uuid.uuid4().hex
        row = self.copy_situation(
            source, id=identity, kind="custom", title=title, date=now(), notes=notes
        )
        # A standalone library copy is the root of its own possible variations.
        for key in (
            "replay_id",
            "root_id",
            "parent_id",
            "fork_frame",
            "fork_port",
            "recorded_end",
            "depth",
        ):
            row.pop(key, None)
        if self.engine.running() and self.active and self.engine.key == source["id"]:
            self.engine.wait_ack(self.engine.command("pause"))
            status = self.engine.wait_ack(self.engine.command("export"))
            attempt = self.engine.directory / "attempt.bin"
            if not attempt.is_file():
                raise ValueError("The game has not produced a playable recording.")
            directory = self.data / "authored" / identity
            directory.mkdir(parents=True)
            with attempt.open("rb") as stream:
                magic, first, length = struct.unpack("<8siI", stream.read(16))
            if magic != b"MLABPAD1" or length < 1:
                raise ValueError("The saved attempt has no playable frames.")
            shutil.copyfile(attempt, directory / "timeline.bin")
            setup = dict(
                self.active[4], first_frame=first, last_frame=first + length - 1
            )
            for name in (
                "spawn.bin",
                "game-info.bin",
                "ucf.bin",
                "stage-events.bin",
                "settings.bin",
            ):
                src = self.active[1] / name
                if src.exists():
                    shutil.copyfile(src, directory / name)
            for dest, prefix in (
                ("processed.bin", "attempt-processed.bin"),
                ("seeds.bin", "attempt-seeds.bin"),
                ("prestate.bin", "attempt-prestate.bin"),
                ("limits.bin", "attempt-limits.bin"),
            ):
                src = self.engine.directory / prefix
                if src.is_file():
                    shutil.copyfile(src, directory / dest)
            write_json(directory / "setup.json", setup)
            row.update(
                asset=identity,
                first_frame=first,
                last_frame=first + length - 1,
                marker=min(first + length - 1, status["frame"]),
            )
            row.pop("path", None)
            self.engine.persist_slots()
        row["practice_settings"] = self.copy_practice_settings(source, row)
        row["practice_settings"]["opponent_tracks"] = []
        row["slot_weights"] = self.weights_for(source)
        slots = self.slots_dir(source)
        if slots.is_dir():
            shutil.copytree(slots, self.slots_dir(row))
        self.personal[identity] = row
        self.store_rows()
        return identity

    def recording_matrix(self, row):
        root_id = row.get("root_id", row["id"])
        matrix = dict(id=row["id"], root_id=root_id, ports=[], versions=[])
        setup_key = None
        for item in self.version_family(self.all_rows(), row):
            entry = dict(id=item["id"], title=item["title"], recordings={}, reason="")
            matrix["versions"].append(entry)
            try:
                directory, setup = self.prepare(item)
                players = sorted(setup["players"], key=lambda player: player["port"])
                if not matrix["ports"]:
                    matrix["ports"] = [
                        dict(port=p["port"], character=p.get("character") or slp.CHARACTERS[p["character_id"]])
                        for p in players
                    ]
                files = []
                for name in ("timeline.bin", "processed.bin", "setup.json", "limits.bin"):
                    try:
                        stat = (directory / name).stat()
                        files.append((stat.st_size, stat.st_mtime_ns))
                    except FileNotFoundError:
                        files.append(None)
                cached = self.recording_index.get(directory)
                if cached is None or cached[0] != files:
                    tape = RecordingTape(directory, setup)
                    cached = files, tape.setup_key(), {str(p): t.identity for p, t in tape.tracks.items()}
                    self.recording_index[directory] = cached
                if setup_key is None:
                    setup_key = cached[1]
                if cached[1] != setup_key:
                    raise ValueError("The starting game setup differs from this situation.")
                entry["recordings"] = dict(cached[2])
            except (OSError, ValueError, KeyError, IndexError, struct.error) as exc:
                entry["reason"] = str(exc)
        self.last_recording_matrix = matrix
        return matrix

    def version_title(self, source, title):
        titles = {r["title"].casefold() for r in self.version_family(self.all_rows(), source)}
        if not title:
            number = 1
            while f"version {number}" in titles:
                number += 1
            return f"Version {number}"
        base, number = title, 2
        while title.casefold() in titles:
            title = f"{base} ({number})"
            number += 1
        return title

    def recording_pair(self, source, sources):
        rows = self.all_rows()
        root_id = source.get("root_id", source["id"])
        if not isinstance(sources, dict) or len(sources) != 2:
            raise ValueError("Choose one recording for each fighter.")
        donors = {}
        for port, identity in sources.items():
            if (type(port) not in (str, int) or str(port) not in ("0", "1", "2", "3")
                    or int(port) in donors or not isinstance(identity, str) or identity not in rows
                    or rows[identity].get("root_id", identity) != root_id):
                raise ValueError("Choose both fighter recordings from this situation.")
            donors[int(port)] = identity

        tapes = {}
        def load(identity):
            if identity not in tapes:
                tapes[identity] = RecordingTape(*self.prepare(rows[identity]))
            return tapes[identity]

        tracks = {}
        reference = None
        for port, identity in donors.items():
            tape = load(identity)
            if port not in tape.tracks:
                raise ValueError("Choose recordings for the two occupied fighter ports.")
            if reference is not None and tape.setup_key() != reference.setup_key():
                raise ValueError("The recordings have different starting game setups.")
            reference = tape
            tracks[port] = tape.tracks[port]
        original = rows.get(root_id, {})
        original_tape = None
        if original.get("asset") or original.get("path"):
            try:
                original_tape = load(root_id)
            except FileNotFoundError:
                # A moved SLP may leave self-contained named variations. Their
                # setup and raw inputs can still run from the game's initial state.
                pass
        if original_tape is not None:
            if original_tape.setup_key() != reference.setup_key():
                raise ValueError("The recordings differ from Original's starting game setup.")
            reference = original_tape
        elif len(tapes) > 1:
            # Without Original to supply the shared world, both donors must
            # also agree on the binary match rules, spawn and controller setup.
            for name in ("game-info.bin", "settings.bin", "spawn.bin", "ucf.bin"):
                configs = set()
                for donor in tapes.values():
                    path = donor.directory / name
                    configs.add(path.read_bytes() if path.is_file() else None)
                if len(configs) != 1:
                    raise ValueError("The recordings have different starting game setups.")
        parent_tape = original_tape if source["id"] == root_id else load(source["id"])
        if parent_tape is not None:
            if parent_tape.setup_key() != reference.setup_key():
                raise ValueError("The recordings differ from the selected situation's starting game setup.")
            fork, actor = parent_tape.difference(tracks)
        else:
            fork, actor = None, -1
        return FighterPair(tracks, reference, original_tape, fork, actor, donors, tapes)

    def pair_for_practice(self, row, position):
        """Choose a full, frame-aligned track before loading the cue.

        A donor may already have diverged during the invisible lead-in.
        Use the same pairing and world-state limits as a named variation.
        Only the private workspace gets a tape, never the saved library.
        """
        selected = position["armed_port"]
        family = self.recording_matrix(row)
        other = next((p["port"] for p in family["ports"] if p["port"] != selected), None)
        candidates = {}
        for donor in family["versions"]:
            key = donor["recordings"].get(str(other))
            if key and key in self.settings["opponent_tracks"]:
                candidates.setdefault(key, donor)
        if not candidates:
            # A donor may have been deleted or re-recorded in place. Don't
            # leave Restart dependent on a choice the user can no longer see.
            if not any(item["reason"] for item in family["versions"]):
                self.store_settings(row, {"opponent_tracks": []})
                position["settings"]["opponent_tracks"] = []
                return
            raise ValueError("That recording is no longer available. Choose another opponent recording.")
        donor = secrets.choice(list(candidates.values()))
        sources = {selected: row["id"], other: donor["id"]}
        pair = self.recording_pair(row, sources)
        if pair.fork is not None:
            branch = uuid.uuid4().hex
            directory = self.workspace.root / branch
            directory.mkdir(parents=True)
            try:
                pair.write(directory)
            except BaseException:
                shutil.rmtree(directory, ignore_errors=True)
                raise
            position.update(branch=branch, fork_frame=pair.fork, fork_port=pair.actor)
        position["opponent_track_title"] = donor["title"] if donor["id"] != family["root_id"] else "Original"

    def save_recording_pair(self, source, sources, title):
        rows = self.all_rows()
        root_id = source.get("root_id", source["id"])
        pair = self.recording_pair(source, sources)
        # Extend the playable clip only for an option that this fighter
        # contributes. A donor's other fighter might have played much longer.
        contribution = []
        for port, donor_id in pair.donors.items():
            donor = pair.tapes[donor_id]
            if pair.original is None:
                if rows[donor_id].get("fork_port") == port:
                    contribution.append(rows[donor_id].get("recorded_end", donor.last))
                continue
            final_input = pair.tracks[port].differing_frame(pair.original.tracks[port], last=True)
            if final_input is not None:
                other = next(p for p in pair.tracks if p != port)
                if donor.tracks[other].identity == pair.original.tracks[other].identity:
                    final_input = max(final_input, rows[donor_id].get("recorded_end", final_input))
                contribution.append(final_input)
        title = self.version_title(source, title.strip())
        identity = uuid.uuid4().hex
        dest = self.data / "authored" / identity
        dest.mkdir(parents=True)
        try:
            first, end = pair.write(dest)
            setup = dict(pair.reference.setup, first_frame=first, last_frame=end)
            write_json(dest / "setup.json", setup)
            recorded_end = max(contribution, default=source["marker"])
            row = self.copy_situation(source, id=identity, asset=identity, kind="version", title=title, date=now(),
                       root_id=root_id, parent_id=source["id"], fork_frame=pair.fork, fork_port=pair.actor,
                       recorded_end=min(end, max(first, recorded_end)), marker=min(end, max(first, source["marker"])),
                       first_frame=first, last_frame=end)
            row.pop("path", None)
            row["practice_settings"] = self.copy_practice_settings(source, row)
            row["slot_weights"] = self.weights_for(source)
            row["practice_settings"].update(PLAY_SAVED_INPUTS)
            if contribution:
                timing = row["practice_settings"]
                timing["end_offset"] = max(timing["end_offset"], (row["recorded_end"] - row["marker"]) / 60)
            slots = self.slots_dir(source)
            if slots.is_dir():
                shutil.copytree(slots, self.slots_dir(row))
            personal = {**self.personal, identity: row}
            write_json(self.data / "situations.json", personal)
            self.personal = personal
        except BaseException:
            shutil.rmtree(dest, ignore_errors=True)
            shutil.rmtree(self.data / "recordings" / identity, ignore_errors=True)
            raise
        return identity

    def save_version(self, source, title, frame=None, *, replace=False):
        if (
            not self.active
            or not self.engine.running()
            or self.active[0]["id"] != source["id"]
        ):
            raise ValueError("Select a situation before saving a variation.")
        if replace and (source.get("kind") != "version" or source["id"] not in self.personal):
            raise ValueError("Save a new variation to keep changes to Original.")
        state = self.departure_state(saving=True)
        if self.arrival or not state.get("ready") or state.get("seeking"):
            raise ValueError("Wait for the situation to finish loading.")
        if replace:
            parent = self.all_rows().get(source.get("parent_id"))
            if parent:
                # Older builds parked the child's tape under its parent. The
                # previous asset still identifies that hard link until publication.
                self.recover_published_draft(parent, [source])
        if state.get("recording"):
            self.engine.wait_ack(self.engine.command("cancelrecord"))
            self.engine.persist_slots()
        use_hold = self.supports_tape_switch()
        paused = self.engine.wait_ack(self.engine.command("holdtape", 1) if use_hold else self.engine.command("pause"))
        asset = uuid.uuid4().hex
        identity = source["id"] if replace else asset
        dest = self.data / "authored" / asset
        slots = self.slots_dir(source)
        root_id = source.get("root_id", source["id"])
        title = source["title"] if replace else self.version_title(source, title)
        try:
            if paused.get("seeking"):
                raise ValueError("Wait for the situation to finish loading.")
            status = self.engine.wait_ack(self.engine.command("export"), 30)
            last = status["frame"]
            run = self.engine.directory
            # The native process owns the exact timeline that was being watched:
            # on a restored attempt this can itself be a prior fork.
            first, end = self.workspace.capture_into(dest, run, run, last)
            setup = dict(self.active[4], first_frame=first, last_frame=end)
            write_json(dest / "setup.json", setup)
            fork, actor = self.fork_origin(status)
            row = self.copy_situation(
                self.personal[identity] if replace else source,
                id=identity,
                kind="version",
                asset=asset,
                title=title,
                date=(source.get("date") or now()) if replace else now(),
                parent_id=source.get("parent_id") if replace else source["id"],
                root_id=root_id,
                fork_frame=fork,
                fork_port=actor,
                recorded_end=max(source.get("recorded_end", last), last) if replace else last,
                marker=min(max(first, source["marker"]), end),
                first_frame=first,
                last_frame=end,
            )
            row.pop("path", None)
            if replace and source.get("fork_frame") is not None and (fork is None or source["fork_frame"] <= fork):
                row["fork_frame"], row["fork_port"] = source["fork_frame"], source.get("fork_port", -1)
            row["practice_settings"] = self.copy_practice_settings(source, row)
            row["slot_weights"] = self.weights_for(source)
            row["practice_settings"].update(PLAY_SAVED_INPUTS)
            if fork is not None and not replace:
                timing = row["practice_settings"]
                timing["end_offset"] = max(timing["end_offset"], (last - row["marker"]) / 60)
            self.engine.persist_slots()
            if slots.exists() and not replace:
                shutil.copytree(slots, self.slots_dir(row))
            personal = {**self.personal, identity: row}
            position = self.source_position(row if replace else source, last, status.get("takeover"), status.get("armed_port", -1))
            if replace:
                position["settings"].update(PLAY_SAVED_INPUTS)
                if status.get("frame_mode"):
                    position["frame_mode"] = True
            self.workspace.publish_variation(
                source, position, identity, lambda: write_json(self.data / "situations.json", personal),
                replacement=row if replace else None,
            )
            self.personal = personal
            self.last_recording_matrix = None
        except BaseException:
            shutil.rmtree(dest, ignore_errors=True)
            if not replace:
                shutil.rmtree(self.data / "recordings" / identity, ignore_errors=True)
            if use_hold:
                self.engine.command("holdtape", 0)
            if not state.get("paused", paused.get("paused")):
                self.engine.command("play")
            raise
        try:
            if replace:
                # Explicit sidebar choices outrank the catalog and playhead.
                # Once committed, replay the recorded outcome, including RNG.
                self.store_settings(row, PLAY_SAVED_INPUTS)
                live_position = dict(position, _replay_muted=status.get("replay_muted", 0))
                if not self.switch_running_tape(row, position=live_position, remember=False):
                    self.active = self.arrival = self.restore_request = None
                    self.engine.stop()
                    self.open(False, row, hosted=True, saved=live_position)
                old_asset = source.get("asset")
                if (old_asset and len(old_asset) == 32 and all(c in "0123456789abcdef" for c in old_asset)
                        and not any(r.get("asset") == old_asset for r in personal.values())):
                    shutil.rmtree(self.data / "authored" / old_asset, ignore_errors=True)
                return identity
            if self.switch_running_tape(row, frame, True, remember=False):
                return identity
            reuse = False
            if self.hosted and not self.from_branch and status.get("can_park_source"):
                # A restored private attempt was launched from its own tape.
                # Only a game already backed by the parent's immutable files
                # can reset to the parent in place after the child is durable.
                try:
                    clean = self.engine.wait_ack(self.engine.command("sourcepark", position["frame"]), 2)
                    at_cursor = clean.get("paused") and clean.get("frame") == position["frame"]
                    reuse = (clean.get("parked") and (clean.get("seeking") or at_cursor) and clean.get("fork_port") == -1
                             and clean.get("edited_port") == -1 and clean.get("retained_fork_port") == -1)
                except (OSError, ValueError):
                    pass
            if reuse:
                self.park_engine(position, source_arrival=True)
            else:
                self.active = None
                self.arrival = self.restore_request = None
                self.hosted = self.play_on_show = False
                self.engine.stop()
            self.open_version(identity, True, frame)
        except (OSError, ValueError) as exc:
            if replace and self.active and self.active[0].get("asset") != asset:
                # A failed reload must not park the superseded tape as a new draft on exit.
                self.active = self.arrival = self.restore_request = None
                self.engine.stop()
            raise ValueError(f'Saved “{title}”. Could not open the variation: {exc}') from exc
        return identity

    def open_version(self, identity, practice, frame=None):
        rows = self.all_rows()
        row = rows.get(identity)
        if not row:
            raise ValueError("This version is no longer in the library.")
        selected = rows.get(self.selected_id)
        if selected and row.get("root_id", identity) != selected.get(
            "root_id", selected["id"]
        ):
            raise ValueError("Choose a version of this situation.")
        cue = self.version_cue(row, frame)
        if practice:
            # Variations have their own saved playhead and fighter, just like
            # imported situations. Only an explicit frame overrides that cursor.
            self.enter(identity, cue if frame is not None else None, paused=True)
        else:
            if self.hosted and self.engine.running():
                self.park_current()
                self.trim_parked()
            self.selected_id = identity
            self.use_settings(row)
            # Deliberately choosing a version cues its clean recording. It is
            # independent of the parked position of a local practice attempt.
            self.workspace.update(
                row, "preview", {"frame": cue, "playing": False, "loaded": False}
            )
            self.save_prefs()

    @staticmethod
    def remove_recording_directory(directory):
        # Windows can briefly deny deletion while a background fidelity read
        # or a retiring preview still has a recording file open.
        deadline = time.monotonic() + 2
        while True:
            try:
                shutil.rmtree(directory)
                return
            except OSError as exc:
                if getattr(exc, "winerror", None) not in (32, 33) or time.monotonic() >= deadline:
                    raise
                time.sleep(0.05)

    def rename_version(self, identity, title):
        row = self.personal.get(identity)
        if identity != self.selected_id or not row or row.get("kind") != "version":
            raise ValueError("Select the saved variation you want to rename.")
        self.rename_situation(identity, title)

    def rename_situation(self, identity, title):
        row = self.all_rows().get(identity)
        if not row:
            raise ValueError("This situation is no longer in the library.")
        title = title.strip() if isinstance(title, str) else ""
        if not title:
            raise ValueError("Enter a name.")
        if identity in self.personal:
            if title == row["title"]:
                return
            personal = {**self.personal, identity: dict(self.personal[identity], title=title)}
            write_json(self.data / "situations.json", personal)
            self.personal = personal
        else:
            if title == row["custom_title"]:
                return
            self.save_library_layout(titles={**self.library_layout["titles"], identity: title})
        if self.active and self.active[0]["id"] == identity:
            self.active = (dict(self.active[0], title=title), *self.active[1:])

    def remove_saved(self, identity, *, expected_kind=None):
        removed = self.personal.get(identity)
        if not removed or removed.get("kind") not in ("version", "custom", "replay"):
            raise ValueError("Only saved situations and variations can be deleted.")
        if expected_kind and (removed["kind"] != expected_kind or self.selected_id != identity):
            raise ValueError("The selected recording changed. Choose it again before deleting.")

        rows = self.all_rows()
        root = removed.get("root_id", identity)
        parent = removed.get("parent_id")
        if parent not in rows or parent == identity:
            parent = root if root != identity and root in rows else None
        # Resolve any staged parent cursor before deleting its commit record.
        self.workspace.finish_publications()
        if parent:
            self.recover_published_draft(rows[parent], [removed])
        # Every saved variation owns a full timeline. Only its place in the
        # family tree changes when an intermediate version is removed.
        personal = self.personal.copy()
        del personal[identity]
        for key, row in personal.items():
            if row.get("parent_id") == identity and row.get("root_id") == root:
                personal[key] = dict(row, parent_id=parent)
        write_json(self.data / "situations.json", personal)
        self.personal = personal

        # The catalog is now committed. Select a surviving row before any
        # cleanup that can fail, and report cleanup failures independently.
        active_removed = self.active and self.active[0]["id"] == identity
        if identity == self.selected_id:
            rows = self.all_rows()
            family = self.version_family(rows, removed)
            self.selected_id = parent or (family[0]["id"] if family else next(
                (key for key, row in rows.items() if not row.get("hidden")), None))
            if self.selected_id and (active_removed or not self.engine.running()):
                self.use_settings(rows[self.selected_id])

        failures = []
        def clean(name, operation, *args, **kwargs):
            try:
                operation(*args, **kwargs)
                return True
            except (OSError, ValueError):
                failures.append(name)
                return False

        engines = []
        if active_removed and self.selected_id and self.supports_tape_switch():
            try:
                active_removed = not self.switch_running_tape(rows[self.selected_id], paused=True, remember=False)
            except (OSError, ValueError):
                # The catalog change already committed. Retire the removed
                # game and let the desk open its surviving selection normally.
                active_removed = True
        if active_removed:
            engines.append(self.engine)
            self.engine = Engine(self.data)
            self.active = None
            self.hosted = self.play_on_show = False
            self.arrival = self.restore_request = None
        parked = self.parked.pop(identity, None)
        if parked:
            engines.append(parked["engine"])
        for engine in engines:
            if not clean("the old game", engine.stop) and engine.running():
                # Keep ownership for the normal session shutdown retry.
                self.parked[identity] = {"engine": engine}
        self.prefs["situation_settings"].pop(identity, None)
        self.prefs.get("weights", {}).pop(identity, None)
        clean("preferences", self.save_prefs)
        clean("saved position", self.workspace.discard, identity)
        checkpoints = state_directory(self.data, identity)
        if checkpoints.is_dir():
            if self.supports_tape_switch():
                clean("pending saved game states", lambda: self.engine.wait_ack(self.engine.command("flushstates"), 30))
            clean("saved game states", self.remove_recording_directory, checkpoints)
        if identity in self.notes:
            del self.notes[identity]
            clean("saved notes", write_json, self.data / "notes.json", self.notes)
        membership = self.library_layout["membership"]
        if (identity == root and root in membership and
                not any(row.get("root_id") == root for row in personal.values())):
            clean("folder assignment", self.save_library_layout,
                  membership={key: folder for key, folder in membership.items() if key != root})
        slots = self.slots_dir(removed)
        if identity and Path(identity).name == identity and identity not in (".", "..") and slots.exists():
            clean("recording slots", shutil.rmtree, slots)
        asset = removed.get("asset")
        if (asset and len(asset) == 32 and all(c in "0123456789abcdef" for c in asset)
                and not any(row.get("asset") == asset for row in personal.values())):
            directory = self.data / "authored" / asset
            if directory.exists():
                clean("recording files", self.remove_recording_directory, directory)
        return ", ".join(failures)

    def command(self, action, **params):
        with self.lock:
            # A controller retry can arrive between UI polls. Resolve it
            # before another action can capture or edit the outgoing attempt.
            if (action in ("retry", "seek", "step", "backstep", "framemode", "pause", "resume")
                    and self.hosted and self.arrival):
                # A queued shortcut from the previous selection must not
                # redirect an invisible startup seek or play past its cue.
                return self.snapshot()
            if (action in ("save_version", "save_changes", "save", "percent", "checkpoint", "control", "record",
                           "practice", "reload_corrections")
                    and self.hosted and self.active and self.engine.running()):
                self.finish_recorded_retry(self.engine.poll())
            target = None
            if params.pop("target", None) == "game":
                if not self.active or not self.engine.running():
                    raise ValueError("The game has closed.")
                target = self.active[0]
            if action == "scan":
                self.edit_replay_folders(params)
                self.scan_async()
            elif action == "export_situation":
                count = situation_file.export_situation(self, params["id"], params["path"])
                return dict(self.snapshot(), exported_count=count)
            elif action == "open_replay":
                return self.command("select", id=self.open_replay(params["path"]))
            elif action == "mark_moment":
                mark = self.mark_moment(params["id"], params["frame"])
                return dict(self.snapshot(), marked_moment={"id": mark["id"], "title": mark["title"]})
            elif action == "select":
                target = self.all_rows().get(params["id"])
                if not target:
                    raise ValueError("This situation is no longer in the library.")
                if self.selected_id != target["id"]:
                    self.selected_id = target["id"]
                    if not self.engine.running():
                        self.use_settings(target)
                    self.save_prefs()
            elif action == "notes":
                identity, text = params["id"], params["text"]
                if identity not in self.all_rows() or not isinstance(text, str):
                    raise ValueError("Choose a situation for this note.")
                updated = {**self.notes, identity: text}
                write_json(self.data / "notes.json", updated)
                self.notes = updated
            elif action == "rename_situation":
                self.rename_situation(params["id"], params["title"])
            elif action in ("create_folder", "rename_folder", "delete_folder"):
                folder = self.change_folder(action, params)
                if action == "create_folder":
                    return dict(self.snapshot(), created_folder_id=folder)
            elif action == "move_situation":
                self.move_situation(params["id"], params["folder_id"])
            elif action == "set_bookmark_hidden":
                self.set_bookmark_hidden(params["id"], params["hidden"])
            elif action == "clip_range":
                row = self.all_rows().get(params.get("id", target["id"] if target else self.selected_id))
                if target and (not row or target["id"] != row["id"]):
                    raise ValueError("The active practice situation has changed.")
                self.set_clip_range(row, params["start"], params["end"])
            elif action == "new":
                p = params
                title = p["title"].strip()
                if (
                    not title
                    or p["stage"] not in slp.STAGES.values()
                    or any(
                        p[key] not in slp.CHARACTERS for key in ("player", "opponent")
                    )
                ):
                    raise ValueError("Choose a title, stage and two fighters.")
                row = self.make_row(
                    uuid.uuid4().hex,
                    title,
                    p["player"],
                    p["opponent"],
                    p["stage"],
                    p.get("notes", ""),
                )
                self.personal[row["id"]] = row
                self.store_rows()
                self.command("select", id=row["id"])
            elif action == "save":
                title = params["title"].strip()
                if not title:
                    raise ValueError("Give this situation a name.")
                self.keep(title, params.get("notes", ""), target)
            elif action in ("recording_matrix", "opponent_matrix", "pair_recordings"):
                if params.get("id") != self.selected_id:
                    raise ValueError("The selected situation has changed.")
                row = self.selection()
                if action in ("recording_matrix", "opponent_matrix"):
                    self.recording_matrix(row)
                else:
                    frame = params.get("frame")
                    if frame is not None and type(frame) is not int:
                        raise ValueError("Choose a valid playback frame.")
                    identity = self.save_recording_pair(row, params.get("sources"), str(params.get("title") or ""))
                    saved = dict(id=identity, title=self.personal[identity]["title"])
                    # The catalog has committed. Retrying playback must only open this row.
                    try:
                        self.open_version(identity, True, frame)
                    except (OSError, ValueError) as exc:
                        saved["open_error"] = str(exc) or "The game could not open."
                    self.recording_matrix(row)
                    return dict(self.snapshot(), saved_pair=saved)
            elif action == "save_changes":
                row = self.personal.get(params.get("id"))
                if (not row or row["kind"] != "version" or self.selected_id != row["id"]
                        or not target or target["id"] != row["id"] or target.get("asset") != row.get("asset")
                        or params.get("asset") != row.get("asset") or params.get("pid") != self.engine.proc.pid):
                    raise ValueError("The active variation changed. Select the variation you want to save.")
                self.save_version(row, row["title"], replace=True)
            elif action == "save_version":
                self.save_version(
                    target or self.selection(),
                    str(params.get("title", "")).strip(),
                    params.get("frame"),
                )
            elif action == "version":
                self.open_version(
                    params["id"],
                    params.get("practice", self.hosted),
                    params.get("frame"),
                )
            elif action == "rename_version":
                self.rename_version(params["id"], params["title"])
            elif action == "delete":
                incomplete = self.remove_saved(params["id"], expected_kind=params.get("expected_kind"))
                state = self.snapshot()
                if incomplete:
                    state["delete_warning"] = f"Recording deleted. Cleanup is incomplete for {incomplete}."
                return state
            elif action == "settings":
                self.edit_settings(params)
            elif action == "input_window":
                self.change_input_window(params)
            elif action in ("enter", "switch"):
                self.enter(
                    params.get("id", self.selected_id),
                    params.get("frame"),
                    params.get("paused", False),
                    preview=params.get("preview"),
                )
            elif action == "presented":
                if (
                    self.hosted
                    and self.play_on_show
                    and self.engine.running()
                    and self.engine.proc.pid == params["pid"]
                    and self.active and self.active[0]["id"] == params.get("situation_id")
                    and self.presentation_ack == params.get("presentation_ack")
                ):
                    self.play_on_show = False
                    self.engine.command("play")
            elif action == "leave":
                self.park_current()
                self.trim_parked()
                self.hosted = self.play_on_show = False
                self.presentation_ack = 0
            elif action == "reload_corrections":
                self.reload_corrections(params)
            elif action == "practice" and self.hosted:
                self.restart_practice(params)
            elif action in ("practice", "watch"):
                if self.hosted and self.active:
                    row = target or self.selection()
                    self.engine.stop()
                    self.active = None
                    self.open(False, row, hosted=True)
                else:
                    self.open(action == "practice", target)
            elif action == "stop":
                self.engine.stop()
                self.active = None
                if self.selected_id in self.all_rows():
                    self.use_settings(self.selection())
            elif action == "control":
                self.control(params["port"])
            elif action == "replay_input":
                self.set_replay_input(params)
            elif action == "record":
                if not self.engine.running():
                    self.open(False)
                    self.engine.wait_ack(self.engine.seq, 30)
                if self.engine.poll().get("seeking"):
                    raise ValueError(
                        "Wait for the game to reach the selected frame before recording."
                    )
                port = int(params.get("port", self.settings["port"]))
                self.engine.wait_ack(self.engine.command("recordport", port))
                self.recording_port = port
                self.branch_modified = True
            elif action in ("finish_record", "cancel_record"):
                self.engine.wait_ack(self.engine.command("stoprecord" if action == "finish_record" else "cancelrecord"))
            elif action == "clear_slot":
                self.practice_target(params)
                slot = params["slot"]
                if type(slot) is not int or slot not in range(1, 7):
                    raise ValueError("Choose a loop from 1 to 6.")
                before = self.engine.poll()
                self.engine.wait_ack(self.engine.command("clearslot", slot))
                self.engine.persist_slots()
                mode = self.settings["opponent_mode"]
                # A rewound attempt can still depend on its selected loop
                # even though the response is not active at this cursor.
                chosen = before.get("response_slot") or before.get("response_history", {}).get("slot")
                if (mode == "recorded" and self.settings["slot"] == slot
                        or mode == "random" and (chosen == slot or not self.slot_lengths(self.active[0]))):
                    self.edit_settings({"opponent_mode": "original"})
            elif action == "edit_port":
                # Queued panel navigation can arrive after the previous native game closes.
                if (self.active and self.engine.running() and self.active[0]["id"] == params.get("owner")
                        and self.engine.proc.pid == params.get("pid")):
                    port = params.get("port")
                    occupied = {p["port"] for p in self.active[4]["players"]}
                    if type(port) is not int or (port != -1 and port not in occupied):
                        raise ValueError("Choose one of the fighters for the input editor.")
                    self.engine.wait_ack(self.engine.command("editport", port))
            elif action == "literal_pad":
                self.paused_edit_target(params)
                self.engine.wait_ack(self.engine.command("literalpad", int(bool(params["enabled"]))))
            elif action in ("edit_inputs", "release_input", "patch_inputs"):
                self.edit_frame_input(action, params)
            elif action == "discard_inputs":
                self.discard_inputs(params)
            elif action == "checkpoint":
                self.engine.wait_ack(self.engine.command("save"))
            elif action == "restore_checkpoint":
                self.request_restore("loadcheckpoint")
            elif action == "takeover":
                if not self.engine.running():
                    self.open(True)
                else:
                    self.control(params.get("port", self.settings["port"]))
            elif action == "seek":
                frame = int(params["frame"])
                if not self.engine.running():
                    self.open(False)
                self.request_restore("inspectframe" if self.hosted else "seek", frame)
            elif action == "percent":
                port, value = int(params["port"]), int(params["value"])
                if port not in range(4) or value not in range(1000):
                    raise ValueError(
                        "Set damage from 0 to 999 for an occupied fighter."
                    )
                result = self.engine.wait_ack(
                    self.engine.command("percent", port, value)
                )
                self.branch_modified = True
                self.last_damage[port] = (result["frame"], value)
            elif action == "weight":
                slot, value = int(params["slot"]), int(params["value"])
                if slot not in range(1, 7) or not 0 <= value <= 100:
                    raise ValueError("Use a slot weight from 0 to 100.")
                pref = self.prefs.setdefault("weights", {}).setdefault(
                    self.active[0]["id"]
                    if self.active and self.engine.running()
                    else self.selection()["id"],
                    {},
                )
                pref[str(slot)] = value
                self.save_prefs()
                if self.engine.running():
                    self.engine.command("weight", slot, value)
            elif action == "retry":
                self.request_restore("retry")
            elif action in ("pause", "resume", "step", "backstep", "framemode"):
                self.play_on_show = False
                sent = self.engine.command("play" if action == "resume" else action)
                if self.hosted and action in ("pause", "resume") and self.restore_request:
                    self.restore_request.update(resume=action == "resume", ack=sent)
                    self.presentation_ack = sent
            else:
                raise ValueError(f"Unknown action: {action}")
            if self.hosted and action in (
                "watch",
                "practice",
                "reload_corrections",
                "seek",
                "retry",
                "control",
            ):
                self.presentation_ack = self.engine.seq
            return self.snapshot()

    def close(self):
        with self.lock:
            self.scan_request = None
            self.preload_cancel.set()
            if self.poster_cache:
                self.poster_cache.close()
            try:
                if self.hosted and self.engine.running():
                    self.park_current()
            finally:
                self.engine.stop()
                for warm in self.parked.values():
                    warm["engine"].stop()
                self.parked.clear()
        scanner = self.scan_thread
        if scanner and scanner is not threading.current_thread():
            scanner.join()


Session = LabSession
