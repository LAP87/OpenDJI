#!/usr/bin/env python3
"""Bumblebee EdgeTX USB-HID capture parser and canonical RC state mapper.

Gate 0 for the Neo 2 RC spoof: this file is host-only, uses stdlib only, and
turns `getevent -lt /dev/input/eventN` captures (or live-style event lines)
into canonical roll/pitch/throttle/yaw, the SB 3-position mode switch and
button state.

Verified live on a Jumper Bumblebee (EdgeTX USB Joystick mode) attached to a
Xiaomi Alioth: VID/PID 1209:4f54, HID report descriptor = 24 buttons + 8
16-bit axes 0..2048 (EdgeTX HID_JOYSTICK_ReportDesc). Linux maps HID X/Y/Z/
Rx/Ry/Rz/Slider/Dial to ABS_X/Y/Z/RX/RY/RZ/THROTTLE/RUDDER = EdgeTX CH1..CH8.
HID buttons 1..24 map to channels 9..32 (button active while channel > 0).

Live axis mapping (see analysis/subagents/neo2-rc-spoof/bumblebee-hid-live-alioth.md):
  ABS_X  = roll  (CH1)      ABS_Y  = pitch (CH2)
  ABS_Z  = throttle (CH3)   ABS_RX = yaw   (CH4)
  ABS_RZ = SB 3-position switch (CH6): low=0, mid=1024, high=2048
  ABS_RY = SF latching switch (CH5): 0/2048, user-designated ARM switch
  ABS_THROTTLE (CH7), ABS_RUDDER (CH8): other aux controls

This tool does not open any device; use `getevent -lt` on-device/adb and feed
the log to `parse`/`replay`. No radio/RF, no injection.
"""
from __future__ import annotations

import argparse
import json
import math
import pathlib
import re
import sys
from dataclasses import dataclass, field
from typing import Iterable

ABS_MIN = 0
ABS_MAX = 2048
ABS_CENTER = 1024
DEFAULT_DEADBAND = 0.03
MODE_DEBOUNCE_MS = 80.0

# Linux EV_ABS codes for the 8 EdgeTX USB-joystick axes.
ABS_CODES = {
    "ABS_X": 0x00,
    "ABS_Y": 0x01,
    "ABS_Z": 0x02,
    "ABS_RX": 0x03,
    "ABS_RY": 0x04,
    "ABS_RZ": 0x05,
    "ABS_THROTTLE": 0x06,
    "ABS_RUDDER": 0x07,
}
ABS_BY_CODE = {v: k for k, v in ABS_CODES.items()}
CHANNEL_AXIS = {
    1: "ABS_X",
    2: "ABS_Y",
    3: "ABS_Z",
    4: "ABS_RX",
    5: "ABS_RY",
    6: "ABS_RZ",
    7: "ABS_THROTTLE",
    8: "ABS_RUDDER",
}

# Linux evdev names seen on Alioth for HID buttons 1..24 -> EdgeTX CH9..CH32.
# The first 16 names follow Linux hid-input gamepad mapping; the rest are
# BTN_TRIGGER_HAPPY1..8. Kept as names so captures stay readable.
BUTTON_NAMES = [
    "BTN_GAMEPAD",   # HID button 1  (BTN_SOUTH alias)
    "BTN_EAST",      # 2
    "BTN_C",         # 3
    "BTN_NORTH",     # 4
    "BTN_WEST",      # 5
    "BTN_Z",         # 6
    "BTN_TL",        # 7
    "BTN_TR",        # 8
    "BTN_TL2",       # 9
    "BTN_TR2",       # 10
    "BTN_SELECT",    # 11
    "BTN_START",     # 12
    "BTN_MODE",      # 13
    "BTN_THUMBL",    # 14
    "BTN_THUMBR",    # 15
    "0x13f",         # 16 (Linux BTN_* 0x13f)
    "BTN_TRIGGER_HAPPY",   # 17
    "BTN_TRIGGER_HAPPY2",  # 18
    "BTN_TRIGGER_HAPPY3",  # 19
    "BTN_TRIGGER_HAPPY4",  # 20
    "BTN_TRIGGER_HAPPY5",  # 21
    "BTN_TRIGGER_HAPPY6",  # 22
    "BTN_TRIGGER_HAPPY7",  # 23
    "BTN_TRIGGER_HAPPY8",  # 24
]
BUTTON_CHANNEL = {name: 9 + i for i, name in enumerate(BUTTON_NAMES)}

# Default SB switch mapping: low=Normal, mid=Sport, high=Manual.
MODE_LABELS = ("NORMAL", "SPORT", "MANUAL")

# Linux key numeric codes for names used in captures (for numeric getevent).
_KEY_NUM = {
    "BTN_GAMEPAD": 0x130, "BTN_SOUTH": 0x130, "BTN_EAST": 0x131,
    "BTN_C": 0x132, "BTN_NORTH": 0x133, "BTN_WEST": 0x134, "BTN_Z": 0x135,
    "BTN_TL": 0x136, "BTN_TR": 0x137, "BTN_TL2": 0x138, "BTN_TR2": 0x139,
    "BTN_SELECT": 0x13A, "BTN_START": 0x13B, "BTN_MODE": 0x13C,
    "BTN_THUMBL": 0x13D, "BTN_THUMBR": 0x13E, "0x13f": 0x13F,
    "BTN_TRIGGER_HAPPY": 0x2C0, "BTN_TRIGGER_HAPPY2": 0x2C1,
    "BTN_TRIGGER_HAPPY3": 0x2C2, "BTN_TRIGGER_HAPPY4": 0x2C3,
    "BTN_TRIGGER_HAPPY5": 0x2C4, "BTN_TRIGGER_HAPPY6": 0x2C5,
    "BTN_TRIGGER_HAPPY7": 0x2C6, "BTN_TRIGGER_HAPPY8": 0x2C7,
}
_NUM_KEY = {v: k for k, v in _KEY_NUM.items()}
_NUM_KEY[0x130] = "BTN_GAMEPAD"  # prefer the name getevent prints on Alioth


@dataclass(frozen=True)
class Event:
    t: float
    kind: str          # "ABS" or "KEY"
    code: str
    value: int


@dataclass
class CanonicalState:
    roll: float = 0.0
    pitch: float = 0.0
    throttle: float = 0.0       # unipolar 0..1, 0 = stick at bottom
    yaw: float = 0.0
    mode: str = "NORMAL"
    arm_switch: bool = False
    buttons: set[str] = field(default_factory=set)
    raw: dict[str, int] = field(default_factory=dict)

    def as_dict(self) -> dict:
        return {
            "roll": round(self.roll, 4),
            "pitch": round(self.pitch, 4),
            "throttle": round(self.throttle, 4),
            "yaw": round(self.yaw, 4),
            "mode": self.mode,
            "arm_switch": self.arm_switch,
            "buttons": sorted(self.buttons),
            "raw": dict(self.raw),
        }


_LINE_RE = re.compile(
    r"^\[\s*(?P<t>\d+(?:\.\d+)?)\]\s+(?P<type>EV_\w+)\s+(?P<code>\S+)\s+(?P<val>\S+)"
)


def _parse_key_value(raw: str) -> int | None:
    tok = raw.strip()
    up = tok.upper()
    if up == "DOWN":
        return 1
    if up == "UP":
        return 0
    if up == "REPEAT":
        return 2
    try:
        return int(tok, 16)
    except ValueError:
        return None


def parse_getevent(text: str) -> list[Event]:
    """Parse `getevent -lt` text into ABS/KEY events, ignoring SYN/MSC/device lines."""
    events: list[Event] = []
    for line in text.splitlines():
        m = _LINE_RE.match(line.strip())
        if not m:
            continue
        t = float(m.group("t"))
        typ = m.group("type")
        code = m.group("code")
        if typ == "EV_ABS":
            try:
                val = int(m.group("val"), 16)
            except ValueError:
                continue
            if code.isdigit():
                # getevent prints numeric codes in hex without 0x (e.g. 000a).
                try:
                    code = ABS_BY_CODE.get(int(code, 16), code)
                except ValueError:
                    pass
            events.append(Event(t, "ABS", code, val))
        elif typ == "EV_KEY":
            val = _parse_key_value(m.group("val"))
            if val is None:
                continue
            if code.isdigit():
                try:
                    code = _NUM_KEY.get(int(code, 16), code)
                except ValueError:
                    pass
            events.append(Event(t, "KEY", code, val))
    return events


def clamp(v: float, lo: float = -1.0, hi: float = 1.0) -> float:
    return lo if v < lo else hi if v > hi else v


def normalize_centered(raw: int, deadband: float = DEFAULT_DEADBAND) -> float:
    """0..2048 center 1024 -> [-1, 1], with a symmetric center deadband."""
    v = clamp((raw - ABS_CENTER) / float(ABS_CENTER))
    return 0.0 if abs(v) < deadband else v


def normalize_throttle(raw: int) -> float:
    """0..2048 bottom-to-top -> [0, 1]."""
    return clamp(raw / float(ABS_MAX), 0.0, 1.0)


def mode_from_raw(raw: int) -> str:
    """Map the SB 3-position switch raw value (0 / 1024 / 2048) to N/S/M."""
    # Nearest of the three nominal positions; mid threshold 512/1536.
    if raw < 512:
        return MODE_LABELS[0]
    if raw < 1536:
        return MODE_LABELS[1]
    return MODE_LABELS[2]


class ModeDebouncer:
    """Stable mode output: a new raw mode must persist for `debounce_ms`."""

    def __init__(self, debounce_ms: float = MODE_DEBOUNCE_MS,
                 labels: tuple[str, str, str] = MODE_LABELS):
        self.debounce_ms = debounce_ms
        self.labels = labels
        self._stable = labels[0]
        self._candidate: str | None = None
        self._since_ms: float | None = None

    def _mode_from_raw(self, raw: int) -> str:
        if raw < 512:
            return self.labels[0]
        if raw < 1536:
            return self.labels[1]
        return self.labels[2]

    def update(self, raw: int, t_ms: float) -> str:
        cand = self._mode_from_raw(raw)
        if cand == self._stable:
            self._candidate = None
            self._since_ms = None
            return self._stable
        if self.debounce_ms <= 0:
            self._stable = cand
            self._candidate = None
            self._since_ms = None
            return self._stable
        if cand != self._candidate:
            self._candidate = cand
            self._since_ms = t_ms
            return self._stable
        if self._since_ms is not None and t_ms - self._since_ms >= self.debounce_ms:
            self._stable = cand
            self._candidate = None
            self._since_ms = None
        return self._stable


class BumblebeeMapper:
    """Stateful mapper from evdev events to canonical RC state."""

    def __init__(self, deadband: float = DEFAULT_DEADBAND,
                 mode_debounce_ms: float = MODE_DEBOUNCE_MS,
                 roll_axis: str = "ABS_X", pitch_axis: str = "ABS_Y",
                 throttle_axis: str = "ABS_Z", yaw_axis: str = "ABS_RX",
                 mode_axis: str = "ABS_RZ", arm_axis: str = "ABS_RY",
                 arm_threshold: int = ABS_CENTER,
                 invert_roll: bool = False, invert_pitch: bool = False,
                 invert_throttle: bool = False, invert_yaw: bool = False):
        self.deadband = deadband
        self.axes = {
            "roll": roll_axis, "pitch": pitch_axis,
            "throttle": throttle_axis, "yaw": yaw_axis,
            "mode": mode_axis, "arm": arm_axis,
        }
        self.arm_threshold = arm_threshold
        self.invert = {
            "roll": invert_roll, "pitch": invert_pitch,
            "throttle": invert_throttle, "yaw": invert_yaw,
        }
        self.raw: dict[str, int] = {}
        self.buttons: set[str] = set()
        self._deb = ModeDebouncer(mode_debounce_ms)
        self._t0: float | None = None

    def reset_time(self) -> None:
        self._t0 = None

    def _ms(self, t: float) -> float:
        if self._t0 is None:
            self._t0 = t
        return (t - self._t0) * 1000.0

    def feed(self, ev: Event) -> CanonicalState | None:
        """Apply one event; returns state if an ABS event changed stick/mode."""
        if ev.kind == "KEY":
            if ev.value:
                self.buttons.add(ev.code)
            else:
                self.buttons.discard(ev.code)
            return None
        if ev.kind != "ABS":
            return None
        self.raw[ev.code] = ev.value
        return self.state(ev.t)

    def state(self, t: float | None = None, t_ms: float | None = None) -> CanonicalState:
        if t_ms is None:
            t_ms = self._ms(t if t is not None else 0.0)
        def get(name: str, default: int = ABS_CENTER) -> int:
            return self.raw.get(name, default)

        roll = normalize_centered(get(self.axes["roll"]), self.deadband)
        pitch = normalize_centered(get(self.axes["pitch"]), self.deadband)
        yaw = normalize_centered(get(self.axes["yaw"]), self.deadband)
        throttle = normalize_throttle(get(self.axes["throttle"], 0))
        if self.invert["roll"]:
            roll = -roll
        if self.invert["pitch"]:
            pitch = -pitch
        if self.invert["yaw"]:
            yaw = -yaw
        if self.invert["throttle"]:
            throttle = 1.0 - throttle
        mode = self._deb.update(get(self.axes["mode"], 0), t_ms)
        arm_switch = get(self.axes["arm"], 0) >= self.arm_threshold
        return CanonicalState(
            roll=roll, pitch=pitch, throttle=throttle, yaw=yaw, mode=mode,
            arm_switch=arm_switch,
            buttons=set(self.buttons), raw=dict(self.raw),
        )


def replay(events: Iterable[Event], mapper: BumblebeeMapper | None = None,
           only_changes: bool = True) -> list[tuple[float, CanonicalState]]:
    mapper = mapper or BumblebeeMapper()
    out: list[tuple[float, CanonicalState]] = []
    last_key = None
    for ev in events:
        st = mapper.feed(ev)
        if st is None:
            continue
        key = (round(st.roll, 3), round(st.pitch, 3),
               round(st.throttle, 3), round(st.yaw, 3), st.mode,
               st.arm_switch)
        if only_changes and key == last_key:
            continue
        last_key = key
        out.append((ev.t, st))
    return out


def summarize(events: list[Event]) -> dict:
    axes: dict[str, list[tuple[float, int]]] = {}
    keys: dict[str, list[tuple[float, int]]] = {}
    for ev in events:
        if ev.kind == "ABS":
            axes.setdefault(ev.code, []).append((ev.t, ev.value))
        elif ev.kind == "KEY":
            keys.setdefault(ev.code, []).append((ev.t, ev.value))
    axis_summary = {}
    for name, vals in sorted(axes.items()):
        v = [x[1] for x in vals]
        axis_summary[name] = {
            "count": len(vals), "min": min(v), "max": max(v),
            "first_t": round(vals[0][0], 3), "last_t": round(vals[-1][0], 3),
        }
    key_summary = {}
    for name, vals in sorted(keys.items()):
        downs = [t for t, x in vals if x == 1]
        key_summary[name] = {
            "downs": len(downs),
            "channel": BUTTON_CHANNEL.get(name),
            "first_t": round(vals[0][0], 3),
            "last_t": round(vals[-1][0], 3),
            "down_times": [round(t, 3) for t in downs[:20]],
        }
    return {"events": len(events), "axes": axis_summary, "keys": key_summary}


def _cmd_parse(args) -> int:
    text = pathlib.Path(args.log).read_text(errors="replace")
    events = parse_getevent(text)
    if args.mode == "summary":
        print(json.dumps(summarize(events), indent=2, sort_keys=True))
        return 0
    mapper = BumblebeeMapper(deadband=args.deadband)
    changes = replay(events, mapper, only_changes=True)
    if args.mode == "changes":
        for t, st in changes:
            print(f"{t:.3f} " + json.dumps(st.as_dict(), sort_keys=True))
        return 0
    # final state
    st = mapper.state(0.0)
    print(json.dumps(st.as_dict(), indent=2, sort_keys=True))
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("parse", help="parse a getevent -lt capture")
    p.add_argument("log")
    p.add_argument("--mode", choices=["summary", "changes", "final"],
                   default="summary")
    p.add_argument("--deadband", type=float, default=DEFAULT_DEADBAND)
    p.set_defaults(func=_cmd_parse)
    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
