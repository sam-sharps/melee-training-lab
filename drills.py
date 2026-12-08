"""Score repeated technique attempts from native game states, once per simulation frame."""

import csv
from pathlib import Path

import advanced_drills

PRESETS = {
    "wavedash": (
        "Wavedash timing",
        "Fox",
        "Falco",
        "Final Destination",
        "Jump, air dodge into the ground, then slide. Each landing reports the timing and distance.",
    ),
    "ledgedash": (
        "Ledgedash invincibility",
        "Fox",
        "Marth",
        "Battlefield",
        "Grab the ledge, then ledgedash onto the stage. The first actionable grounded frame reports remaining intangibility.",
    ),
    "dashdance": (
        "Dash-dance reversals",
        "Marth",
        "Fox",
        "Final Destination",
        "Reverse direction while still in the initial dash. The counter resets when you enter a run or leave the ground.",
    ),
    "lcancel": (
        "L-cancel timing",
        "Falco",
        "Fox",
        "Battlefield",
        "Land an aerial and press a trigger before landing. Each landing reports the observed L-cancel result.",
    ),
}

PRESETS.update(advanced_drills.PRESETS)


class Feedback:
    def __init__(self, name, port, preset=True):
        self.name = name
        self.port = port
        self.interaction = (
            advanced_drills.InteractionFeedback(name, port, preset=preset)
            if name in advanced_drills.PRESETS
            else None
        )
        self.message = PRESETS.get(name, ("", "", "", "", ""))[4]
        if not preset and name:
            self.message = f"Measuring {PRESETS[name][0].lower()}."
            if self.interaction:
                self.interaction.message = self.message
        self.file = None
        self.offset = 0
        self.header = None
        self.reset()

    def reset(self):
        self.frame = None
        self.prev_state = None
        self.takeoff = self.landing = None
        self.dodged = False
        self.dash_facing = None
        self.left_ledge = None
        self.count = 0
        self.successes = 0

    def update(self, directory):
        if not self.name or directory is None:
            return self.message
        file = Path(directory) / "live.csv"
        if file != self.file:
            self.file, self.offset, self.header = file, 0, None
            self.reset()
        try:
            with file.open("rb") as src:
                src.seek(self.offset)
                block = src.read()
        except OSError:
            return self.message
        end = block.rfind(b"\n") + 1
        if not end:
            return self.message
        self.offset += end
        rows = block[:end].decode("ascii").splitlines()
        if self.header is None:
            self.header = rows.pop(0).strip().split(",")
        for r in csv.DictReader(rows, fieldnames=self.header):
            try:
                if self.interaction is not None:
                    self.message = self.interaction.accept(r)
                elif int(r["port"]) == self.port:
                    self.accept(r)
            except (KeyError, ValueError, TypeError):
                continue
        return self.message

    def accept(self, r):
        f, state, x = int(r["frame"]), int(r["state"]), float(r["x"])
        if self.frame is not None and f <= self.frame:
            self.reset()
        self.frame = f
        if self.name == "dashdance":
            face = float(r["facing"])
            if state == 20:
                if self.dash_facing is not None and self.dash_facing != face:
                    self.count += 1
                    self.message = f"{self.count} consecutive dash reversal{'s' if self.count != 1 else ''}"
                self.dash_facing = face
            elif state not in (18, 19):
                self.dash_facing = None
                self.count = 0
        elif self.name == "ledgedash":
            if self.prev_state in (252, 253) and state not in (252, 253):
                self.left_ledge = f
            if self.left_ledge is not None:
                if f - self.left_ledge > 90 or state < 14:
                    self.left_ledge = None
                elif int(r["airborne"]) == 0 and (
                    state in (14, 15, 16, 17, 18, 19, 20, 21) or int(r["iasa"])
                ):
                    invuln = int(r["intangibility"])
                    self.message = f"{invuln} frame{'s' if invuln != 1 else ''} of intangibility remaining on the first actionable grounded frame"
                    self.left_ledge = None
        elif self.name == "wavedash":
            if state == 24 and self.prev_state != 24:
                self.takeoff = (f, x)
                self.dodged = False
            if state == 236 and self.takeoff:
                self.dodged = True
            if state == 43 and self.prev_state != 43 and self.dodged and self.takeoff:
                self.landing = (f, x)
                self.message = (
                    f"Landed {f - self.takeoff[0]} frames after jumpsquat began"
                )
                self.dodged = False
            if self.prev_state == 43 and state != 43 and self.landing:
                self.message += f"  ·  slid {abs(x - self.landing[1]):.1f} stage units during landing lag"
                self.landing = None
        elif self.name == "lcancel":
            if state in range(70, 75) and state != self.prev_state:
                result = int(r.get("l_cancel") or r.get("lcancel") or 0)
                if result in (1, 2):
                    self.count += 1
                    self.successes += int(result == 1)
                    self.message = f"{'L-cancel' if result == 1 else 'Missed'}  ·  {self.successes} of {self.count} landings"
        self.prev_state = state
