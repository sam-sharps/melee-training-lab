"""Serialize read-only preview startup, cancellation and native process disposal."""

import threading
from dataclasses import dataclass


@dataclass
class PreparedPreview:
    engine: object
    source: tuple
    speed: int
    ack: int


class PreviewWorker(threading.Thread):
    """One running preparation and one replaceable request, independent of Tk."""

    def __init__(self):
        super().__init__(name="Melee preview", daemon=False)
        self.condition = threading.Condition()
        self.pending = self.token = self.result = None
        self.retiring = []
        self.closed = False
        self.start()

    def _invalidate(self):
        if self.token:
            self.token.set()
        self.token = self.pending = None
        if isinstance(self.result, PreparedPreview):
            self.retiring.append(self.result.engine)
        self.result = None

    def submit(self, build):
        with self.condition:
            self._invalidate()
            if not self.closed:
                self.token = threading.Event()
                self.pending = (self.token, build)
            self.condition.notify()

    def cancel(self):
        with self.condition:
            self._invalidate()
            self.condition.notify()

    def take(self):
        with self.condition:
            result, self.result = self.result, None
            return result

    def retire(self, engine):
        with self.condition:
            self.retiring.append(engine)
            self.condition.notify()

    def close(self):
        with self.condition:
            self._invalidate()
            self.closed = True
            self.condition.notify()
        self.join()

    def run(self):
        while True:
            with self.condition:
                self.condition.wait_for(lambda: self.retiring or self.pending or self.closed)
                if self.retiring:
                    engine = self.retiring.pop()
                    job = None
                elif self.closed:
                    return
                else:
                    job, self.pending = self.pending, None
            if job is None:
                try:
                    engine.stop()
                except (OSError, ValueError):
                    # A process which exited during shutdown may already be gone.
                    if engine.running():
                        engine.proc.kill()
                        engine.proc.wait()
                continue

            token, build = job
            try:
                result = build(token)
            except Exception as exc:
                result = exc
            with self.condition:
                if self.token is token:
                    self.result = result
                elif isinstance(result, PreparedPreview):
                    self.retiring.append(result.engine)
