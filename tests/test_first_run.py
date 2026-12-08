import hashlib
import json
import os
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

import game_setup
from slippi_setup import discover_slippi


class FirstRunTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_default_and_redirected_replay_folders(self):
        documents = self.root / "OneDrive Documents"
        roaming = self.root / "Roaming"
        default = documents / "Slippi"
        self.assertEqual(discover_slippi(documents, roaming), {
            "replay_dir": str(default), "replay_dirs": [], "connect_code": "",
        })
        default.mkdir(parents=True)
        launcher = roaming / "Slippi Launcher"
        account = launcher / "netplay" / "User" / "Slippi"
        account.mkdir(parents=True)
        primary, extra = map(str, (self.root / "Replays A", self.root / "Replays B"))
        (launcher / "Settings").write_text(json.dumps({"settings": {
            "rootSlpPath": primary, "extraSlpPaths": [extra, primary],
        }}))
        (account / "user.json").write_text(json.dumps({"connectCode": "FOX#1"}))
        self.assertEqual(discover_slippi(documents, roaming), {
            "replay_dir": primary, "replay_dirs": [extra, str(default)], "connect_code": "FOX#1",
        })

    def test_dolphin_replay_directory_when_launcher_has_no_override(self):
        user = self.root / "Slippi Launcher" / "netplay" / "User"
        config = user / "Config"
        config.mkdir(parents=True)
        custom = self.root / "Recordings" / "Melee"
        ini = config / "Dolphin.ini"
        for contents in (f"[Core]\nSlippiReplayDir = {custom}\n", f"[Slippi]\nReplayDir = {custom}\n"):
            with self.subTest(contents=contents):
                ini.write_text(contents)
                settings = discover_slippi(self.root / "Documents", self.root)
                self.assertEqual(settings["replay_dir"], str(custom))
                self.assertEqual(settings["replay_dirs"], [])

    def test_only_matching_disc_is_remembered_and_moving_it_requires_selection(self):
        path = self.root / "my disc.iso"
        data = b"GALE01\x00\x02" + bytes(64)
        path.write_bytes(data)
        with patch.object(game_setup, "RETAIL_BYTES", len(data)), patch.object(
                game_setup, "RETAIL_SHA1", hashlib.sha1(data).hexdigest()):
            receipt = game_setup.verify_iso(path)
            self.assertEqual(game_setup.saved_iso(receipt), path.resolve())
            path.write_bytes(data[:-1] + b"x")
            os.utime(path, (100, 100))
            self.assertIsNone(game_setup.saved_iso(receipt))
            with self.assertRaisesRegex(ValueError, "differs"):
                game_setup.verify_iso(path)
            path.rename(self.root / "moved.iso")
            self.assertIsNone(game_setup.saved_iso(receipt))
        path.write_bytes(b"GALEMS")
        with self.assertRaisesRegex(ValueError, "unmodified"):
            game_setup.verify_iso(path)

    def test_verification_and_reopening_use_consistent_windows_file_metadata(self):
        path = self.root / "retail.iso"
        data = b"GALE01\x00\x02" + bytes(64)
        path.write_bytes(data)
        real_stat = Path.stat

        def windows_path_stat(target, *args, **kwargs):
            original = real_stat(target, *args, **kwargs)
            if target != path:
                return original
            return SimpleNamespace(st_size=original.st_size, st_mode=original.st_mode,
                                   st_mtime_ns=original.st_mtime_ns, st_ctime_ns=original.st_ctime_ns - 1000,
                                   st_dev=original.st_dev, st_ino=original.st_ino)

        with patch.object(game_setup, "RETAIL_BYTES", len(data)), patch.object(
                game_setup, "RETAIL_SHA1", hashlib.sha1(data).hexdigest()), patch.object(
                Path, "stat", windows_path_stat):
            receipt = game_setup.verify_iso(path)
            self.assertEqual(game_setup.saved_iso(receipt), path.resolve())
            with patch.object(game_setup, "path_signature", return_value=["different file"]):
                with self.assertRaisesRegex(ValueError, "changed during verification"):
                    game_setup.verify_iso(path)
                self.assertIsNone(game_setup.saved_iso(receipt))
