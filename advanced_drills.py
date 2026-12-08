"""Training fixtures and per-frame scoring for two-fighter interactions."""

from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path

PRESETS = {
    "shield-advantage": (
        "Shield pressure and recovery",
        "Fox",
        "Marth",
        "Final Destination",
        "Attack Marth's shield. Each contact compares the first observed actionable frame for both fighters. Repeat with different aerial timing or spacing.",
    ),
    "tech-chase": (
        "Tech-chase follow-ups",
        "Sheik",
        "Fox",
        "Final Destination",
        "Grab and down-throw Fox, then chase his tech with a grab or hit. Change Opponent response to practice another tech direction. Retry to reset the setup.",
    ),
    "laser-powershield": (
        "Falco laser powershields",
        "Marth",
        "Falco",
        "Final Destination",
        "Face Falco and shield his grounded lasers. Repeated pulses in slot 1 drive Falco. Each reflection, normal shield hit, and damaging laser is counted.",
    ),
}


def settings_for(name):
    modes = {
        "shield-advantage": "shield",
        "tech-chase": "tech_out",
        "laser-powershield": "recorded",
    }
    if name not in modes:
        return {}
    return {
        "opponent_mode": modes[name],
        "loop": False,
        "slot": 1,
        "port": 0,
        "di": 0,
        "sdi": 0,
        "tech_response": 0,
        "getup": 0,
        "shield_response": 0,
        "feedback": "auto",
    }


def prepare(name, setup, slot_dir):
    # All three setups use the level center of Final Destination.
    gaps = {"laser-powershield": 24, "shield-advantage": 10, "tech-chase": 7}
    if name not in gaps:
        return
    gap = gaps[name]
    setup["spawns"] = [[0, -gap, 1, 1], [1, gap, 1, -1]]
    if name == "laser-powershield":
        slot_dir = Path(slot_dir)
        slot_dir.mkdir(parents=True, exist_ok=True)
        file = slot_dir / "slot1.pad"
        # The public slot remains editable; seed it only on first use.
        if not file.exists():
            inputs = [0] * 198
            for frame in (20, 83, 155):
                inputs[frame] = 0x0200  # physical B
            pads = b"".join(
                struct.pack("<HbbbbBB", btn, 0, 0, 0, 0, 0, 0) for btn in inputs
            )
            temporary = file.with_suffix(".drill.tmp")
            temporary.write_bytes(b"MLABSLO1" + struct.pack("<I", len(inputs)) + pads)
            temporary.replace(file)


@dataclass
class FighterFrame:
    state: int
    percent: float
    hitlag: float
    interruptible: bool
    reflections: int | None

    @classmethod
    def parse(cls, row):
        reflections = row.get("reflections")
        return cls(
            int(row["state"]),
            float(row["percent"]),
            float(row["hitlag"]),
            bool(int(row["iasa"])),
            int(reflections) if reflections is not None else None,
        )

    def can_act(self, previous, new_input=True):
        # IASA or a directly actionable locomotion / guard state. An immediate
        # new attack or grab can also demonstrate action on the transition frame.
        if self.hitlag > 0:
            return False
        if self.interruptible or self.state in (
            *range(14, 23),
            *range(25, 35),
            40,
            179,
        ):
            return True
        return (
            new_input
            and self.state != previous.state
            and self.state
            in (
                *range(44, 70),
                24,
                178,
                212,
                214,
                233,
                234,
                235,
                236,
            )
        )


class InteractionFeedback:
    def __init__(self, name, port, preset=True):
        self.name = name
        self.port = port
        self.preset = preset
        self.partial = {}
        self.read_frame = None
        self.last_frame = None
        self.previous = None
        self.contact = self.attacker_free = self.defender_free = None
        self.tech_start = self.tech_end = self.tech_kind = None
        self.caught = self.escaped = self.reflected = self.blocked = self.hit = 0
        self.message = PRESETS[name][4]

    def accept(self, row):
        frame, port = int(row["frame"]), int(row["port"])
        if frame != self.read_frame:
            self.partial = {}
            self.read_frame = frame
        self.partial[port] = FighterFrame.parse(row)
        if len(self.partial) < 2 or self.port not in self.partial:
            return self.message
        player = self.partial[self.port]
        opponent = next(f for p, f in self.partial.items() if p != self.port)
        # A rewind or skipped section starts a new attempt. Keep session totals.
        if self.last_frame is not None and frame != self.last_frame + 1:
            self.contact = self.tech_start = self.tech_end = None
            self.previous = None
        if self.previous:
            player_was, opponent_was = self.previous
            if self.name == "shield-advantage":
                self.shield(frame, player, opponent, player_was, opponent_was)
            elif self.name == "tech-chase":
                self.tech(frame, opponent, opponent_was)
            elif self.name == "laser-powershield":
                self.laser(player, player_was)
        self.previous = player, opponent
        self.last_frame = frame
        self.partial = {}
        return self.message

    def shield(self, frame, player, opponent, player_was, opponent_was):
        if opponent.state == 181 and opponent_was.state != 181:
            self.contact = frame
            self.attacker_free = self.defender_free = None
        if self.contact is None:
            return
        if self.attacker_free is None and player.can_act(
            player_was, new_input=frame > self.contact
        ):
            self.attacker_free = frame
        if (
            self.defender_free is None
            and opponent.state != 181
            and opponent.can_act(opponent_was)
        ):
            self.defender_free = frame
        if self.attacker_free is not None and self.defender_free is not None:
            advantage = self.defender_free - self.attacker_free
            self.message = (
                f"Shield advantage {advantage:+d}f  ·  You could act {self.attacker_free - self.contact}f "
                f"after contact, defender {self.defender_free - self.contact}f."
            )
            self.contact = None
        elif frame - self.contact > 150 or min(player.state, opponent.state) < 14:
            self.contact = None

    def tech(self, frame, opponent, previous):
        options = {
            199: "Tech in place",
            200: "Forward tech roll",
            201: "Backward tech roll",
        }
        if opponent.state in options and opponent.state != previous.state:
            self.tech_start, self.tech_kind, self.tech_end = (
                frame,
                options[opponent.state],
                None,
            )
            return
        if self.tech_start is None:
            return
        if opponent.state not in options and self.tech_end is None:
            self.tech_end = frame
        grabbed = opponent.state in {
            223,
            224,
            225,
            226,
            227,
            228,
        } and previous.state not in {223, 224, 225, 226, 227, 228}
        damaged = opponent.percent > previous.percent + 0.001
        if grabbed or damaged:
            self.caught += 1
            timing = f"{frame - self.tech_start}f from tech start"
            if self.tech_end is not None:
                timing += f", {frame - self.tech_end}f after tech exit"
            self.message = f"{self.tech_kind}  ·  {'Grab' if grabbed else 'Hit'} at {timing}  ·  {self.caught}/{self.caught + self.escaped} followed up"
            self.tech_start = None
        elif self.tech_end is not None and frame - self.tech_end >= 24:
            self.escaped += 1
            self.message = f"{self.tech_kind}  ·  No follow-up within 24f of tech exit  ·  {self.caught}/{self.caught + self.escaped} followed up"
            self.tech_start = None

    def laser(self, player, previous):
        if player.reflections is None or previous.reflections is None:
            return
        if not self.preset:
            if player.reflections > previous.reflections:
                self.reflected += player.reflections - previous.reflections
                self.message = f"Projectile reflections: {self.reflected}"
            return
        if player.reflections > previous.reflections:
            self.reflected += player.reflections - previous.reflections
            outcome = "Reflected"
        elif player.state == 181 and previous.state != 181:
            self.blocked += 1
            outcome = "Shielded"
        elif player.percent > previous.percent + 0.001:
            self.hit += 1
            outcome = "Hit"
        else:
            return
        self.message = f"{outcome}  ·  {self.reflected} reflected  /  {self.blocked} shielded  /  {self.hit} hit"
