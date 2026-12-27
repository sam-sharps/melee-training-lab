"""Run session commands on one background thread, in order."""

import queue
import threading


def transport_state(engine):
    # During playback the regular UI heartbeat owns the moving timeline.
    # A paused frame number also changes when the physical D-pad steps.
    return (engine.get("frame") if engine.get("paused") else None,
            engine.get("paused"), engine.get("frame_mode"), engine.get("seeking"),
            engine.get("takeover"), engine.get("armed_port"), engine.get("recording"), engine.get("replay_muted", 0),
            engine.get("ack"), engine.get("literal_pad"), engine.get("edited_frame"), engine.get("edited_port"))


class SessionWorker(threading.Thread):
    """Serialize commands and coalesce polls without blocking the Tk event loop."""

    def __init__(self, session):
        super().__init__(daemon=True)
        self.session = session
        self.tasks = queue.Queue()
        self.results = queue.Queue()
        self.poll_queued = False

    def run(self):
        next_task = None
        while True:
            task = next_task if next_task is not None else self.tasks.get()
            next_task = None
            if task is None:
                return
            action, params = task
            # A burst can arrive while a previous practice switch is saving
            # or opening. Preserve every other operation in FIFO order.
            if action in ("select", "enter", "version", "seek"):
                while True:
                    try:
                        following = self.tasks.get_nowait()
                    except queue.Empty:
                        break
                    if following is None:
                        self.tasks.put(None)
                        break
                    if following[0] != action or (action == "seek" and
                            following[1].get("target") != params.get("target")):
                        next_task = following
                        break
                    self.results.put((action, params, None, None))
                    action, params = following
            try:
                if action:
                    state = self.session.command(action, **params)
                elif "transport" in params and self.session.engine.running() and (
                    transport_state(self.session.engine.poll()) == params["transport"]
                ):
                    state = None
                else:
                    state = self.session.snapshot()
                self.results.put((action, params, state, None))
            except Exception as exc:  # noqa: BLE001 - present backend errors without losing the UI worker
                self.results.put((action, params, None, str(exc) or type(exc).__name__))
