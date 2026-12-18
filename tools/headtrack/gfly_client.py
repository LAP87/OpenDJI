#!/usr/bin/env python3
"""Host-side reader for the gfly_shim TCP pose stream (stdlib only)."""

from __future__ import annotations

import argparse
import socket
import time


def parse_pose(line: str):
    parts = line.split()
    if len(parts) < 22 or parts[0] != "Q":
        return None
    # Q tick seconds g gx gy gz a ax ay az q w x y z e roll pitch yaw t temp
    try:
        tick = int(parts[1])
        seconds = float(parts[2])
        qi = parts.index("q")
        ei = parts.index("e")
        q = tuple(float(x) for x in parts[qi + 1 : qi + 5])
        euler = tuple(float(x) for x in parts[ei + 1 : ei + 4])
        temperature = float(parts[-1])
    except (ValueError, IndexError):
        return None
    return tick, seconds, q, euler, temperature


def main() -> int:
    ap = argparse.ArgumentParser(description="Read pose lines from gfly_shim over TCP")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=39531)
    ap.add_argument("--seconds", type=float, default=5.0)
    ap.add_argument("--rate", type=float, default=0.0, help="max printed lines/s (0=all)")
    args = ap.parse_args()
    interval = 1.0 / args.rate if args.rate > 0 else 0.0
    last_print = 0.0
    count = 0
    t0 = time.monotonic()
    with socket.create_connection((args.host, args.port), timeout=3.0) as s:
        s.settimeout(1.0)
        buf = b""
        while time.monotonic() - t0 < args.seconds:
            try:
                data = s.recv(65536)
            except socket.timeout:
                continue
            if not data:
                break
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                pose = parse_pose(raw.decode("ascii", "replace"))
                if pose is None:
                    continue
                count += 1
                now = time.monotonic()
                if interval == 0.0 or now - last_print >= interval:
                    tick, sec, q, euler, temp = pose
                    print(f"t={sec:.3f}s tick={tick} q=({q[0]:.4f},{q[1]:.4f},{q[2]:.4f},{q[3]:.4f}) "
                          f"ypr=({euler[2]:.2f},{euler[1]:.2f},{euler[0]:.2f}) temp={temp:.2f}")
                    last_print = now
    elapsed = time.monotonic() - t0
    print(f"received {count} samples in {elapsed:.3f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
