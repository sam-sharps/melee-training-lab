"""Own one native Melee process, its controller timeline and its command stream."""

import csv
import json
import os
import shutil
import subprocess
import sys
import threading
import time
import uuid
from pathlib import Path

from game_states import TAPE_FILES, describe


if os.name == "nt":
    import ctypes
    from ctypes import wintypes

    _kernel = ctypes.WinDLL("kernel32")
    _kernel.OpenEventW.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.LPCWSTR)
    _kernel.OpenEventW.restype = wintypes.HANDLE
    _kernel.SetEvent.argtypes = _kernel.CloseHandle.argtypes = (wintypes.HANDLE,)


def wake_parked_engine(pid):
    # The command file is authoritative. Older engines simply poll for it.
    if os.name == "nt":
        event = _kernel.OpenEventW(0x0002, False, f"Local\\MeleeTrainingLab.Command.{pid}")
        if event:
            try:
                _kernel.SetEvent(event)
            finally:
                _kernel.CloseHandle(event)


def read_json(path, fallback):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        return fallback


def write_json(path, value):
    path = Path(path)
    temp = path.with_name(path.name + "." + uuid.uuid4().hex + ".tmp")
    temp.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(temp, path)


def profile_directory():
    if override := os.environ.get("MELEE_LAB_DATA"):
        return Path(override)
    if sys.platform == "darwin":
        return Path.home() / "Library" / "Application Support" / "MeleeTrainingLab"
    return Path(os.environ.get("LOCALAPPDATA", Path.home() / ".local/share")) / "MeleeTrainingLab"


def native_display_supported():
    return sys.platform in ("darwin", "win32")


class Engine:
    # Parked engines still need their files when the user returns to a situation.
    _running_directories = set()
    _prune_lock = threading.Lock()
    # App-owned native processes expose their shared picture in the original session folder.
    surface_files = {}

    def __init__(self, data):
        self.data = Path(data)
        self.proc = None
        self.launch_directory = None
        self.directory = None
        self.slot_dir = None
        self.seq = 0
        self.key = None
        self.state_world = None
        self.last_status = {}
        self._read_only_slots = False

    def running(self):
        return self.proc is not None and self.proc.poll() is None

    @staticmethod
    def runtime():
        home = Path(__file__).resolve().parent
        exe = Path(os.environ.get("MELEE_LAB_ENGINE", home / "runtime" / ("melee" if sys.platform == "darwin" else "melee.exe")))
        disc = Path(os.environ.get("MELEE_LAB_DISC", exe.parent / "resources" / "game.iso"))
        return exe, disc

    def stage_tape(self, prepared, slots, setup, human, anchor, end, assist):
        folder = self.data / "sessions" / uuid.uuid4().hex
        folder.mkdir(parents=True)
        for name in TAPE_FILES:
            src = prepared / name
            if src.is_file():
                try:
                    os.link(src, folder / name)
                except OSError:
                    shutil.copyfile(src, folder / name)
        for src in slots.glob("slot*.pad"):
            shutil.copyfile(src, folder / src.name)
        training_controls = setup.get("embedded") and (not setup.get("audit") or setup.get("promotable"))
        lines = [
            f"stage={setup['stage_id']}",
            f"seed={setup.get('seed', 0)}",
            f"human={human}",
            f"online={int(setup.get('slippi_online', False))}",
            f"adapter={int(setup.get('adapter', False))}",
            f"promotable={int(setup.get('promotable', False))}",
            f"training_controls={int(bool(training_controls))}",
            f"hold_arrival={int(bool(setup.get('hold_arrival')))}",
            "live_port=0",
            f"assist={int(setup.get('assist', assist))}",
            f"start={anchor}",
            f"end={end}",
        ]
        if setup.get("frozen_stadium") is not None:
            lines.append(f"frozen_stadium={int(setup['frozen_stadium'])}")
        for p in setup["players"]:
            lines.append(
                "player={},{},{},{}".format(
                    p["port"],
                    p["character_id"],
                    p.get("costume", 0),
                    p.get("stocks", 4),
                )
            )
        for spawn in setup.get("spawns", []):
            lines.append("spawn={},{},{},{}".format(*spawn))
        (folder / "setup.txt").write_text("\n".join(lines) + "\n", encoding="ascii")
        (folder / "commands.txt").touch()
        descriptor = setup.get("state_files")
        if descriptor:
            world, state_file = descriptor
            if "warm_point" in setup:
                (folder / "warm-point.txt").write_text(f"{setup['warm_point']}\n", encoding="ascii")
            for name, value in (("state-world.txt", world), ("state-cache.txt", str(state_file.resolve())),
                                ("branch-points.txt", "\n".join(map(str, setup.get("branch_points", ()))))):
                (folder / name).write_text(value + "\n", encoding="utf-8")
        return folder

    def state_files(self, key, prepared, setup, assist, *, draft=False):
        return describe(self.data, key, prepared, setup, assist, *self.runtime(), draft=draft)

    def switch_tape(self, key, prepared, slots, setup, human, frame, end, assist):
        folder = self.stage_tape(prepared, slots, setup, human, frame, end, assist)
        outgoing = self.directory
        request = outgoing / "next-tape.txt"
        temp = request.with_suffix(".tmp")
        temp.write_text(str(folder.resolve()) + "\n", encoding="utf-8")
        os.replace(temp, request)
        seq = self.command("switchtape", frame, human)
        deadline = time.monotonic() + 12
        retries = 0
        while self.running() and time.monotonic() < deadline:
            state = read_json(folder / "status.json", {})
            if state.get("ack", -1) >= seq:
                self._running_directories.add(folder)
                if outgoing != self.launch_directory:
                    self._running_directories.discard(outgoing)
                self.directory, self.key, self.slot_dir = folder, key, slots
                self.last_status = state
                self._prune_sessions()
                return state
            old = self.poll()
            if old.get("ack", 0) >= seq and old.get("error"):
                if retries < 3 and old["error"] == "Checkpoint unavailable during a stage load; retry the seek":
                    retries += 1
                    time.sleep(.015 * retries)
                    seq = self.command("switchtape", frame, human)
                    continue
                raise ValueError(old["error"])
            time.sleep(.003)
        # Do not send more commands to an ambiguous command stream.
        self.stop()
        raise ValueError("The game did not confirm the new recording.")

    def launch(self, key, prepared, slots, setup, human, anchor, end, assist=False):
        exe, disc = self.runtime()
        if not exe.is_file() or not disc.is_file():
            raise ValueError("The native game or its disc is missing from the trainer installation.")
        self.stop()
        self.seq = 0
        self.last_status = {}
        folder = self.stage_tape(prepared, slots, setup, human, anchor, end, assist)
        self.state_world = setup["state_files"][0] if setup.get("state_files") else None
        self.directory, self.key, self.slot_dir = folder, key, slots
        self._read_only_slots = bool(setup.get("preview") or setup.get("poster_job"))
        profile = self.data / "game-profile"
        profile.mkdir(exist_ok=True)
        if os.name == "nt":
            prior = Path(os.environ["APPDATA"]) / "native-melee-stage-builder"
            for src in prior.glob("*.controller"):
                dest = profile / src.name
                if not dest.exists():
                    shutil.copyfile(src, dest)
        env = {k: v for k, v in os.environ.items() if not k.startswith("MELEE_")}
        env.update(
            MELEE_LAB_DIR=str(folder),
            MELEE_USER_DIR=str(profile),
            MELEE_BOOT_SCENE="vs",
            MELEE_SEED=str(setup.get("seed", 0)),
            MELEE_UCF=str(
                int(any(p.get("ucf_cardinals", True) for p in setup["players"]))
            ),
            SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1",
        )
        launch_options = {}
        if setup.get("embedded"):
            env.update(MELEE_LAB_EMBEDDED="1", MELEE_FLIGHT_RECORDER="0", MELEE_PREWARM="0")
            if sys.platform == "darwin":
                env["SDL_MAC_BACKGROUND_APP"] = "1"
                if not setup.get("poster_job") or setup.get("promotable"):
                    env["MELEE_LAB_SURFACE"] = str((folder / "game-surface.rgb").resolve())
        if setup.get("poster_job"):
            env["MELEE_LAB_POSTERS"] = "1"
            if setup.get("scrub_worker") and not setup.get("preview"):
                env["MELEE_PIPELINE_SYNC"] = "1"
        if os.name == "nt":
            # Prevent a console from flashing during each new render process.
            flags = subprocess.CREATE_NO_WINDOW
            if setup.get("audit") and not setup.get("preview"):
                flags |= subprocess.BELOW_NORMAL_PRIORITY_CLASS
                if not setup.get("embedded"):
                    startup = subprocess.STARTUPINFO()
                    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                    startup.wShowWindow = 4  # SW_SHOWNOACTIVATE
                    launch_options["startupinfo"] = startup
            launch_options["creationflags"] = flags
        if setup.get("promotable"):
            # Only the focused practice renderer may claim the raw USB handle.
            # SDL's GameCube backend must also stay off for this process.
            env.update(MELEE_GC_ADAPTER="0", SDL_JOYSTICK_HIDAPI_GAMECUBE="0")
        elif setup.get("adapter"):
            env["MELEE_GC_ADAPTER"] = "1"
        elif setup.get("audit"):
            env.update(MELEE_GC_ADAPTER="0", SDL_JOYSTICK_HIDAPI_GAMECUBE="0")
        with (folder / "runtime.log").open("wb") as log:
            self.proc = subprocess.Popen(
                [str(exe), "--no-card", str(disc)],
                cwd=exe.parent,
                env=env,
                stdout=log,
                stderr=subprocess.STDOUT,
                **launch_options,
            )
        if "MELEE_LAB_SURFACE" in env:
            self.surface_files[self.proc.pid] = Path(env["MELEE_LAB_SURFACE"])
        self.launch_directory = folder
        self._running_directories.add(folder)
        self._prune_sessions()

    def _prune_sessions(self):
        folder = self.directory
        # Keep a few recent diagnostic logs and samples, not a full match for each visit.
        # The foreground and background loaders can finish simultaneously.
        # A loader already cleaning up these folders will take care of both.
        if self._prune_lock.acquire(blocking=False):
            try:
                old = sorted(folder.parent.iterdir(), key=lambda x: x.stat().st_mtime, reverse=True)[12:]
                for item in old:
                    if item.is_dir() and len(item.name) == 32 and item not in self._running_directories:
                        shutil.rmtree(item, ignore_errors=True)
            finally:
                self._prune_lock.release()

    def command(self, verb, value=None, second=None):
        arguments = tuple(v for v in (value, second) if v is not None)
        return self.command_batch([(verb, *arguments)])

    def command_batch(self, commands):
        """Publish related commands together, before the next simulation tick."""
        if not self.running():
            raise ValueError("Open the situation in practice first.")
        lines = []
        for verb, *arguments in commands:
            sequence = self.seq + len(lines) + 1
            args = "".join(f" {int(v)}" for v in arguments)
            lines.append(f"{sequence} {verb}{args}\n")
        with (self.directory / "commands.txt").open("ab") as stream:
            stream.write("".join(lines).encode("ascii"))
        self.seq += len(lines)
        if os.name == "nt" and self.proc is not None:
            wake_parked_engine(self.proc.pid)
        return self.seq

    def poll(self):
        if self.directory:
            self.last_status = read_json(
                self.directory / "status.json", self.last_status
            )
        return self.last_status.copy()

    def poll_ack(self, seq, timeout):
        start = time.monotonic()
        deadline = start + timeout
        while self.running() and time.monotonic() < deadline:
            status = self.poll()
            if int(status.get("ack", 0)) >= seq:
                return status
            # A ready engine checks its command stream every 5–10 ms. A
            # short handoff should not incur a full extra pair of video frames.
            time.sleep(0.005 if time.monotonic() - start < .1 else .035)
        return None

    def wait_ack(self, seq, timeout=12):
        status = self.poll_ack(seq, timeout)
        if status is not None:
            if status.get("error"):
                raise ValueError(status["error"])
            return status
        raise ValueError(
            "The game has not confirmed this action. Check its status and try again."
        )

    def persist_slots(self):
        if self.directory and self.slot_dir and not self._read_only_slots:
            self.slot_dir.mkdir(parents=True, exist_ok=True)
            for src in self.directory.glob("slot*.pad"):
                dest = self.slot_dir / src.name
                tmp = dest.with_suffix(".tmp")
                shutil.copyfile(src, tmp)
                os.replace(tmp, dest)

    def _install_slots(self, slot_dir):
        for i in range(1, 7):
            name = f"slot{i}.pad"
            incoming = slot_dir / name
            dest = self.directory / name
            if incoming.is_file():
                tmp = dest.with_suffix(".new")
                shutil.copyfile(incoming, tmp)
                os.replace(tmp, dest)
            else:
                dest.unlink(missing_ok=True)

    def promote(self, key, slot_dir, use_wii_u, commands=()):
        """Acquire a foreground preview for practice at its next input boundary."""
        state = self.poll()
        if not self.running() or not state.get("promotable") or state.get("seeking"):
            raise ValueError("The preview is still loading or cannot enter practice.")
        self._install_slots(slot_dir)
        batch = [("promote", int(use_wii_u)), ("reloadslots",), *commands]
        state = self.wait_ack(self.command_batch(batch))
        if state.get("promotion_frame") is None:
            raise ValueError("The native preview did not confirm practice mode.")
        self.slot_dir = slot_dir
        self.key = key
        self._read_only_slots = False
        return state

    def rebind_slots(self, key, slot_dir):
        self.wait_ack(self.command("pause"))
        self.wait_ack(self.command("cancelrecord"))
        self.persist_slots()
        self._install_slots(slot_dir)
        self.wait_ack(self.command("reloadslots"))
        self.slot_dir = slot_dir
        self.key = key

    def stop(self):
        if self.running():
            try:
                if self.poll().get("recording"):
                    self.wait_ack(self.command("cancelrecord"), 2)
                self.persist_slots()
            finally:
                self.proc.terminate()
                try:
                    self.proc.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    self.proc.kill()
                    self.proc.wait()
        if self.proc is not None:
            path = self.surface_files.pop(self.proc.pid, None)
            if path:
                path.unlink(missing_ok=True)
        self.key = None
        self._running_directories.discard(self.directory)
        self._running_directories.discard(self.launch_directory)
        self.launch_directory = None

    def last_fighters(self):
        if not self.directory:
            return []
        try:
            with (self.directory / "live.csv").open("rb") as stream:
                header = stream.readline().decode("ascii").strip().split(",")
                pos = stream.tell()
                stream.seek(0, 2)
                start = max(pos, stream.tell() - 2048)
                stream.seek(start)
                if start > pos:
                    stream.readline()  # The bounded tail may start inside a record.
                rows = stream.read().decode("ascii").splitlines()
            fighters = {}
            for row in csv.DictReader(rows, fieldnames=header):
                if (
                    row.get("frame", "").lstrip("-").isdigit()
                    and row.get("port", "").isdigit()
                    and all(row.values())
                ):
                    fighters[int(row["port"])] = row
            return list(fighters.values())
        except (OSError, UnicodeError, ValueError):
            return []
