#!/usr/bin/env python3
"""Parse aoacap kernel log lines from Alioth AOA captures (RC-N3 <=> DJI Fly).

Two line formats are supported:
  old:  <W|R> <req_len> <hex bytes...>
  new:  <ts_ns> <W|R> <req_len> <hex bytes...>

Each buffer is a sequence of LogicLink-wrapped DUML v1 frames:
  55 cc 49 57 <u32 LE inner_len> <DUML frame>
A single write may contain several concatenated LogicLink frames. The module
also logs stale f_accessory OUT-request buffers as `W 10240 ...`; those are
marked stale and excluded from app-write route counts.
"""
from __future__ import annotations

import argparse
import collections
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "duml"))
from duml.frame import decode  # noqa: E402

MAGIC = b"\x55\xcc\x49\x57"


@dataclass
class Frame:
    line: int
    ts: int | None
    direction: str
    req_len: int
    sender: int
    receiver: int
    seq: int
    cmd_type: int
    cmd_set: int
    cmd_id: int
    payload: bytes
    outer_len: int
    stale: bool

    @property
    def route(self) -> tuple[int, int, int, int, int]:
        return (self.sender, self.receiver, self.cmd_type,
                self.cmd_set, self.cmd_id)


def parse_lines(text: str) -> list[Frame]:
    frames: list[Frame] = []
    for lineno, raw in enumerate(text.splitlines(), 1):
        p = raw.split()
        if not p:
            continue
        if p[0] in ("W", "R"):
            ts = None
            direction, req_len = p[0], int(p[1])
            hexparts = p[2:]
        elif len(p) >= 4 and p[1] in ("W", "R"):
            ts = int(p[0])
            direction, req_len = p[1], int(p[2])
            hexparts = p[3:]
        else:
            continue
        buf = bytes.fromhex("".join(hexparts))
        off = 0
        while off + 8 <= len(buf) and buf[off:off + 4] == MAGIC:
            olen = int.from_bytes(buf[off + 4:off + 8], "little")
            inner = buf[off + 8:off + 8 + olen]
            if len(inner) != olen:
                break
            try:
                fr, used = decode(inner)
            except Exception:
                break
            if used != olen:
                break
            frames.append(Frame(
                line=lineno, ts=ts, direction=direction, req_len=req_len,
                sender=fr.sender, receiver=fr.receiver, seq=fr.seq,
                cmd_type=fr.cmd_type, cmd_set=fr.cmd_set, cmd_id=fr.cmd_id,
                payload=fr.payload, outer_len=olen,
                stale=(direction == "W" and req_len == 10240),
            ))
            off += 8 + olen
    return frames


def print_summary(frames: list[Frame]) -> None:
    complete = frames
    stale = [f for f in frames if f.stale]
    app = [f for f in complete if f.direction == "W" and not f.stale]
    rc = [f for f in complete if f.direction == "R"]
    print(f"frames={len(complete)} stale_W={len(stale)} "
          f"app_W={len(app)} rc_R={len(rc)}")
    ts = [f.ts for f in complete if f.ts is not None]
    if ts:
        print(f"timespan_s={(max(ts) - min(ts)) / 1e9:.3f}")
    for title, group in (("APP -> RC (genuine W)", app), ("RC -> APP (R)", rc)):
        print(f"\n== {title} ==")
        routes = collections.defaultdict(list)
        for f in group:
            routes[f.route].append(f)
        for route in sorted(routes, key=lambda r: (r[3], r[4], r[0], r[1])):
            fs = routes[route]
            s, r, t, cs, ci = route
            payloads = collections.Counter(f.payload for f in fs)
            lens = sorted({len(f.payload) for f in fs})
            uniq = len(payloads)
            sample = payloads.most_common(1)[0][0]
            print(f"{s:02x}->{r:02x} t={t:02x} {cs:02x}/{ci:02x} "
                  f"n={len(fs)} lens={lens} uniq={uniq} "
                  f"sample={sample.hex()[:160]}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("logs", nargs="+", type=Path)
    ap.add_argument("--csv", action="store_true",
                    help="emit all frames as CSV instead of a summary")
    args = ap.parse_args()
    frames: list[Frame] = []
    for path in args.logs:
        frames.extend(parse_lines(path.read_text()))
    if args.csv:
        print("ts_ns,dir,req_len,sender,receiver,seq,t,set,id,payload,stale")
        for f in frames:
            ts = "" if f.ts is None else str(f.ts)
            print(f"{ts},{f.direction},{f.req_len},{f.sender:02x},"
                  f"{f.receiver:02x},{f.seq:04x},{f.cmd_type:02x},"
                  f"{f.cmd_set:02x},{f.cmd_id:02x},{f.payload.hex()},"
                  f"{int(f.stale)}")
    else:
        print_summary(frames)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
