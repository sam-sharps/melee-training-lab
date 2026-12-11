"""Regression tests for signed frame IDs, physical buttons, rollback and partial data."""
import csv
from pathlib import Path
import struct
import tempfile
import unittest

import replay_store as replay


TEST_CODE = "TEST#123"


def event(kind, size, frame=None):
    out = bytearray(size)
    out[0] = kind
    if frame is not None:
        struct.pack_into(">i", out, 1, frame)
    return out


def game(path, *, partial=False, frames=None, rival_buttons=None, display_names=None):
    sizes = {0x36: 0x2bd, 0x37: 0x43, 0x38: 0x4d, 0x3a: 9, 0x3c: 9, 0x39: 2}
    table = bytearray([0x35, 1 + 3 * len(sizes)])
    for k, n in sizes.items():
        table += struct.pack(">BH", k, n - 1)
    start = event(0x36, sizes[0x36])
    start[1:4] = bytes((3, 19, 1))
    struct.pack_into(">H", start, 0x13, 32)
    for port in range(4):
        p = 0x65 + port * 0x24
        start[p:p+4] = bytes([20, 0 if port in (1, 2) else 3, 4, 0])
    for port, code in [(1, TEST_CODE.replace("#", "＃")), (2, "RIVAL＃4")]:
        pos = 0x221 + port * 10
        encoded = code.encode("cp932")
        start[pos:pos + len(encoded)] = encoded
    for port, name in (display_names or {}).items():
        pos = 0x1a5 + port * 31
        encoded = name.encode("cp932")
        start[pos:pos + len(encoded)] = encoded
    raw = table + start
    # The first-frame hold is unknowable. The first predicted D-down on
    # frame -120 disappears in rollback. Holding on -119..-118 makes one mark.
    if frames is None:
        frames = [(-123, 4), (-122, 0), (-121, 0), (-120, 4), (-120, 0),
                  (-119, 4), (-118, 4), (-117, 0), (-116, 4)]
    if rival_buttons is None:
        rival_buttons = {-120: 4}
    for num, buttons in frames:
        seed = event(0x3a, 9, num)
        struct.pack_into(">I", seed, 5, num + 123)
        raw += seed
        for port in (1, 2):
            pre = event(0x37, sizes[0x37], num)
            pre[5] = port
            # Rival presses exactly where a stale predicted mark would be.
            struct.pack_into(">H", pre, 0x31, buttons if port == 1 else rival_buttons.get(num, 0))
            struct.pack_into(">I", pre, 0x2d, 4)  # processed bit doesn't designate a bookmark
            pre[0x3b] = 254
            pre[0x40:0x43] = bytes((12, 20, 248))
            struct.pack_into(">ff", pre, 0x33, 0.5, 1.0)
            raw += pre
            post = event(0x38, sizes[0x38], num)
            post[5] = port
            post[7] = 1
            struct.pack_into(">H4f", post, 8, 14, num / 2, 5, -1, 10)
            post[0x21] = 4
            raw += post
        bookend = event(0x3c, 9, num)
        struct.pack_into(">i", bookend, 5, min(num, -118))
        raw += bookend
    if partial:
        raw += bytes((0x37, 0, 0))
    else:
        raw += event(0x39, 2)
    path.write_bytes(replay.RAW_HEADER + struct.pack(">I", 0 if partial else len(raw)) + raw)


class ReplayTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.folder = root / "library"
        self.folder.mkdir()
        sub = self.folder / "month"
        sub.mkdir()
        self.file = sub / "Game_20261018T123400.slp"
        self.cache = root / "cache.sqlite3"
        self.export = root / "session"
        game(self.file)

    def test_physical_edges_identity_rollback_and_offsets(self):
        library = replay.scan_library(self.folder, self.cache, TEST_CODE)
        self.assertEqual([-116, -119], [m["frame"] for m in library["markers"]])
        self.assertEqual({1}, {m["port"] for m in library["markers"]})
        self.assertEqual(1, library["parsed"])
        rival = replay.scan_library(self.folder, self.cache, "rival#4")
        self.assertEqual(1, rival["cached"])
        self.assertEqual([-120], [m["frame"] for m in rival["markers"]])
        mark = library["markers"][0]
        self.assertEqual(-123, replay.practice_start(mark, 7))
        self.assertEqual(-116, replay.practice_start(mark, 0))
        self.assertEqual(library["markers"], replay.load_library(self.cache, self.folder, TEST_CODE)["markers"])

    def test_interrupted_replay_only_uses_finalized_data(self):
        game(self.file, partial=True)
        library = replay.scan_library(self.folder, self.cache, TEST_CODE)
        self.assertFalse(library["errors"])
        self.assertEqual([-119], [m["frame"] for m in library["markers"]])
        self.assertEqual(-118, library["markers"][0]["last_frame"])

    def test_export_and_native_mismatch(self):
        info = replay.export_timeline(self.file, self.export)
        self.assertEqual([1, 2], [p["port"] for p in info["players"]])
        self.assertEqual((b"MLABPAD1", -123, 8),
                         struct.unpack_from("<8siI", (self.export / "timeline.bin").read_bytes()))
        pads = (self.export / "timeline.bin").read_bytes()
        self.assertEqual(replay.PAD.unpack_from(pads, 16 + 8), (4, -2, 12, 20, -8, 70, 140))
        self.assertEqual(8 * 4, (self.export / "seeds.bin").stat().st_size)
        self.assertEqual(8 * 96, (self.export / "processed.bin").stat().st_size)
        ref = self.export / "reference.csv"
        obs = self.export / "observed.csv"
        with ref.open(newline="") as f:
            rows = list(csv.DictReader(f))
        values = rows[3]
        values["x"] = str(float(values["x"]) + 1.5)
        with obs.open("w", newline="") as f:
            out = csv.DictWriter(f, replay.REFERENCE_FIELDS)
            out.writeheader()
            out.writerows(rows[:-1])
        r = replay.compare_fidelity(ref, obs)
        self.assertEqual("diverged", r["status"])
        self.assertEqual((-122, 2, "x"), tuple(r["first_divergence"][x] for x in ("frame", "port", "field")))
        self.assertEqual(1.5, r["max_abs_error"]["x"])
        self.assertEqual(1, r["missing_rows"])
        self.assertEqual("incomplete", replay.compare_fidelity(ref, obs, -116, -116)["status"])
        self.assertEqual("incomplete", replay.compare_fidelity(ref, self.export / "absent.csv")["status"])
        self.assertEqual("match", replay.compare_fidelity(ref, obs, -123, -123)["status"])


if __name__ == "__main__":
    unittest.main()
