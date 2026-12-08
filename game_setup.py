"""Select and verify the user's retail game disc for the standalone Windows player."""

import hashlib
import os
import queue
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk

from engine_session import Engine, read_json, write_json

RETAIL_BYTES = 1459978240
RETAIL_SHA1 = "d4e70c064cc714ba8400a849cf299dbd1aa326fc"


def profile_directory():
    return Path(os.environ.get("MELEE_LAB_DATA") or
                Path(os.environ.get("LOCALAPPDATA", Path.home() / ".local/share")) / "MeleeTrainingLab")


def signature(stat):
    return [stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns, stat.st_dev, stat.st_ino]


def path_signature(path):
    # Windows exposes different metadata through stat(path) and fstat(handle).
    # Reopen the path so this also detects a different file replacing the original.
    with path.open("rb") as current:
        return signature(os.fstat(current.fileno()))


def verify_iso(path):
    path = Path(path).resolve()
    with path.open("rb") as stream:
        before = os.fstat(stream.fileno())
        if stream.read(8) != b"GALE01\x00\x02" or before.st_size != RETAIL_BYTES:
            raise ValueError("Choose an unmodified US Melee 1.02 ISO.")
        stream.seek(0)
        digest = hashlib.sha1()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
        if digest.hexdigest() != RETAIL_SHA1:
            raise ValueError("This disc differs from retail US Melee 1.02. Choose an unmodified ISO.")
        if (signature(before) != signature(os.fstat(stream.fileno())) or
                signature(before) != path_signature(path)):
            raise ValueError("The ISO changed during verification. Choose it again.")
    return {"path": str(path), "sha1": RETAIL_SHA1, "file": signature(before)}


def saved_iso(receipt):
    if not isinstance(receipt, dict) or receipt.get("sha1") != RETAIL_SHA1:
        return None
    try:
        path = Path(receipt["path"])
        if path.is_absolute() and path_signature(path) == receipt["file"]:
            return path
    except (OSError, KeyError, TypeError, ValueError):
        pass
    return None


def has_retail_engine():
    executable, _ = Engine.runtime()
    return (executable.parent / "retail-runtime.json").is_file()


def select_iso(root, receipt_file, *, initial=False):
    """Run a responsive setup window before creating any native session."""
    dialog = tk.Toplevel(root)
    dialog.title("Melee Training Lab")
    dialog.resizable(False, False)
    if not initial:
        dialog.transient(root)
    frame = ttk.Frame(dialog, padding=24)
    frame.grid()
    ttk.Label(frame, text="Choose your Melee disc", font=("Segoe UI", 17, "bold")).grid(sticky="w")
    ttk.Label(frame, text="Select your US Melee 1.02 ISO. The trainer reads it where it is.",
              wraplength=425).grid(sticky="w", pady=(8, 16))
    status = tk.StringVar()
    messages = queue.Queue()
    result = []
    receipt = read_json(receipt_file, {})
    old_path = receipt.get("path") if isinstance(receipt, dict) else None

    def check():
        try:
            value = messages.get_nowait()
        except queue.Empty:
            dialog.after(80, check)
            return
        if isinstance(value, str):
            status.set(value)
            button.state(["!disabled"])
            return
        try:
            receipt_file.parent.mkdir(parents=True, exist_ok=True)
            write_json(receipt_file, value)
        except OSError as exc:
            status.set(f"Could not save your game location. {exc}")
            button.state(["!disabled"])
            return
        result.append(value["path"])
        dialog.destroy()

    def choose():
        directory = Path(old_path).parent if isinstance(old_path, str) else None
        path = filedialog.askopenfilename(parent=dialog, title="Select your Melee ISO",
                                          filetypes=[("Melee disc image", "*.iso *.gcm"), ("All files", "*.*")],
                                          initialdir=str(directory) if directory and directory.is_dir() else None)
        if not path:
            return
        button.state(["disabled"])
        status.set("Checking the disc…")

        def verify():
            try:
                messages.put(verify_iso(path))
            except (OSError, ValueError) as exc:
                messages.put(str(exc))
        threading.Thread(target=verify, daemon=True).start()
        dialog.after(80, check)

    button = ttk.Button(frame, text="Choose ISO…", command=choose)
    button.grid(sticky="w")
    ttk.Label(frame, textvariable=status, wraplength=425).grid(sticky="w", pady=(8, 0))
    dialog.bind("<Escape>", lambda _: dialog.destroy())
    dialog.grab_set()
    button.focus_set()
    root.wait_window(dialog)
    if result:
        os.environ["MELEE_LAB_DISC"] = result[0]
    return bool(result)


def prepare_game(root):
    if not has_retail_engine():
        return True  # The private legacy build locates its disc beside its engine.
    receipt_file = profile_directory() / "game-disc.json"
    disc = saved_iso(read_json(receipt_file, {}))
    if disc:
        os.environ["MELEE_LAB_DISC"] = str(disc)
        return True
    root.withdraw()
    ready = select_iso(root, receipt_file, initial=True)
    if ready:
        root.deiconify()
    return ready
