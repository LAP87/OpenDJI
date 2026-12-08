#!/usr/bin/env python3
"""ant_compass.py — coarse RF direction finder for the ODJI Sparrow2 SDR.

Triggers a two-chain raw capture (or reads a saved one), computes the
cross-correlation phase between the two lanes and turns it into a rough bearing
for a chosen baseline.  This is an experimental, uncalibrated AoA: the chains
share the LO, but per-chain phase/gain is not factory-calibrated.

Examples
--------
    ./ant_compass.py                     # live, pair 0x0c, 5866 MHz
    ./ant_compass.py --antenna div13 --freq-mhz 5866
    ./ant_compass.py --capture /tmp/b8_mimo.iq --baseline-mm 25.8
    ./ant_compass.py --json

MIT, original code.  Own hardware only.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import odji_app_common as odji  # noqa: E402

PAIR_LABEL = {
    0x03: "01 (RX0+RX1)",
    0x05: "02 (RX0+ANT2)",
    0x06: "12 (RX1+ANT2)",
    0x09: "03 (RX0+ANT3)",
    0x0A: "13 (RX1+ANT3)",
    0x0C: "23 (ANT2+ANT3)",
}

ANT_MASK = {
    "mimo": 0x0C, "div": 0x0C, "combine": 0x0C,
    "mimo01": 0x03, "div01": 0x03, "combine01": 0x03,
    "mimo02": 0x05, "div02": 0x05, "combine02": 0x05,
    "mimo03": 0x09, "div03": 0x09, "combine03": 0x09,
    "mimo12": 0x06, "div12": 0x06, "combine12": 0x06,
    "mimo13": 0x0A, "div13": 0x0A, "combine13": 0x0A,
}


def antenna_mask(name: str) -> int:
    if name.lower().startswith("0x"):
        return int(name, 16) & 0x0F
    return ANT_MASK.get(name.lower(), 0x0C)


def direction_label(bearing: float) -> str:
    """Compass octant for a bearing in degrees (0=N, +E, -W)."""
    b = ((bearing + 360.0) % 360.0)
    names = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"]
    idx = int((b + 22.5) // 45.0) % 8
    return names[idx]


def render_compass(bearing: float, coherence: float) -> str:
    """A small 5x5 rose with a * marker in the bearing octant."""
    label = direction_label(bearing)
    grid = [
        [" ", " ", "N", " ", " "],
        [" ", "NW", "|", "NE", " "],
        ["W", "-", "+", "-", "E"],
        [" ", "SW", "|", "SE", " "],
        [" ", " ", "S", " ", " "],
    ]
    cell = {
        "N": (0, 2), "NE": (1, 3), "E": (2, 4), "SE": (3, 3),
        "S": (4, 2), "SW": (3, 1), "W": (2, 0), "NW": (1, 1),
    }[label]
    grid[cell[0]][cell[1]] = "*"
    lines = ["".join(row) for row in grid]
    conf = "high" if coherence >= 0.7 else "medium" if coherence >= 0.4 else "low"
    lines.append(f"needle: {label}  (coherence {coherence:.2f}, {conf} confidence)")
    return "\n".join(lines)


def build_report(stats: dict, mask: int, freq_mhz: float, baseline_mm: float,
                 invert: bool) -> dict:
    bearing = odji.bearing_deg(stats["phase_rad"], freq_mhz, baseline_mm)
    if invert:
        bearing = -bearing
    return {
        "mask": f"0x{mask:04x}",
        "pair": PAIR_LABEL.get(mask, "?"),
        "freq_mhz": freq_mhz,
        "baseline_mm": baseline_mm,
        "phase_deg": round(stats["phase_deg"], 2),
        "coherence": round(stats["coherence"], 3),
        "bearing_deg": round(bearing, 2),
        "direction": direction_label(bearing),
        "rms0": round(stats["rms0"], 2),
        "rms1": round(stats["rms1"], 2),
        "samples": stats["n"],
    }


def render_text(report: dict) -> str:
    lines = [
        f"ODJI antenna compass  pair={report['mask']} {report['pair']}",
        f"freq={report['freq_mhz']:.1f} MHz  baseline={report['baseline_mm']:.1f} mm  "
        f"phase={report['phase_deg']:+.1f} deg  coherence={report['coherence']:.2f}",
        f"rms0={report['rms0']:.1f}  rms1={report['rms1']:.1f}  "
        f"bearing={report['bearing_deg']:+.1f} deg",
        "",
        render_compass(report["bearing_deg"], report["coherence"]),
    ]
    return "\n".join(lines)


def capture_live(args: argparse.Namespace) -> Path:
    odji.send_analog_cmd(args.adb, args.serial, [f"set-antenna {args.antenna}", "capture"])
    time.sleep(args.wait)
    remote = odji.newest_capture(args.adb, args.serial)
    local = Path(tempfile.gettempdir()) / f"odji_compass_{int(time.time())}.iq"
    return odji.pull(args.adb, args.serial, remote, local)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Coarse RF direction finder for ODJI.")
    ap.add_argument("--capture", help="local raw int16 I/Q file (8 bytes per sample pair)")
    ap.add_argument("--adb", default="adb")
    ap.add_argument("--serial")
    ap.add_argument("--antenna", default="div",
                    help="pair mode to capture (default: div = ANT2+ANT3)")
    ap.add_argument("--freq-mhz", type=float, default=5866.0)
    ap.add_argument("--baseline-mm", type=float, default=25.8,
                    help="chain baseline in mm (default: lambda/2 at 5.8 GHz)")
    ap.add_argument("--wait", type=float, default=1.0)
    ap.add_argument("--invert", action="store_true", help="flip the bearing sign")
    ap.add_argument("--json", action="store_true")
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.baseline_mm <= 0:
        print("error: --baseline-mm must be > 0", file=sys.stderr)
        return 2
    try:
        path = Path(args.capture) if args.capture else capture_live(args)
        iq = odji.load_iq(path)
        stats = odji.pair_stats(iq)
        mask = antenna_mask(args.antenna)
        report = build_report(stats, mask, args.freq_mhz, args.baseline_mm, args.invert)
        if args.json:
            print(json.dumps(report, indent=2, sort_keys=True))
        else:
            print(render_text(report))
        return 0
    except odji.AppError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
