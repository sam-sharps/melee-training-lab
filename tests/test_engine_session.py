from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

from engine_session import Engine


class LiveFighterTests(unittest.TestCase):
    def test_first_paused_frame_includes_both_fighters(self):
        with TemporaryDirectory() as folder:
            engine = Engine(Path(folder))
            engine.directory = Path(folder)
            (engine.directory / "live.csv").write_text(
                "frame,port,character,percent\n"
                "5022,0,18,117.300003\n"
                "5022,1,22,36.0999985\n",
                encoding="ascii",
            )
            self.assertCountEqual(
                engine.last_fighters(),
                [
                    {
                        "frame": "5022",
                        "port": "0",
                        "character": "18",
                        "percent": "117.300003",
                    },
                    {
                        "frame": "5022",
                        "port": "1",
                        "character": "22",
                        "percent": "36.0999985",
                    },
                ],
            )
