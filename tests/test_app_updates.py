import hashlib
from io import BytesIO
import os
from pathlib import Path
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

import app_updates as updates


class FeedTests(unittest.TestCase):
    def setUp(self):
        self.contents = b"published package"
        self.digest = hashlib.sha256(self.contents).hexdigest()
        self.asset = {
            "name": updates.ASSETS["win32"], "size": len(self.contents), "state": "uploaded",
            "digest": "sha256:" + self.digest,
            "browser_download_url": "https://github.com/sam-sharps/melee-training-lab/releases/download/v0.10.0/MeleeTrainingLab-Setup.exe",
        }
        self.feed = {"tag_name": "v0.10.0", "assets": [self.asset]}

    def release(self):
        return updates.newer_release(self.feed, "0.9.0", "win32")

    def test_newer_stable_tag_for_platform(self):
        self.assertEqual(self.release().sha256, self.digest)
        for installed in ("0.10.0", "0.11.0"):
            self.assertIsNone(updates.newer_release(self.feed, installed, "win32"))
        for key in ("draft", "prerelease"):
            self.assertIsNone(updates.newer_release(dict(self.feed, **{key: True}), "0.0.1", "win32"))
        with self.assertRaises(ValueError):
            updates.newer_release(self.feed, "0.9.0", "darwin")

    def test_checksum_in_release_notes_must_name_the_right_package(self):
        del self.asset["digest"]
        self.feed["body"] = f"```text\r\n{self.digest}  MeleeTrainingLab-Setup.exe\r\n```"
        self.assertEqual(self.release().sha256, self.digest)
        self.feed["body"] = self.feed["body"].replace(".exe", ".exe.backup")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            self.release()

    def test_reject_wrong_tag_url_and_malformed_digest(self):
        self.asset["browser_download_url"] = self.asset["browser_download_url"].replace("v0.10.0", "latest")
        with self.assertRaisesRegex(ValueError, "tagged"):
            self.release()
        self.asset["digest"] = "sha256:123"
        with self.assertRaisesRegex(ValueError, "checksum"):
            self.release()

    def test_verified_cache_and_atomic_replacement(self):
        release = self.release()
        with tempfile.TemporaryDirectory() as td:
            cache = Path(td)
            with patch("app_updates._request", return_value=BytesIO(self.contents)):
                path = updates.download_update(release, cache)
            with patch("app_updates._request", side_effect=AssertionError("unnecessary download")):
                self.assertEqual(updates.download_update(release, cache), path)
            path.write_bytes(b"damaged")
            with patch("app_updates._request", return_value=BytesIO(b"x" * len(self.contents))):
                with self.assertRaisesRegex(ValueError, "checksum"):
                    updates.download_update(release, cache)
            self.assertEqual(path.read_bytes(), b"damaged")
            self.assertEqual(list(path.parent.iterdir()), [path])
            with patch("app_updates._request", return_value=BytesIO(self.contents)):
                self.assertEqual(updates.download_update(release, cache).read_bytes(), self.contents)
            updates.clean_installed_updates(cache, "0.9.0")
            self.assertTrue(path.exists())
            updates.clean_installed_updates(cache, "0.10.0")
            self.assertFalse(path.exists())

    def test_interrupted_downloads_age_out_without_touching_active_downloads(self):
        with tempfile.TemporaryDirectory() as td:
            folder = Path(td) / "v9.0.0"
            folder.mkdir()
            stale, active, other = (folder / n for n in ("download-old.part", "download-current.part", "notes.part"))
            for path in (stale, active, other):
                path.touch()
            for path in (stale, other):
                os.utime(path, times=(1, 1))
            updates.clean_installed_updates(folder.parent, "0.1.0")
            self.assertEqual(set(folder.iterdir()), {active, other})


try:
    import tkinter as tk
except ImportError:
    tk = None


@unittest.skipUnless(tk, "Tk unavailable")
class UpdateMenuTests(unittest.TestCase):
    def setUp(self):
        try:
            self.window = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(str(exc))
        self.addCleanup(self.window.destroy)
        self.window.withdraw()
        self.menubar = tk.Menu(self.window)
        self.window.configure(menu=self.menubar)
        td = tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.app = SimpleNamespace(root=self.window, session=SimpleNamespace(data=Path(td.name)),
                                   closing=False, notify=Mock(), close=Mock(), pending=0, form=None,
                                   transition=None, state={"engine": {}})
        self.menu = updates.UpdateMenu(self.app, self.menubar)
        self.window.after_cancel(self.menu.check_job)
        self.menu.check_job = None

    def finish(self):
        deadline = time.monotonic() + 4
        while self.menu.busy and time.monotonic() < deadline:
            self.window.update()
            time.sleep(.01)
        self.assertFalse(self.menu.busy)

    def test_auto_check_downloads_then_waits_for_a_safe_confirmed_restart(self):
        release = updates.Release("9.0.0", updates.ASSETS["win32"], 5, "0" * 64)
        path = Path("test-package")
        with patch("app_updates.check_for_update", return_value=release), \
             patch("app_updates.download_update", return_value=path) as download:
            self.menu.check()
            self.finish()
            download.assert_called_once()
        self.assertIsNotNone(self.menu.ready_menu)
        self.assertEqual(self.menu.menu.entrycget(0, "label"), "Restart to install v9.0.0…")
        self.assertEqual(self.menubar.entrycget("end", "label"), "Update ready")
        self.app.close.assert_not_called()
        self.app.state["engine"]["modified_attempt"] = True
        starter = Mock()
        with patch("tkinter.messagebox.showinfo") as warn, \
             patch("tkinter.messagebox.askyesno", return_value=False) as confirm, \
             patch("app_updates.prepare_install", return_value=starter) as prepare:
            self.menu.install()
            warn.assert_called_once()
            confirm.assert_not_called()
            self.app.state["engine"].clear()
            self.menu.install()
            prepare.assert_not_called()
            confirm.return_value = True
            self.menu.install()
            self.finish()
            prepare.assert_called_once_with(release, path)
            starter.assert_called_once()
            self.app.close.assert_called_once()

    def test_current_and_offline_auto_checks_do_not_open_dialogs(self):
        with patch("tkinter.messagebox.showinfo") as info, patch("tkinter.messagebox.showerror") as error:
            with patch("app_updates.check_for_update", side_effect=OSError("offline")):
                self.menu.check()
                self.finish()
                self.menu.manual_check()
                self.finish()
                error.assert_called_once()
            with patch("app_updates.check_for_update", return_value=None):
                self.menu.check()
                self.finish()
                info.assert_not_called()
                self.menu.manual_check()
                self.finish()
                self.assertIn(updates.VERSION, info.call_args.args[1])
            self.assertIsNone(self.menu.ready_menu)
        if self.menu.check_job is not None:
            self.window.after_cancel(self.menu.check_job)
