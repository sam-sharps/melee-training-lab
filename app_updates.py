"""Discover and install stable desktop releases from the project's GitHub repository."""
from __future__ import annotations

import base64
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import queue
import re
import ssl
import subprocess
import sys
import tempfile
import threading
import time
from urllib.request import Request, urlopen

from app_version import VERSION

REPOSITORY = "sam-sharps/melee-training-lab"
LATEST = f"https://api.github.com/repos/{REPOSITORY}/releases/latest"
ASSETS = {"win32": "MeleeTrainingLab-Setup.exe", "darwin": "MeleeTrainingLab-macOS-arm64.zip"}
CHECK_INTERVAL_MS = 6 * 60 * 60 * 1000


def version_tuple(version):
    if not isinstance(version, str) or not re.fullmatch(r"(?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*)){2}", version):
        raise ValueError("The release has an unrecognized version.")
    return tuple(map(int, version.split(".")))


@dataclass(frozen=True)
class Release:
    version: str
    asset: str
    size: int
    sha256: str

    @property
    def url(self):
        return f"https://github.com/{REPOSITORY}/releases/download/v{self.version}/{self.asset}"


def newer_release(info, installed, platform):
    if info.get("draft") or info.get("prerelease"):
        return None
    tag = info.get("tag_name", "")
    if not tag.startswith("v"):
        raise ValueError("The release has an unrecognized tag.")
    version = tag[1:]
    if version_tuple(version) <= version_tuple(installed):
        return None
    name = ASSETS[platform]
    asset = next((a for a in info.get("assets", []) if a.get("name") == name and a.get("state") == "uploaded"), None)
    if not asset:
        raise ValueError(f"The v{version} release has no {name} download yet.")
    digest = asset.get("digest")
    if digest is None:
        # Older GitHub assets may only have the published sha256sum in the release notes.
        match = re.search(rf"(?im)^([a-f0-9]{{64}})[ \t]+\*?{re.escape(name)}[ \t]*\r?$", info.get("body") or "")
    else:
        match = re.fullmatch(r"sha256:([a-fA-F0-9]{64})", digest)
    if not match:
        raise ValueError(f"The release is missing a valid SHA-256 checksum for {name}.")
    size = asset.get("size")
    if type(size) is not int or size <= 0:
        raise ValueError("The release download has an invalid size.")
    release = Release(version, name, size, match[1].lower())
    if asset.get("browser_download_url") != release.url:
        raise ValueError("The download does not match the tagged GitHub release.")
    return release


def _request(url):
    request = Request(url, headers={"User-Agent": f"MeleeTrainingLab/{VERSION}"})
    # The standalone Apple build needs the system CA bundle even on Macs
    # without the Python distribution or Homebrew used on the build machine.
    context = ssl.create_default_context(cafile="/etc/ssl/cert.pem" if sys.platform == "darwin" else None)
    return urlopen(request, context=context, timeout=30)


def check_for_update(installed=VERSION, platform=sys.platform):
    with _request(LATEST) as feed:
        info = json.load(feed)
    return newer_release(info, installed, platform)


def verify_download(path, release):
    with path.open("rb") as stream:
        if os.fstat(stream.fileno()).st_size == release.size:
            if hashlib.file_digest(stream, "sha256").hexdigest() == release.sha256:
                return
    raise ValueError(f"The downloaded {release.asset} did not match the published SHA-256 checksum.")


def download_update(release, cache):
    folder = cache / f"v{release.version}"
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / release.asset
    if target.is_file():
        try:
            verify_download(target, release)
            return target
        except ValueError:
            pass
    with tempfile.NamedTemporaryFile(dir=folder, delete=False, prefix="download-", suffix=".part") as stream:
        temp = Path(stream.name)
    try:
        written = 0
        with _request(release.url) as source, temp.open("wb") as dest:
            while chunk := source.read(256 * 1024):
                written += len(chunk)
                if written > release.size:
                    raise ValueError("The download exceeds the release's published size.")
                dest.write(chunk)
        verify_download(temp, release)
        os.replace(temp, target)
        return target
    finally:
        temp.unlink(missing_ok=True)


def clean_installed_updates(cache, installed):
    if not cache.is_dir():
        return
    stale = time.time() - 2 * 24 * 60 * 60
    for folder in cache.iterdir():
        match = re.fullmatch(r"v(\d+\.\d+\.\d+)", folder.name)
        if not match or folder.is_symlink() or not folder.is_dir():
            continue
        try:
            # Quitting a frozen app can stop its download thread before finally
            # runs. Leave fresh files alone in case another instance owns them.
            for part in folder.glob("download-*.part"):
                if part.lstat().st_mtime < stale:
                    part.unlink(missing_ok=True)
            if version_tuple(match[1]) <= version_tuple(installed):
                for asset in ASSETS.values():
                    (folder / asset).unlink(missing_ok=True)
                folder.rmdir()
        except (OSError, ValueError):
            # Another instance may be downloading or finishing an install.
            continue


_WINDOWS_HANDOFF = r"""
$ErrorActionPreference='Stop'
try {
    $parent = Get-Process -Id $env:MTL_UPDATE_PID -ErrorAction SilentlyContinue
    if ($parent) { $parent.WaitForExit() }
    $dir = Split-Path -LiteralPath $env:MTL_UPDATE_APP
    $options = '/SP- /SILENT /NORESTART /NOCLOSEAPPLICATIONS /DIR="' + $dir + '"'
    $setup = Start-Process -FilePath $env:MTL_UPDATE_SETUP -ArgumentList $options -PassThru -Wait
    if ($setup.ExitCode -ne 0) { throw "The installer exited with code $($setup.ExitCode)." }
    Start-Process -FilePath $env:MTL_UPDATE_APP -WorkingDirectory $dir
} catch {
    Add-Type -AssemblyName System.Windows.Forms
    [void][System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 'Melee Training Lab update')
}
"""


def start_windows_update(installer):
    import ctypes
    shell = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    env = dict(os.environ, MTL_UPDATE_PID=str(os.getpid()), MTL_UPDATE_APP=sys.executable,
               MTL_UPDATE_SETUP=str(installer), PYINSTALLER_RESET_ENVIRONMENT="1")
    # PyInstaller changes the inherited DLL search path. System PowerShell and
    # the installer must use Windows' own libraries.
    ctypes.windll.kernel32.SetDllDirectoryW(None)
    try:
        script = base64.b64encode(_WINDOWS_HANDOFF.encode("utf-16le")).decode("ascii")
        subprocess.Popen([str(shell), "-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden",
                          "-EncodedCommand", script], env=env, cwd=str(installer.parent),
                         creationflags=subprocess.CREATE_NO_WINDOW)
    finally:
        ctypes.windll.kernel32.SetDllDirectoryW(getattr(sys, "_MEIPASS", None))


def prepare_install(release, package):
    # The cached download may have been sitting on disk between app launches.
    verify_download(package, release)
    if sys.platform == "win32":
        return lambda: start_windows_update(package)
    if sys.platform == "darwin":
        from mac_update import prepare_macos_update
        return prepare_macos_update(package, release.version)
    raise ValueError("This platform has no desktop update package.")


class UpdateMenu:
    """All Tk work runs on its own thread; network and verification run off it."""

    def __init__(self, app, menubar):
        import tkinter as tk
        self.app = app
        self.root = app.root
        self.menubar = menubar
        self.cache = app.session.data / "updates"
        self.menu = tk.Menu(menubar, tearoff=False)
        self.menu.add_command(label="Check for updates…", command=self.manual_check)
        self.menu.add_separator()
        self.menu.add_command(label=f"Melee Training Lab v{VERSION}", state="disabled")
        menubar.add_cascade(label="Help", menu=self.menu)
        self.ready_menu = None
        self.release = self.package = None
        self.results = queue.SimpleQueue()
        self.busy = self.manual = False
        self.check_job = self.root.after(1500, self.check)

    def run(self, work):
        self.busy = True

        def background():
            try:
                self.results.put(work())
            except Exception as exc:
                self.results.put(("error", str(exc)))
        threading.Thread(target=background, daemon=True, name="MeleeLabUpdate").start()
        self.root.after(150, self.poll)

    def manual_check(self):
        self.manual = True
        self.check()

    def check(self):
        if self.app.closing or self.busy or self.release:
            return
        if self.check_job is not None:
            self.root.after_cancel(self.check_job)
            self.check_job = None

        def fetch():
            clean_installed_updates(self.cache, VERSION)
            release = check_for_update()
            if release is None:
                return ("current", None)
            self.results.put(("downloading", release))
            return ("ready", (release, download_update(release, self.cache)))
        self.run(fetch)

    def install(self):
        from tkinter import messagebox
        if self.busy or self.app.closing or self.app.form is not None:
            return
        if self.has_edits():
            messagebox.showinfo("Install update", "Save or discard your current edits before restarting.", parent=self.root)
            return
        if messagebox.askyesno("Install update", f"Restart Melee Training Lab to install v{self.release.version}?",
                               parent=self.root):
            self.run(lambda: ("install", prepare_install(self.release, self.package)))

    def has_edits(self):
        engine = self.app.state.get("engine") or {}
        return bool(self.app.pending or self.app.transition or engine.get("modified_attempt") or engine.get("recording"))

    def poll(self):
        from tkinter import messagebox
        if self.app.closing:
            return
        try:
            kind, value = self.results.get_nowait()
        except queue.Empty:
            self.root.after(150, self.poll)
            return
        if kind == "downloading":
            self.menu.entryconfigure(0, label=f"Downloading v{value.version}…", state="disabled")
            self.root.after(150, self.poll)
            return
        self.busy = False
        if kind == "install":
            if self.has_edits():
                messagebox.showinfo("Install update", "Save or discard your current edits before restarting.", parent=self.root)
            else:
                try:
                    value()
                except (OSError, ValueError) as exc:
                    messagebox.showerror("Install update", str(exc), parent=self.root)
                else:
                    self.app.close()
            return
        if kind == "ready":
            import tkinter as tk
            self.release, self.package = value
            label = f"Restart to install v{self.release.version}…"
            self.menu.entryconfigure(0, label=label, command=self.install, state="normal")
            self.ready_menu = tk.Menu(self.menubar, tearoff=False)
            self.ready_menu.add_command(label=label, command=self.install)
            self.menubar.add_cascade(label="Update ready", menu=self.ready_menu)
            if self.manual:
                self.app.notify(f"v{self.release.version} is ready. Choose Update ready to restart and install it.")
        else:
            if kind == "error" and (self.manual or self.release):
                messagebox.showerror("Melee Training Lab updates", value, parent=self.root)
            elif kind == "current" and self.manual:
                messagebox.showinfo("Melee Training Lab updates", f"You’re up to date (v{VERSION}).", parent=self.root)
            if self.ready_menu is not None:
                self.menubar.delete("Update ready")
                self.ready_menu = None
            self.release = self.package = None
            self.menu.entryconfigure(0, label="Check for updates…", command=self.manual_check, state="normal")
            self.check_job = self.root.after(CHECK_INTERVAL_MS, self.check)
        self.manual = False
