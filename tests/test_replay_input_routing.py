import threading
import unittest
from unittest.mock import Mock, call

from session import LabSession


class ReplayInputRoutingTests(unittest.TestCase):
    def setUp(self):
        self.lab = object.__new__(LabSession)
        self.lab.lock = threading.RLock()
        self.lab.hosted = True
        self.lab.arrival = None
        self.lab.branch_modified = False
        self.lab.from_branch = False
        self.lab.snapshot = Mock()
        self.lab.active = ({"id": "match", "path": "marth-fox.slp"}, None, None, 480,
                           {"players": [{"port": 1}, {"port": 3}]})
        self.lab.engine = Mock()
        self.lab.engine.proc.pid = 42
        self.lab.engine.command.side_effect = iter(range(1, 20))
        self.state = {"ready": True, "paused": True, "frame": 500, "replay_muted": 0, "armed_port": 1}
        self.lab.engine.poll.return_value = self.state

    def toggle(self, **overrides):
        params = dict(id="match", pid=42, port=1, enabled=False)
        return self.lab.command("replay_input", **{**params, **overrides})

    def test_each_port_can_change_without_resuming_or_seeking(self):
        self.toggle()
        self.state.update(paused=False, replay_muted=2)
        self.toggle(port=3)
        self.state["replay_muted"] = 10
        self.toggle(enabled=True)
        self.assertEqual(self.lab.engine.command.call_args_list, [
            call("replayinput", 1, 0), call("replayinput", 3, 0), call("replayinput", 1, 1)
        ])
        self.assertEqual(self.lab.engine.wait_ack.call_args_list, [call(1), call(2), call(3)])
        self.assertFalse(self.lab.branch_modified)
        self.assertFalse(self.lab.needs_input_export(self.state | {"takeover": -1}))
        self.assertTrue(self.lab.needs_input_export(self.state | {"fork_frame": 501, "fork_port": 1}))
        self.lab.engine.command_batch.assert_not_called()

    def test_stale_switches_and_unavailable_ports_never_reach_the_game(self):
        for params in ({"id": "other"}, {"pid": 7}, {"port": 0}, {"port": True}, {"enabled": "no"}):
            with self.subTest(params=params), self.assertRaises(ValueError):
                self.toggle(**params)
        for changes in ({"ready": False}, {"seeking": True}, {"recording": True}):
            self.lab.engine.poll.return_value = dict(self.state, **changes)
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.toggle()
        self.lab.engine.poll.return_value = self.state
        self.lab.arrival = {"frame": 500}
        with self.assertRaises(ValueError):
            self.toggle()
        self.lab.arrival = None
        del self.state["replay_muted"]
        with self.assertRaisesRegex(ValueError, "native game"):
            self.toggle()
        self.lab.active[0].pop("path")
        with self.assertRaisesRegex(ValueError, "with a recording"):
            self.toggle()
        self.lab.engine.command.assert_not_called()
