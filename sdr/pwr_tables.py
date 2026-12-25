#!/usr/bin/env python3
"""Inspect and re-point Sparrow2 pwr.bin transmit-power tables (offline).

Every Sparrow2 pwr.bin is an SDRH container with 15 tables of 8192 signed int8
values.  The image records load table k at 0x73000000 + k*0x2000; -100 (0x9c)
is the disabled sentinel.  The AP hook maps 0x73000000..0x733fffff RW through
MPU R12, so the table bytes can be rewritten through CMD_W32_BATCH.  Whether
the transmit path consumes rewritten bytes is still unverified.

Layout measured on stock N3/G3 files:

  0x000  "SDRH"  u32 0x000000fe  u32 0  u32 file length (0x1e170)
  0x010  "SDRH"  u32 0x22  u32 load address (0x73000000)  u32 area length (0x1e000)
  0x020  u32 0x0103cc55  u32 0x15  u32 0xffffffef  u32 0x140  u32 checksum
  0x034  15 x record[20]:
            u32 ((seq << 24) | 0x014a42) | u32 load address
            u32 offset (k * 0x2000) | u32 length (0x2000) | u32 checksum
  0x160  15 x 8192 bytes of signed int8 tables
  +0x1e000  trailer: "SDRH" + 12 zero bytes

Both checksums are XORs of the preceding words: `code ^ addr ^ off ^ len`.
The record block is byte-identical across the stock files measured (md5
b7260ac6b2bdfc49ce69bf7ec9e2997b).  The two bytes immediately before the trailer
are the last two values of table 14, not part of the trailer.

Usage:
    python3 sdr/pwr_tables.py info     <pwr.bin> [...]
    python3 sdr/pwr_tables.py diff     <a> <b> [--table K]
    python3 sdr/pwr_tables.py variants <pwr.bin> [...]
    python3 sdr/pwr_tables.py plan     <pwr.bin> --table K [--from TABLE.bin | --all-min]
    python3 sdr/pwr_tables.py lowest   <pwr.bin> --table K --out TABLE.bin
    python3 sdr/pwr_tables.py write    <pwr.bin> --table K --from TABLE.bin --out custom.bin
    python3 sdr/pwr_tables.py selftest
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
FILE_LEN = 0x1E170
LOAD_BASE = 0x73000000
AREA_LEN = 0x1E000
DATA_OFF = 0x160
REC_OFF = 0x34
REC_LEN = 20
REC_COUNT = 15
TEST_RECORD_MARKER = 0x014A42
RECORD_BLOCK_MD5 = "b7260ac6b2bdfc49ce69bf7ec9e2997b"
TABLE_LEN = 8192
TABLE_STRIDE = 0x2000
SENTINEL = -100
TRAILER_LEN = 16
TRAILER = MAGIC + b"\0" * (TRAILER_LEN - len(MAGIC))
# CMD_W32_BATCH in sdr/s2_ap_hook.c clamps to 64 (addr, value) pairs per request.
HOOK_BATCH_PAIRS = 64
PAIRS_PER_TABLE = TABLE_LEN // 4 // HOOK_BATCH_PAIRS  # 32 requests per table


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
    trailer: bytes
    tables: list[Table] = field(default_factory=list)

    @property
    def md5(self) -> str:
        return hashlib.md5(self.raw).hexdigest()


def parse(path: str | Path) -> PwrFile:
    p = Path(path)
    raw = p.read_bytes()
    if len(raw) < DATA_OFF + TRAILER_LEN:
        raise PwrError(f"{p}: too short for an SDRH table container ({len(raw)} B)")
    if raw[0:4] != MAGIC or raw[0x10:0x14] != MAGIC:
        raise PwrError(f"{p}: no SDRH/SDRH header")
    file_len = struct.unpack_from("<I", raw, 0x0C)[0]
    if file_len != len(raw):
        raise PwrError(f"{p}: header length 0x{file_len:x} != file size 0x{len(raw):x}")
    load_base, area_len = struct.unpack_from("<2I", raw, 0x18)
    n = area_len // TABLE_LEN
    if area_len % TABLE_LEN or n != REC_COUNT:
        raise PwrError(f"{p}: table area 0x{area_len:x} is not {REC_COUNT} x {TABLE_LEN}")

    data_end = DATA_OFF + area_len
    if data_end - REC_OFF < REC_LEN * REC_COUNT:
        raise PwrError(f"{p}: table area overlaps the record block")
    if len(raw) != data_end + TRAILER_LEN:
        raise PwrError(f"{p}: expected {data_end + TRAILER_LEN} B, got {len(raw)} B")
    trailer = raw[data_end:data_end + TRAILER_LEN]
    if trailer[0:4] != MAGIC:
        raise PwrError(f"{p}: missing SDRH trailer")

    out = PwrFile(path=p, raw=raw, load_base=load_base, area_len=area_len,
                  trailer=trailer)
    hdr_words = struct.unpack_from("<5I", raw, 0x20)
    if hdr_words[0] ^ hdr_words[1] ^ hdr_words[2] ^ hdr_words[3] != hdr_words[4]:
        raise PwrError(f"{p}: header block checksum mismatch")
    for k in range(REC_COUNT):
        r = REC_OFF + k * REC_LEN
        w0, addr, off, ln, cksum = struct.unpack_from("<5I", raw, r)
        marker = w0 & 0xFFFFFF
        seq = w0 >> 24
        if marker != TEST_RECORD_MARKER:
            raise PwrError(f"{p}: record {k} marker 0x{marker:06x} != 0x{TEST_RECORD_MARKER:06x}")
        if seq != k + 1:
            raise PwrError(f"{p}: record {k} seq {seq} != {k + 1}")
        if ln != TABLE_LEN:
            raise PwrError(f"{p}: record {k} length 0x{ln:x} != {TABLE_LEN}")
        if off != k * TABLE_STRIDE:
            raise PwrError(f"{p}: record {k} offset 0x{off:x} is not k*0x2000")
        if addr != load_base:
            raise PwrError(f"{p}: record {k} address 0x{addr:08x} != 0x{load_base:08x}")
        if w0 ^ addr ^ off ^ ln != cksum:
            raise PwrError(f"{p}: record {k} checksum mismatch")
        chunk = raw[DATA_OFF + off:DATA_OFF + off + ln]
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
                  f"raw=[{s['raw_min']}..{s['raw_max']}] distinct={s['distinct']:3d} "
                  f"step={s['step']}{below}")
    return 0


def cmd_diff(a_path: str, b_path: str, only_table: int | None) -> int:
    a = parse(a_path)
    b = parse(b_path)
    print(f"A {a_path} md5={a.md5}")
    print(f"B {b_path} md5={b.md5}")
    hdr_a = a.raw[0x20:REC_OFF + REC_LEN * REC_COUNT]
    hdr_b = b.raw[0x20:REC_OFF + REC_LEN * REC_COUNT]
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
    return [(addr + i * 4, int.from_bytes(data[i * 4:i * 4 + 4], "little"))
            for i in range(len(data) // 4)]


def cmd_plan(path: str, table: int, source: str | None, all_min: bool) -> int:
    """Emit the exact CMD_W32_BATCH requests for one table."""
    pf = parse(path)
    t = pf.tables[table]
    data = t.data
    if source:
        data = Path(source).read_bytes()
        if len(data) != TABLE_LEN:
            raise PwrError(f"{source}: expected {TABLE_LEN} B, got {len(data)}")
    if all_min:
        mutable = bytearray(data)
        vals = list(struct.unpack(f"<{TABLE_LEN}b", bytes(mutable)))
        enabled = [v for v in vals if v != SENTINEL]
        lo = min(enabled) if enabled else 0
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
        chunk = pairs[start:start + HOOK_BATCH_PAIRS]
        print(f"  w32batch {len(chunk):d} " +
              " ".join(f"{a:08x}={v:08x}" for a, v in chunk))
    return 0


def build_container(tables: list[bytes], load_base: int = LOAD_BASE,
                    trailer: bytes = TRAILER) -> bytes:
    """Inverse of parse(); used by the selftest and by `write`."""
    if len(tables) != REC_COUNT:
        raise PwrError(f"expected {REC_COUNT} tables, got {len(tables)}")
    for k, table in enumerate(tables):
        if len(table) != TABLE_LEN:
            raise PwrError(f"table {k}: expected {TABLE_LEN} B, got {len(table)}")
    if len(trailer) != TRAILER_LEN or trailer[0:4] != MAGIC:
        raise PwrError("trailer must be 16 bytes starting with SDRH")
    area = b"".join(tables)
    total = DATA_OFF + len(area) + TRAILER_LEN
    out = bytearray(total)
    out[0:4] = MAGIC
    struct.pack_into("<I", out, 0x04, 0xFE)
    struct.pack_into("<I", out, 0x08, 0)
    struct.pack_into("<I", out, 0x0C, total)
    out[0x10:0x14] = MAGIC
    struct.pack_into("<I", out, 0x14, 0x22)
    struct.pack_into("<I", out, 0x18, load_base)
    struct.pack_into("<I", out, 0x1C, len(area))
    hdr = (0x0103CC55, 0x15, 0xFFFFFFEF, DATA_OFF - 0x20)
    struct.pack_into("<5I", out, 0x20, *hdr, hdr[0] ^ hdr[1] ^ hdr[2] ^ hdr[3])
    for k, table in enumerate(tables):
        r = REC_OFF + k * REC_LEN
        w0, off, ln = ((k + 1) << 24) | TEST_RECORD_MARKER, k * TABLE_STRIDE, TABLE_LEN
        struct.pack_into("<5I", out, r, w0, load_base, off, ln,
                         w0 ^ load_base ^ off ^ ln)
        out[DATA_OFF + off:DATA_OFF + off + ln] = table
    out[DATA_OFF + len(area):] = trailer
    return bytes(out)


def cmd_write(path: str, table: int, source: str, out_path: str) -> int:
    pf = parse(path)
    data = Path(source).read_bytes()
    if len(data) != TABLE_LEN:
        raise PwrError(f"{source}: expected {TABLE_LEN} B, got {len(data)}")
    tables = [t.data for t in pf.tables]
    tables[table] = data
    blob = build_container(tables, pf.load_base, pf.trailer)
    Path(out_path).write_bytes(blob)
    print(f"wrote {out_path} ({len(blob)} B), table {table} replaced from {source}")
    return 0


def cmd_lowest(path: str, table: int, out_path: str) -> int:
    """Write one table with every enabled entry at the table's minimum value."""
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
        if k == REC_COUNT - 1:
            t[-2:] = b"\x06\x87"  # table 14 tail is data, not a trailer field
        tables.append(bytes(t))
    blob = build_container(tables)
    check("container length", len(blob) == FILE_LEN, f"got {len(blob)}")
    check("record block md5",
          hashlib.md5(blob[0x20:REC_OFF + REC_LEN * REC_COUNT]).hexdigest() == RECORD_BLOCK_MD5)
    check("trailer", blob[-16:] == MAGIC + b"\0" * 12, blob[-16:].hex())

    import tempfile

    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "pwr.bin"
        p.write_bytes(blob)
        pf = parse(p)
        check("table count", len(pf.tables) == REC_COUNT, f"got {len(pf.tables)}")
        check("load base", pf.load_base == LOAD_BASE, f"got 0x{pf.load_base:08x}")
        check("exact container roundtrip",
              build_container([t.data for t in pf.tables], pf.load_base, pf.trailer) == blob)
        check("table 14 tail preserved", blob[-18:-16] == b"\x06\x87",
              blob[-18:-16].hex())
        for k, t in enumerate(pf.tables):
            check(f"tbl{k} addr", t.addr == LOAD_BASE + k * TABLE_STRIDE,
                  f"got 0x{t.addr:08x}")
            check(f"tbl{k} len", len(t.data) == TABLE_LEN)
            check(f"tbl{k} roundtrip", t.data == tables[k])

        s = table_stats(pf.tables[0])
        check("sentinel counted", s["sentinel"] > 0, str(s["sentinel"]))
        check("range", s["min"] is not None and s["min"] >= 0, str(s["min"]))

        # diff isolates one changed table
        changed = [t for t in tables]
        changed[3] = bytes(struct.pack(f"<{TABLE_LEN}b", *([7] * TABLE_LEN)))
        p2 = Path(td) / "pwr2.bin"
        p2.write_bytes(build_container(changed))
        a, b = parse(p), parse(p2)
        diff_idx = [x.index for x, y in zip(a.tables, b.tables) if x.data != y.data]
        check("diff isolates table 3", diff_idx == [3], str(diff_idx))

        # write replaces one table and keeps the container byte-compatible
        low = Path(td) / "low.bin"
        cmd_lowest(str(p), 0, str(low))
        low_vals = list(struct.unpack(f"<{TABLE_LEN}b", low.read_bytes()))
        check("lowest keeps sentinel", all(v == SENTINEL or v == low_vals[0]
                                           for v in low_vals))
        out = Path(td) / "custom.bin"
        cmd_write(str(p), 0, str(low), str(out))
        custom = parse(out)
        check("write keeps length", len(custom.raw) == len(blob))
        check("write keeps trailer", custom.trailer == pf.trailer)
        check("write changes table 0", custom.tables[0].data == low.read_bytes())
        check("write keeps table 1", custom.tables[1].data == tables[1])

        # plan arithmetic: 8192 B = 2048 words = 32 batch requests of 64 pairs
        pairs = read_pairs(tables[0], LOAD_BASE)
        check("pairs per table", len(pairs) == 2048, str(len(pairs)))
        check("requests per table", PAIRS_PER_TABLE == 32, str(PAIRS_PER_TABLE))
        check("first addr", pairs[0][0] == LOAD_BASE, f"0x{pairs[0][0]:08x}")

        # malformed header/length fail closed
        bad = Path(td) / "bad.bin"
        bad.write_bytes(blob[:-1])
        try:
            parse(bad)
            check("short file rejected", False)
        except PwrError:
            pass

    if fails:
        for f in fails:
            print(f"FAIL {f}")
        print(f"pwr_tables selftest: {len(fails)} failure(s)")
        return 1
    print("pwr_tables selftest: OK (parser, container writer, trailer, diff, "
          "minimum-value table, plan)")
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
    p.add_argument("--all-min", action="store_true",
                   help="bench harness: set every enabled entry to the table minimum")

    p = sub.add_parser("write", help="rebuild a container with one table replaced")
    p.add_argument("file")
    p.add_argument("--table", type=int, required=True)
    p.add_argument("--from", dest="source", required=True)
    p.add_argument("--out", required=True)

    p = sub.add_parser("lowest", help="extract one table at its minimum enabled value")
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
            return cmd_plan(a.file, a.table, a.source, a.all_min)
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
