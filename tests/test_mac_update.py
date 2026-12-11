import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import mac_update


@unittest.skipUnless(sys.platform == "darwin", "requires macOS atomic directory exchange")
class MacUpdateTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        parent = Path(tmp.name).resolve()
        self.installed = parent / "My Training Lab.app"
        self.candidate = parent / (mac_update.STAGE_PREFIX + "test") / mac_update.APP
        for path, version in ((self.installed, "0.1.0"), (self.candidate, "0.2.0")):
            (path / "Contents").mkdir(parents=True)
            with (path / "Contents/Info.plist").open("wb") as f:
                plistlib.dump({"CFBundleIdentifier": mac_update.IDENTIFIER, "CFBundleShortVersionString": version}, f)
        self.inode = self.installed.stat().st_ino

    def apply(self, launch):
        with patch("mac_update.verify_candidate"), patch("mac_update.os.kill", side_effect=ProcessLookupError), \
             patch("mac_update.subprocess.run", side_effect=launch):
            mac_update.install_after_exit(self.installed, self.candidate, "0.2.0", 23456, self.inode)

    def test_swaps_bundle_and_reopens_original_location(self):
        calls = []
        def record(command, **params):
            calls.append(command)
            self.assertNotEqual(self.installed.stat().st_ino, self.inode)
        self.apply(record)
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0][-1], self.installed)
        self.assertFalse(self.candidate.parent.exists())

    def test_restores_installed_copy_if_relaunch_fails(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.apply(subprocess.CalledProcessError(1, "open"))
        self.assertEqual(self.installed.stat().st_ino, self.inode)
        self.assertTrue(self.candidate.is_dir())

    def test_update_cannot_replace_another_installation_or_a_stale_version(self):
        with self.assertRaisesRegex(ValueError, "staging folder"):
            mac_update.install_after_exit(self.installed, self.installed, "0.2.0", 12345, self.inode)
        self.inode += 1
        with self.assertRaisesRegex(OSError, "installation changed"):
            self.apply(lambda *a, **kw: self.fail("unexpected relaunch"))

    def test_checks_release_version_and_signing_identity(self):
        with self.assertRaisesRegex(ValueError, "match this release"):
            mac_update.verify_candidate(self.candidate, "0.3.0")
        with self.assertRaisesRegex(ValueError, "could not verify"):
            mac_update.verify_candidate(self.candidate, "0.2.0")
