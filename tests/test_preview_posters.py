import gc
import json
from pathlib import Path
import os
import struct
import tempfile
import threading
import unittest
from unittest.mock import Mock, call, patch
import zlib

from preview_posters import PosterCache, PosterImages, _write_png
from session import LabSession


class PosterTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.data = Path(self.temp.name)
        self.session = Mock(data=self.data)
        self.session.engine.running.return_value = False
        self.session.settings_for.return_value = {"resync": True}
        self.session.preview_range.side_effect = lambda r: (0, r["marker"] - 360, 800)
        self.source = self.data / "game.slp"
        self.source.write_bytes(b"match")
        self.a = {"id": "a", "path": str(self.source), "marker": 500,
                  "first_frame": -123, "last_frame": 2000}
        self.b = {**self.a, "id": "b", "marker": 501}
        self.exe = self.data / "melee.exe"
        manifest = self.data / "training-build.json"
        manifest.write_text(
            json.dumps({"engine_sha256": "build1", "disc_sha256": "disc1"})
        )
        self.env = patch.dict(os.environ, MELEE_LAB_ENGINE=str(self.exe))
        self.env.start()
        self.addCleanup(self.env.stop)
        self.cache = PosterCache(self.session)

    def test_exact_frame_identity(self):
        path = self.cache.path_for(self.a, 140, {})
        self.assertEqual(path, self.cache.path_for(self.b, 140, {}))
        self.assertNotEqual(path, self.cache.path_for(self.a, 141, {}))
        self.assertNotEqual(path, self.cache.path_for(self.a, 140, {"resync": False}))
        self.source.write_bytes(b"replacement")
        self.assertNotEqual(path, self.cache.path_for(self.a, 140, {}))
        path = self.cache.path_for(self.a, 140, {})
        (self.data / "training-build.json").write_text(
            json.dumps({"engine_sha256": "build2", "disc_sha256": "disc1"})
        )
        self.assertNotEqual(path, PosterCache(self.session).path_for(self.a, 140, {}))
        with patch("preview_posters.TIMELINE_CACHE_VERSION", 999):
            self.assertNotEqual(path, self.cache.path_for(self.a, 140, {}))

    def test_shared_game_and_resumed_position(self):
        self.session.workspace.get.side_effect = lambda r, k: (
            {"loaded": True, "frame": 172} if r["id"] == "a" else {}
        )
        groups = self.cache._groups([self.a, self.b])
        self.assertEqual(1, len(groups))
        self.assertEqual({140, 141, 172}, set(groups[0]))
        self.assertEqual([], self.cache._groups([{"id": "drill"}]))

    def test_library_import_warms_scrubbing_without_opening_a_bookmark(self):
        # Collect widgets left by earlier GUI tests on the thread that owns Tk.
        gc.collect()
        lab = LabSession(self.data, scan=False)
        self.addCleanup(lab.close)
        lab.bookmarks = {"a": self.a, "b": self.b}
        lab.selected_id = "b"
        lab.personal = {}
        cache = Mock()
        lab.attach_poster_cache(cache)
        with patch("session.os") as windows, patch.object(lab, "prepare") as prepare:
            windows.name = "nt"
            lab.preload_originals()
            lab.preload_thread.join(5)
        self.assertFalse(lab.preload_thread.is_alive())
        prepare.assert_called_once_with(self.b)
        rows = [self.b, self.a]
        self.assertEqual(cache.mock_calls, [call.fill(rows, lab.preload_cancel),
                                            call.fill_scrub(rows, lab.preload_cancel)])

    def test_cancel_and_no_redundant_launch(self):
        self.session.workspace.get.return_value = {}
        cancel = threading.Event()
        cancel.set()
        with patch.object(self.cache, "_render") as generate:
            self.cache.fill([self.a], cancel)
            generate.assert_not_called()
            path = self.cache.path_for(self.a, 140, {})
            path.parent.mkdir(parents=True)
            path.touch()
            self.cache.fill([self.a], threading.Event())
            generate.assert_not_called()

    def test_shutdown_closes_child_even_after_a_rescan_replaced_the_cancel_event(self):
        self.session.workspace.get.return_value = {"loaded": False, "frame": 150}
        self.assertEqual({140, 150}, set(self.cache._groups([self.a])[0]))
        engine = self.cache.engine = Mock()
        self.cache.close()
        engine.stop.assert_called_once()
        with patch.object(self.cache, "_render") as generate:
            self.cache.fill([self.a], threading.Event())
            generate.assert_not_called()

    def test_poster_for_full_game_scrub_uses_source_frame_outside_clip(self):
        for frame in (-90, 1350):
            self.session.workspace.get.return_value = {"loaded": True, "frame": frame}
            targets, = self.cache._groups([self.a])
            self.assertEqual(set(targets), {140, frame})

    def test_png_contains_the_exact_rgb_samples(self):
        ppm = self.data / "source.ppm"
        data = bytes(range(3 * 4 * 2))
        ppm.write_bytes(b"P6\n4 2\n255\n" + data)
        dest = self.data / "posters/image.png"
        _write_png(ppm, dest)
        b = dest.read_bytes()
        i = b.index(b"IDAT")
        size = struct.unpack(">I", b[i - 4 : i])[0]
        self.assertEqual(
            zlib.decompress(b[i + 4 : i + 4 + size]),
            b"\0" + data[:12] + b"\0" + data[12:],
        )
        ppm.write_bytes(b"P6\n4 2\n255\n" + data[:3])
        with self.assertRaises(ValueError):
            _write_png(ppm, dest)
        self.assertEqual(b, dest.read_bytes())

    def test_paused_photo_maps_full_source_to_live_surface(self):
        try:
            import tkinter as tk
            root = tk.Tk()
        except (ImportError, RuntimeError) as exc:
            self.skipTest(str(exc))
        except tk.TclError as exc:
            self.skipTest(str(exc))
        root.withdraw()
        self.addCleanup(root.destroy)
        image = tk.PhotoImage(master=root, width=640, height=526)
        image.put("red", to=(0, 0, 320, 263))
        image.put("blue", to=(320, 263, 640, 526))
        scaled = PosterImages(root).fit(None, image, (788, 486))
        self.assertEqual((scaled.width(), scaled.height()), (591, 486))
        self.assertEqual(tuple(map(int, root.tk.splitlist(scaled.get(0, 0)))), (255, 0, 0))
        self.assertEqual(tuple(map(int, root.tk.splitlist(scaled.get(590, 485)))), (0, 0, 255))

    def test_decoded_images_reuse_display_sizes_and_stay_in_budget(self):
        image = Mock()
        image.width.return_value = image.height.return_value = 10
        fitted = Mock()
        fitted.width.return_value = fitted.height.return_value = 4
        photos = PosterImages(None, budget=1000)
        a, b = self.data / "a.png", self.data / "b.png"
        photos._remember((a, 1), image)
        self.assertIs(image, photos.load(a))
        with patch("preview_posters._resize_photo", return_value=fitted) as resize:
            self.assertIs(fitted, photos.fit(a, image, (6, 6)))
            self.assertIs(fitted, photos.fit(a, image, (6, 7)))
            resize.assert_called_once_with(None, image, 4, 4)
        self.assertEqual(928, photos.bytes)
        photos._remember((b, 1), image)
        self.assertIsNone(photos.load(a))
        self.assertIs(image, photos.load(b))
        self.assertLessEqual(photos.bytes, photos.budget)
