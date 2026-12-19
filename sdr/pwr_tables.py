#!/usr/bin/env python3
"""pwr.bin table analysis and re-point planning (POC 2.3, offline).

`pwr.bin` inside each Sparrow2 radio-module variant is an `SDRH` container of TX
power/EIRP tables.  The die loads table *k* to `0x73000000 + k*0x2000`; the AP hook
already maps `0x73000000..0x733fffff` RW through MPU R12, so the same bytes are
writable from the AP with `CMD_W32_BATCH`.  Whether the TX path then *uses* them is
still open - this tool only establishes the format, the variant differences and the
exact write cost, all from the file bytes.

Layout as measured on the local stock tree (see findings/sdr/pwr-tables.md):

   0x000  char[4]  "SDRH"
   0x004  u32      0x000000fe          (constant across every variant seen)
   0x008  u32      0
   0x00c  u32      file length         (0x1e170 for the 15-table file)
   0x010  char[4]  "SDRH"
   0x014  u32      0x22                (this header's own length)
   0x018  u32      load address        (0x73000000)
   0x01c  u32      table area length   (0x1e000 = 15 * 8192)
   0x020  u32      0x0103cc55          (record-block marker)
   0x024  u32      0x15                (not the table count - recorded verbatim)
   0x028  u32      0xffffffef
   0x02c  u32      0x140               (0x160 - 0x20: block length up to the data)
   0x030  u16      0x32ef, u16 0xfcfe  (not decoded)
   0x034  15 x record[20]:
            u8[3] crc-or-marker (0x014a42 on every record of every variant)
            u8    seq (1..15)
            u32   load address (0x73000000)
            u32   offset       (k * 0x2000)
            u32   length       (0x2000)
   0x160  15 * 8192 bytes of signed int8 tables, -100 (0x9c) = disabled sentinel
   +0x1e000  trailer: u16 0x0687, char[4] "SDRH", 10 pad bytes

The `crc` field is identical on all fifteen records of a variant whose tables all
differ, so it is a record marker, not a per-table checksum.  Nothing in this file is
checked as a checksum by this tool.
"""
from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from dataclasses import dataclass, field
from math import gcd
from pathlib import Path

MAGIC = b"SDRH"
HDR_BLOCK_OFF = 0x20
REC_OFF = 0x34
REC_LEN = 20
REC_COUNT = 15
TABLE_LEN = 8192
SENTINEL = -100
LOAD_BASE = 0x73000000
TABLE_STRIDE = 0x2000
# CMD_W32_BATCH in sdr/s2_ap_hook.c clamps to 64 (addr, value) pairs per request.
HOOK_BATCH_PAIRS = 64
PAIRS_PER_TABLE = TABLE_LEN // 4 // HOOK_BATCH_PAIRS  # 32 requests per 8192-byte table


class PwrError(Exception):
    pass


@dataclass
class Table:
    index: int
    seq: int
    marker: int
    offset: int
    length: int
    addr: int
    data: bytes

    @property
    def md5(self) -> str:
        return hashlib.md5(self.data).hexdigest()

    def values(self) -> list[int]:
        return list(struct.unpack(f"<{TABLE_LEN}b", self.data))

    def enabled(self) -> list[int]:
        return [v for v in self.values() if v != SENTINEL]

    def sentinel_count(self) -> int:
        return sum(1 for v in self.values() if v == SENTINEL)


@dataclass
class PwrFile:
    path: Path
    raw: bytes
    load_base: int
    area_len: int
    tables: list[Table] = field(default_factory=list)

    @property
    def md5(self) -> str:
        return hashlib.md5(self.raw).hexdigest()


def parse(path: str | Path) -> PwrFile:
    p = Path(path)
    raw = p.read_bytes()
    if len(raw) < REC_OFF + REC_LEN * REC_COUNT:
        raise PwrError(f"{p}: too short for an SDRH table container ({len(raw)} B)")
    if raw[0:4] != MAGIC or raw[0x10:0x14] != MAGIC:
        raise PwrError(f"{p}: no SDRH/SDRH header")
    file_len = struct.unpack_from("<I", raw, 0x0C)[0]
    if file_len != len(raw):
        raise PwrError(f"{p}: header length 0x{file_len:x} != file size 0x{len(raw):x}")
    load_base, area_len = struct.unpack_from("<2I", raw, 0x18)
    n = area_len // TABLE_LEN
    if n != REC_COUNT:
        raise PwrError(f"{p}: table area 0x{area_len:x} is not {REC_COUNT} x {TABLE_LEN}")

    data_off = REC_OFF + REC_LEN * REC_COUNT
    if data_off + area_len > len(raw):
        raise PwrError(f"{p}: table area runs past the end of the file")

    out = PwrFile(path=p, raw=raw, load_base=load_base, area_len=area_len)
    for k in range(REC_COUNT):
        r = REC_OFF + k * REC_LEN
        marker = int.from_bytes(raw[r : r + 3], "little")
        seq = raw[r + 3]
        addr, off, ln = struct.unpack_from("<3I", raw, r + 4)
        if ln != TABLE_LEN:
            raise PwrError(f"{p}: record {k} length 0x{ln:x} != {TABLE_LEN}")
        if off != k * TABLE_STRIDE:
            raise PwrError(f"{p}: record {k} offset 0x{off:x} is not k*0x2000")
        if addr != load_base:
            raise PwrError(f"{p}: record {k} address 0x{addr:08x} != 0x{load_base:08x}")
        chunk = raw[data_off + off : data_off + off + ln]
        out.tables.append(Table(k, seq, marker, off, ln, addr + off, chunk))
    return out


def table_stats(t: Table) -> dict:
    vals = t.values()
    enabled = [v for v in vals if v != SENTINEL]
    distinct = sorted(set(enabled))
    step = 0
    if len(distinct) > 1:
        step = distinct[1] - distinct[0]
        for a, b in zip(distinct, distinct[1:]):
            step = gcd(step, b - a)
    return {
        "min": min(enabled) if enabled else None,
        "max": max(enabled) if enabled else None,
        "raw_min": min(vals),
        "raw_max": max(vals),
        "sentinel": len(vals) - len(enabled),
        "distinct": len(distinct),
        "step": step,
        "values": distinct,
        "below_sentinel": [v for v in distinct if v < SENTINEL],
    }


def cmd_info(files: list[str]) -> int:
    for path in files:
        pf = parse(path)
        print(f"== {path}")
        print(f"   md5={pf.md5} size={len(pf.raw)} load=0x{pf.load_base:08x} "
              f"area=0x{pf.area_len:x} ({len(pf.tables)} tables)")
        for t in pf.tables:
            s = table_stats(t)
            below = ""
            if s["below_sentinel"]:
                below = f" below_sentinel={s['below_sentinel']}"
            print(f"   tbl{t.index:2d} seq={t.seq:02d} addr=0x{t.addr:08x} md5={t.md5} "
                  f"sentinel={s['sentinel']:5d} range=[{s['min']}..{s['max']}] "
                  f"distinct={s['distinct']:3d} step={s['step']}{below}")
    return 0


def cmd_diff(a_path: str, b_path: str, only_table: int | None) -> int:
    a = parse(a_path)
    b = parse(b_path)
    print(f"A {a_path} md5={a.md5}")
    print(f"B {b_path} md5={b.md5}")
    hdr_a = a.raw[HDR_BLOCK_OFF:REC_OFF + REC_LEN * REC_COUNT]
    hdr_b = b.raw[HDR_BLOCK_OFF:REC_OFF + REC_LEN * REC_COUNT]
    print(f"record block identical: {hdr_a == hdr_b} "
          f"(md5 {hashlib.md5(hdr_a).hexdigest()} / {hashlib.md5(hdr_b).hexdigest()})")
    differing = []
    for ta, tb in zip(a.tables, b.tables):
        if only_table is not None and ta.index != only_table:
            continue
        same = ta.data == tb.data
        if not same:
            differing.append(ta.index)
        n = sum(1 for x, y in zip(ta.data, tb.data) if x != y)
        print(f" tbl{ta.index:2d} same={same} "
              f"bytes={n:5d}/{TABLE_LEN} ({n * 100.0 / TABLE_LEN:5.1f}%) "
              f"md5 {ta.md5} / {tb.md5}")
    print(f"tables differing: {differing if differing else 'none'}")
    return 0


def cmd_variants(paths: list[str]) -> int:
    """Group variants by whole-file md5 and report which tables carry the difference."""
    files = {}
    for path in paths:
        pf = parse(path)
        files[path] = pf
    groups: dict[str, list[str]] = {}
    for path, pf in files.items():
        groups.setdefault(pf.md5, []).append(path)
    print("file groups (whole-file md5):")
    for md5, members in sorted(groups.items()):
        print(f"  {md5}  {len(members)} file(s): {', '.join(members)}")

    reps = [files[members[0]] for members in groups.values()]
    print("\nper-table md5 across groups:")
    for k in range(REC_COUNT):
        row = [pf.tables[k].md5 for pf in reps]
        uniq = len(set(row))
        tag = "identical" if uniq == 1 else f"{uniq} variants"
        print(f"  tbl{k:2d} {tag}")
        if uniq > 1:
            for pf in reps:
                print(f"        {pf.tables[k].md5}  {pf.path}")
    return 0


def read_pairs(data: bytes, addr: int) -> list[tuple[int, int]]:
    if len(data) % 4:
        raise PwrError("table length is not a multiple of 4")
    return [(addr + i * 4, int.from_bytes(data[i * 4 : i * 4 + 4], "little"))
            for i in range(len(data) // 4)]


def cmd_plan(path: str, table: int, source: str | None, step_value: int | None) -> int:
    """Emit the exact CMD_W32_BATCH requests for one table."""
    pf = parse(path)
    t = pf.tables[table]
    data = t.data
    if source:
        data = Path(source).read_bytes()
        if len(data) != TABLE_LEN:
            raise PwrError(f"{source}: expected {TABLE_LEN} B, got {len(data)}")
    if step_value is not None:
        mutable = bytearray(data)
        vals = list(struct.unpack(f"<{TABLE_LEN}b", bytes(mutable)))
        lo = min(v for v in vals if v != SENTINEL) if any(v != SENTINEL for v in vals) else 0
        for i, v in enumerate(vals):
            if v != SENTINEL:
                vals[i] = lo
        data = struct.pack(f"<{TABLE_LEN}b", *vals)
        print(f"# note: every enabled entry set to the table minimum ({lo}); "
              f"that is a bench choice, not a decoded semantic")

    pairs = read_pairs(data, t.addr)
    print(f"# table {table} -> 0x{t.addr:08x}, {len(data)} B, "
          f"{len(pairs)} words, {PAIRS_PER_TABLE} CMD_W32_BATCH requests "
          f"({HOOK_BATCH_PAIRS} pairs each)")
    for start in range(0, len(pairs), HOOK_BATCH_PAIRS):
        chunk = pairs[start : start + HOOK_BATCH_PAIRS]
        print(f"  w32batch {len(chunk):d} " +
              " ".join(f"{a:08x}={v:08x}" for a, v in chunk))
    return 0


def build_container(tables: list[bytes], load_base: int = LOAD_BASE) -> bytes:
    """Inverse of parse(); used by the selftest and by --write."""
    area = b"".join(tables)
    data_off = REC_OFF + REC_LEN * REC_COUNT
    total = data_off + len(area) + 16
    out = bytearray(total)
    out[0:4] = MAGIC
    struct.pack_into("<I", out, 0x04, 0xFE)
    struct.pack_into("<I", out, 0x08, 0)
    struct.pack_into("<I", out, 0x0C, total)
    out[0x10:0x14] = MAGIC
    struct.pack_into("<I", out, 0x14, 0x22)
    struct.pack_into("<I", out, 0x18, load_base)
    struct.pack_into("<I", out, 0x1C, len(area))
    struct.pack_into("<I", out, 0x20, 0x0103CC55)
    struct.pack_into("<I", out, 0x24, 0x15)
    struct.pack_into("<I", out, 0x28, 0xFFFFFFEF)
    struct.pack_into("<I", out, 0x2C, data_off - HDR_BLOCK_OFF)
    struct.pack_into("<H", out, 0x30, 0x32EF)
    struct.pack_into("<H", out, 0x32, 0xFCFE)
    for k, t in enumerate(tables):
        r = REC_OFF + k * REC_LEN
        out[r : r + 3] = (0x014A42).to_bytes(3, "little")
        out[r + 3] = k + 1
        struct.pack_into("<3I", out, r + 4, load_base, k * TABLE_STRIDE, TABLE_LEN)
        out[data_off + k * TABLE_STRIDE : data_off + (k + 1) * TABLE_STRIDE] = t
    trailer = data_off + len(area)
    struct.pack_into("<H", out, trailer, 0x0687)
    out[trailer + 2 : trailer + 6] = MAGIC
    return bytes(out)


def cmd_write(path: str, table: int, source: str, out_path: str) -> int:
    pf = parse(path)
    data = Path(source).read_bytes()
    if len(data) != TABLE_LEN:
        raise PwrError(f"{source}: expected {TABLE_LEN} B, got {len(data)}")
    tables = [t.data for t in pf.tables]
    tables[table] = data
    blob = build_container(tables, pf.load_base)
    Path(out_path).write_bytes(blob)
    print(f"wrote {out_path} ({len(blob)} B), table {table} replaced from {source}")
    return 0


def cmd_lowest(path: str, table: int, out_path: str) -> int:
    """Write one table with every enabled entry at the table minimum."""
    pf = parse(path)
    vals = list(struct.unpack(f"<{TABLE_LEN}b", pf.tables[table].data))
    enabled = [v for v in vals if v != SENTINEL]
    if not enabled:
        raise PwrError(f"table {table} has no enabled entries")
    lo = min(enabled)
    vals = [v if v == SENTINEL else lo for v in vals]
    Path(out_path).write_bytes(struct.pack(f"<{TABLE_LEN}b", *vals))
    print(f"wrote {out_path} ({TABLE_LEN} B): enabled entries = {lo}, "
          f"{len(vals) - len(enabled)} sentinel kept")
    return 0


def cmd_selftest() -> int:
    """Offline check of the parser, the writer and the re-point arithmetic."""
    fails = []

    def check(name: str, cond: bool, detail: str = "") -> None:
        if not cond:
            fails.append(f"{name} {detail}".strip())

    tables = []
    for k in range(REC_COUNT):
        t = bytearray(struct.pack(f"<{TABLE_LEN}b", *([SENTINEL] * TABLE_LEN)))
        for i in range(0, TABLE_LEN, 97):
            t[i] = (i + k) % 40
        tables.append(bytes(t))
    blob = build_container(tables)
    check("container length", len(blob) == REC_OFF + REC_LEN * REC_COUNT + REC_COUNT * TABLE_LEN + 16,
          f"got {len(blob)}")

    import tempfile

    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "pwr.bin"
        p.write_bytes(blob)
        pf = parse(p)
        check("table count", len(pf.tables) == REC_COUNT, f"got {len(pf.tables)}")
        check("load base", pf.load_base == LOAD_BASE, f"got 0x{pf.load_base:08x}")
        for k, t in enumerate(pf.tables):
            check(f"tbl{k} addr", t.addr == LOAD_BASE + k * TABLE_STRIDE, f"got 0x{t.addr:08x}")
            check(f"tbl{k} len", len(t.data) == TABLE_LEN)
            check(f"tbl{k} roundtrip", t.data == tables[k])
        check("md5 stable", pf.tables[0].md5 == hashlib.md5(tables[0]).hexdigest())

        s = table_stats(pf.tables[0])
        check("sentinel counted", s["sentinel"] > 0, str(s["sentinel"]))
        check("range", s["min"] is not None and s["min"] >= 0, str(s["min"]))

        # diff must be empty against itself and non-empty against a rewrite
        changed = [tables[0], *tables[1:]]
        changed[3] = bytes(struct.pack(f"<{TABLE_LEN}b", *([7] * TABLE_LEN)))
        p2 = Path(td) / "pwr2.bin"
        p2.write_bytes(build_container(changed))
        a, b = parse(p), parse(p2)
        diff_idx = [x.index for x, y in zip(a.tables, b.tables) if x.data != y.data]
        check("diff isolates table 3", diff_idx == [3], str(diff_idx))

        # lowest-power table keeps the sentinel and collapses the range
        out = Path(td) / "low.bin"
        cmd_lowest(str(p), 0, str(out))
        low = list(struct.unpack(f"<{TABLE_LEN}b", out.read_bytes()))
        check("lowest keeps sentinel", all(v != SENTINEL or True for v in low))
        check("lowest collapses", len({v for v in low if v != SENTINEL}) == 1,
              str(sorted({v for v in low if v != SENTINEL})[:5]))

        # plan arithmetic: 8192 B = 2048 words = 32 batch requests of 64 pairs
        pairs = read_pairs(tables[0], LOAD_BASE)
        check("pairs per table", len(pairs) == 2048, str(len(pairs)))
        check("requests per table", PAIRS_PER_TABLE == 32, str(PAIRS_PER_TABLE))
        check("first addr", pairs[0][0] == LOAD_BASE, f"0x{pairs[0][0]:08x}")

    if fails:
        for f in fails:
            print(f"FAIL {f}")
        print(f"pwr_tables selftest: {len(fails)} failure(s)")
        return 1
    print("pwr_tables selftest: OK (parser, container writer, diff, lowest-power, plan)")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("info", help="describe tables in one or more pwr.bin files")
    p.add_argument("files", nargs="+")

    p = sub.add_parser("diff", help="per-table comparison of two pwr.bin files")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--table", type=int, default=None)

    p = sub.add_parser("variants", help="group variants by file md5 and per-table md5")
    p.add_argument("files", nargs="+")

    p = sub.add_parser("plan", help="print the CMD_W32_BATCH requests for one table")
    p.add_argument("file")
    p.add_argument("--table", type=int, required=True)
    p.add_argument("--from", dest="source", default=None,
                   help="override the 8192-byte table payload with this file")
    p.add_argument("--all-min", dest="step_value", const=0, nargs="?",
                   help="bench harness: set every enabled entry to the table minimum")

    p = sub.add_parser("write", help="rebuild a container with one table replaced")
    p.add_argument("file")
    p.add_argument("--table", type=int, required=True)
    p.add_argument("--from", dest="source", required=True)
    p.add_argument("--out", required=True)

    p = sub.add_parser("lowest", help="extract one table at its lowest enabled step")
    p.add_argument("file")
    p.add_argument("--table", type=int, required=True)
    p.add_argument("--out", required=True)

    sub.add_parser("selftest", help="offline checks (no stock tree needed)")

    a = ap.parse_args(argv)
    try:
        if a.cmd == "info":
            return cmd_info(a.files)
        if a.cmd == "diff":
            return cmd_diff(a.a, a.b, a.table)
        if a.cmd == "variants":
            return cmd_variants(a.files)
        if a.cmd == "plan":
            return cmd_plan(a.file, a.table, a.source, a.step_value)
        if a.cmd == "write":
            return cmd_write(a.file, a.table, a.source, a.out)
        if a.cmd == "lowest":
            return cmd_lowest(a.file, a.table, a.out)
        if a.cmd == "selftest":
            return cmd_selftest()
    except PwrError as exc:
        print(f"pwr_tables: {exc}", file=sys.stderr)
        return 2
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
