#!/usr/bin/env python3
"""blackbox_viewer.py — host-side FPV black box for the ODJI Sparrow2 SDR.

Keeps a ring of raw I/Q snapshots on the host.  It triggers the daemon's
existing ``capture`` command, pulls ``capture_*MHz.iq`` and prunes older
snapshots.  This is a snapshot ring (one capture per interval), not a gapless
DMA ring; a future core ``blackbox`` command can make it continuous.

Examples
--------
    ./blackbox_viewer.py --record 30 --ring 8
    ./blackbox_viewer.py --once --antenna mimo
    ./blackbox_viewer.py --list
    ./blackbox_viewer.py --list --json

MIT, original code.  Own hardware only.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import odji_app_common as odji  # noqa: E402

DEFAULT_DIR = Path.home() / ".odji" / "blackbox"


def snapshot_once(args: argparse.Namespace) -> Path:
    args.dir.mkdir(parents=True, exist_ok=True)
    odji.send_analog_cmd(args.adb, args.serial, [f"set-antenna {args.antenna}", "capture"])
    time.sleep(args.wait)
    remote = odji.newest_capture(args.adb, args.serial)
    stamp = time.strftime("%Y%m%d_%H%M%S")
    local = args.dir / f"snap_{stamp}_{int(time.time() * 1000) % 1000:03d}.iq"
    odji.pull(args.adb, args.serial, remote, local)
    prune(args.dir, args.ring)
    return local


def snapshots(directory: Path) -> list[Path]:
    return sorted(directory.glob("snap_*.iq"), key=lambda p: p.stat().st_mtime)


def prune(directory: Path, ring: int) -> list[Path]:
    files = snapshots(directory)
    removed = []
    while len(files) > max(1, ring):
        old = files.pop(0)
        old.unlink(missing_ok=True)
        removed.append(old)
    return removed


def summarize(path: Path) -> dict:
    iq = odji.load_iq(path)
    st0 = odji.lane_stats(iq, 0)
    st1 = odji.lane_stats(iq, 1)
    return {
        "file": path.name,
        "path": str(path),
        "bytes": path.stat().st_size,
        "mtime": int(path.stat().st_mtime),
        "rms0": round(st0["rms"], 2),
        "rms1": round(st1["rms"], 2),
    }


def list_snapshots(directory: Path) -> list[dict]:
    if not directory.exists():
        return []
    return [summarize(p) for p in snapshots(directory)]


def render_list(directory: Path, rows: list[dict]) -> str:
    lines = [f"ODJI blackbox ring  {directory}  ({len(rows)} snapshots)"]
    if not rows:
        lines.append("  (empty — run --record or --once)")
        return "\n".join(lines)
    lines.append(f"  {'#':>2}  {'file':<34} {'bytes':>8} {'rms0':>7} {'rms1':>7}  age")
    now = time.time()
    for i, r in enumerate(rows, 1):
        age = max(0, int(now - r["mtime"]))
        lines.append(f"  {i:>2}  {r['file']:<34} {r['bytes']:>8} "
                     f"{r['rms0']:>7.2f} {r['rms1']:>7.2f}  {age}s")
    return "\n".join(lines)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Host-side FPV black box for ODJI.")
    ap.add_argument("--dir", type=Path, default=DEFAULT_DIR)
    ap.add_argument("--adb", default="adb")
    ap.add_argument("--serial")
    ap.add_argument("--antenna", default="div",
                    help="antenna mode for each snapshot (default: div)")
    ap.add_argument("--wait", type=float, default=0.8)
    ap.add_argument("--ring", type=int, default=8, help="snapshots to keep (default: 8)")
    ap.add_argument("--record", type=float, metavar="SECONDS",
                    help="record snapshots for this many seconds")
    ap.add_argument("--interval", type=float, default=0.5)
    ap.add_argument("--once", action="store_true", help="take one snapshot")
    ap.add_argument("--list", action="store_true", help="list local snapshots")
    ap.add_argument("--json", action="store_true")
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.ring < 1:
        print("error: --ring must be >= 1", file=sys.stderr)
        return 2
    if args.interval <= 0:
        print("error: --interval must be > 0", file=sys.stderr)
        return 2

    try:
        if args.list:
            rows = list_snapshots(args.dir)
            if args.json:
                print(json.dumps({"dir": str(args.dir), "snapshots": rows}, indent=2,
                                 sort_keys=True))
            else:
                print(render_list(args.dir, rows))
            return 0

        if args.once or args.record is not None:
            end = time.monotonic() + (args.record or 0.0)
            count = 0
            while True:
                path = snapshot_once(args)
                count += 1
                if not args.json:
                    print(f"snapshot {count}: {path}")
                if args.once:
                    break
                if args.record is not None and time.monotonic() >= end:
                    break
                time.sleep(args.interval)
            if args.json:
                print(json.dumps({"dir": str(args.dir), "snapshots": list_snapshots(args.dir)},
                                 indent=2, sort_keys=True))
            return 0

        print(render_list(args.dir, list_snapshots(args.dir)))
        return 0
    except odji.AppError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
