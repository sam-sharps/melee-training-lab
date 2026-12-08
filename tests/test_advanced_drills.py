"""Frame-level regression tests for measured practice feedback."""

import struct
import tempfile
import unittest
from pathlib import Path

from advanced_drills import InteractionFeedback, prepare


def fighter(frame, port, state=14, percent=0, hitlag=0, iasa=0, reflections=0):
    return dict(
        frame=frame,
        port=port,
        state=state,
        percent=percent,
        hitlag=hitlag,
        iasa=iasa,
        reflections=reflections,
    )


class DrillsTest(unittest.TestCase):
    def test_laser_setup_and_editable_slot(self):
        with tempfile.TemporaryDirectory() as directory:
            setup = {}
            prepare("laser-powershield", setup, directory)
            data = Path(directory, "slot1.pad").read_bytes()
            magic, count = struct.unpack_from("<8sI", data)
            self.assertEqual(magic, b"MLABSLO1")
            self.assertEqual(len(data), 12 + 8 * count)
            shots = [
                n
                for n in range(count)
                if struct.unpack_from("<H", data, 12 + n * 8)[0] == 0x0200
            ]
            self.assertEqual(shots, [20, 83, 155])
            self.assertEqual(setup["spawns"][1], [1, 24, 1, -1])
            Path(directory, "slot1.pad").write_bytes(b"custom")
            prepare("laser-powershield", setup, directory)
            self.assertEqual(Path(directory, "slot1.pad").read_bytes(), b"custom")

    def test_shield_advantage(self):
        score = InteractionFeedback("shield-advantage", 1)
        sequence = [(179, 14), (181, 67), (181, 67), (181, 71), (179, 71), (179, 14)]
        for n, (opponent, player) in enumerate(sequence):
            score.accept(fighter(n, 1, player))
            score.accept(fighter(n, 0, opponent))
        self.assertIn("Shield advantage -1f", score.message)

    def test_tech_punish(self):
        score = InteractionFeedback("tech-chase", 0)
        for n, state in enumerate((38, 201, 201, 201, 14, 223)):
            score.accept(fighter(n, 0))
            score.accept(fighter(n, 1, state))
        self.assertIn("Backward tech roll", score.message)
        self.assertIn("Grab at 4f", score.message)
        self.assertIn("1/1", score.message)

    def test_powershield_requires_reflection(self):
        score = InteractionFeedback("laser-powershield", 0)
        for n, (state, reflect, damage) in enumerate(
            (
                (14, 0, 0),
                (182, 0, 0),
                (179, 0, 0),
                (181, 0, 0),
                (14, 0, 0),
                (182, 0, 0),
                (182, 1, 0),
                (14, 1, 3),
            )
        ):
            score.accept(fighter(n, 0, state, damage, reflections=reflect))
            score.accept(fighter(n, 1))
        self.assertEqual((score.reflected, score.blocked, score.hit), (1, 1, 1))
        score.accept(fighter(0, 0))
        score.accept(fighter(0, 1))
        self.assertEqual((score.reflected, score.blocked, score.hit), (1, 1, 1))


if __name__ == "__main__":
    unittest.main()
