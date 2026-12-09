#!/usr/bin/env python3
"""rf_motion.py — passive RF motion score for the ODJI Sparrow2 SDR.

Polls ``analog.status`` and turns changes in signal level, H-sync and the
per-chain AUTO scan into a 0..1 motion score.  No transmitter is required: a
person moving through the room changes the multipath pattern, and a VTX or
ambient 5.8 GHz source makes that visible.

This is a coarse, fun metric, not a calibrated presence sensor.

Examples
--------
    ./rf_motion.py                 # live, 5 Hz
    ./rf_motion.py --once --json
    ./rf_motion.py --window 30 --interval 0.1

MIT, original code.  Own hardware only.
"""
from __future__ import annotations

import argparse
import json
import statistics
import sys
import time
from collections import deque
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import odji_app_common as odji  # noqa: E402


def sample_from_status(status: dict[str, str], t: float) -> dict:
    def as_int(key: str, default: int = 0) -> int:
        try:
            return int(float(status.get(key, default)))
        except ValueError:
            return default

    return {
        "t": t,
        "signal_db": as_int("signal_db", -110),
        "hsync": as_int("hsync", 0),
        "cvbs": as_int("cvbs", 0),
        "scan": odji.parse_ant_scan(status.get("ant_scan", "")),
    }


def compute_metrics(samples: list[dict]) -> dict:
    if len(samples) < 2:
        return {"motion_score": 0.0, "rms_var": 0.0, "hsync_var": 0.0,
                "scan_delta": 0.0, "samples": len(samples)}

    sig = [s["signal_db"] for s in samples]
    hs = [s["hsync"] for s in samples]
    rms_var = statistics.pvariance(sig)
    hsync_var = statistics.pvariance(hs)

    deltas = []
    for a, b in zip(samples, samples[1:]):
        common = set(a["scan"]) & set(b["scan"])
        if common:
            deltas.append(sum(abs(a["scan"][m] - b["scan"][m]) for m in common) / len(common))
    scan_delta = statistics.fmean(deltas) if deltas else 0.0

    # Weighted, saturating mix: level variance 50%, H-sync variance 30%,
    # per-chain scan change 20%.  Each term is clamped before weighting.
    score = (0.5 * min(rms_var / 100.0, 1.0)
             + 0.3 * min(hsync_var / 2000.0, 1.0)
             + 0.2 * min(scan_delta / 200.0, 1.0))
    score = max(0.0, min(1.0, score))
    return {
        "motion_score": round(score, 3),
        "rms_var": round(rms_var, 3),
        "hsync_var": round(hsync_var, 3),
        "scan_delta": round(scan_delta, 3),
        "samples": len(samples),
    }


def render_text(status: dict[str, str], metrics: dict, width: int = 20) -> str:
    filled = int(round(metrics["motion_score"] * width))
    bar = "#" * filled + "." * (width - filled)
    lines = [
        f"ODJI RF motion  route={status.get('route', '?')}  "
        f"ant={status.get('ant_mode', '?')}  signal={status.get('signal_db', '?')} dBm  "
        f"hsync={status.get('hsync', '?')}  cvbs={status.get('cvbs', '?')}",
        f"motion [{bar}] {metrics['motion_score']:.2f}",
        f"rms_var={metrics['rms_var']:.2f} dB^2  hsync_var={metrics['hsync_var']:.2f}  "
        f"scan_delta={metrics['scan_delta']:.1f}  samples={metrics['samples']}",
    ]
    return "\n".join(lines)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Passive RF motion score for ODJI.")
    ap.add_argument("--status-file", help="read analog.status from this file instead of adb")
    ap.add_argument("--adb", default="adb")
    ap.add_argument("--serial")
    ap.add_argument("--interval", type=float, default=0.2)
    ap.add_argument("--window", type=int, default=20)
    ap.add_argument("--once", action="store_true")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--width", type=int, default=20)
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.window < 2:
        print("error: --window must be >= 2", file=sys.stderr)
        return 2
    if args.interval <= 0:
        print("error: --interval must be > 0", file=sys.stderr)
        return 2

    history: deque[dict] = deque(maxlen=args.window)
    try:
        while True:
            text = odji.read_text(args.status_file, odji.STATUS_PATH, args.adb, args.serial)
            status = odji.parse_status(text)
            history.append(sample_from_status(status, time.monotonic()))
            metrics = compute_metrics(list(history))
            if args.json:
                print(json.dumps({"status": status, "metrics": metrics}, indent=2,
                                 sort_keys=True))
                return 0
            if sys.stdout.isatty() and not args.once:
                sys.stdout.write("\x1b[2J\x1b[H")
            print(render_text(status, metrics, args.width))
            sys.stdout.flush()
            if args.once:
                return 0
            time.sleep(args.interval)
    except KeyboardInterrupt:
        return 0
    except odji.AppError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
