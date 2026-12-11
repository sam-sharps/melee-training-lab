"""Verify and replace a downloaded Developer ID app after Training Lab exits."""
import ctypes
import errno
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import time
import weakref

APP = "Melee Training Lab.app"
IDENTIFIER = "io.github.sam-sharps.melee-training-lab"
STAGE_PREFIX = ".melee-update-"
# Require our Developer ID Application signing identity, with certificate renewal allowed.
SIGNATURE = (f'anchor apple generic and identifier "{IDENTIFIER}" and '
             'certificate leaf[subject.OU] = "3G4J97R9DL" and '
             'certificate leaf[field.1.2.840.113635.100.6.1.13] exists')
MOVE_APP = "Move Melee Training Lab to your Applications folder and open it there to install updates."


def current_bundle():
    executable = Path(sys.executable).resolve()
    bundle = executable.parents[2]
    if executable.parent != bundle / "Contents/MacOS" or bundle.suffix != ".app":
        raise ValueError("Open the installed Mac app to update it.")
    return bundle


def verify_candidate(bundle, version):
    with (bundle / "Contents/Info.plist").open("rb") as plist:
        info = plistlib.load(plist)
    if info.get("CFBundleIdentifier") != IDENTIFIER or info.get("CFBundleShortVersionString") != version:
        raise ValueError("The downloaded Mac app does not match this release.")
    for command in (["/usr/bin/codesign", "--verify", "--deep", "--strict", "-R=" + SIGNATURE],
                    ["/usr/sbin/spctl", "--assess", "--type", "execute"]):
        result = subprocess.run([*command, bundle], capture_output=True)
        if result.returncode:
            raise ValueError("macOS could not verify the downloaded Training Lab app.")


def prepare_macos_update(archive, expected_version):
    """Stage the new app on the installation volume. Return the GUI's restart action."""
    current = current_bundle()
    if "AppTranslocation" in current.parts or not os.access(current.parent, os.W_OK):
        raise OSError(MOVE_APP)
    try:
        stage = Path(tempfile.mkdtemp(prefix=STAGE_PREFIX, dir=current.parent))
    except OSError as exc:
        if exc.errno in (errno.EROFS, errno.EACCES, errno.EPERM):
            raise OSError(MOVE_APP) from exc
        raise
    candidate = stage / APP
    original_inode = current.stat().st_ino
    try:
        subprocess.run(["/usr/bin/ditto", "-x", "-k", archive, stage], capture_output=True, check=True)
        verify_candidate(candidate, expected_version)
    except Exception:
        shutil.rmtree(stage, ignore_errors=True)
        raise

    def restart():
        env = dict(os.environ, PYINSTALLER_RESET_ENVIRONMENT="1")
        try:
            subprocess.Popen([sys.executable, "--finish-macos-update", str(os.getpid()),
                              str(candidate), expected_version, str(original_inode)], env=env, start_new_session=True,
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            cleanup()
            raise
        cleanup.detach()  # The independent helper now owns the staging folder.

    cleanup = weakref.finalize(restart, shutil.rmtree, stage, True)
    return restart


def exchange(first, second):
    # Darwin's RENAME_SWAP exchanges two directories in one filesystem operation.
    rename = ctypes.CDLL(None, use_errno=True).renamex_np
    rename.argtypes = (ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint)
    rename.restype = ctypes.c_int
    if rename(os.fsencode(first), os.fsencode(second), 2):
        err = ctypes.get_errno()
        raise OSError(err, os.strerror(err))


def install_after_exit(current, candidate, version, parent_pid, original_inode):
    import fcntl  # Only present on POSIX.
    if (candidate.name != APP or not candidate.parent.name.startswith(STAGE_PREFIX)
            or candidate.parent.parent != current.parent or candidate.resolve() != candidate):
        raise ValueError("Invalid update staging folder.")
    verify_candidate(candidate, version)
    # Graceful shutdown saves the active session and stops its native game.
    deadline = time.monotonic() + 90
    while True:
        try:
            os.kill(parent_pid, 0)
        except ProcessLookupError:
            break
        if time.monotonic() >= deadline:
            raise TimeoutError("The app is still running. Close it and try updating again.")
        time.sleep(0.2)
    launch = ["/usr/bin/open", "-n"]
    # Keep a portable or test profile selected across a Launch Services restart.
    if os.environ.get("MELEE_LAB_DATA"):
        launch += ["--env", "MELEE_LAB_DATA=" + os.environ["MELEE_LAB_DATA"]]
    with (current / "Contents/Info.plist").open("rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if current.stat().st_ino != original_inode:
            raise OSError("The installation changed during the update. Reopen it and try again.")
        exchange(current, candidate)
        try:
            subprocess.run([*launch, current], check=True, capture_output=True)
        except (OSError, subprocess.CalledProcessError):
            exchange(current, candidate)
            raise
    shutil.rmtree(candidate, ignore_errors=True)
    try:
        candidate.parent.rmdir()
    except OSError:
        pass


def finish_macos_update():
    try:
        pid, path, version, original_inode = sys.argv[2:]
        if int(pid) <= 1:
            raise ValueError("Invalid update process.")
        install_after_exit(current_bundle(), Path(path), version, int(pid), int(original_inode))
    except Exception as exc:
        subprocess.run(["/usr/bin/osascript", "-e",
                        'on run argv\ndisplay alert "Melee Training Lab update" message (item 1 of argv)\nend run',
                        str(exc)])
