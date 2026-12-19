#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline reader/validator for the Sparrow2 DSP `BLLK` record container.

A Sparrow2 `dsp.img` payload (the `BLLK` chunk of the `IM*H` v2 container) is not
flat program memory: it is a chain of 32-byte little-endian records

    struct record { u32 type; u32 size; u32 load_addr; u32 rsvd[5]; }  + size bytes

with `type = 1` code, `type = 2` data and `type = 0, size = 0` as the terminator.
For the DSP image the type-1 records carry two different address spaces:

* `load_addr <  0x70000000`  -> the core's own program memory (PMEM, 0x0..0x3FFFF),
  contiguous from 0 for the main code records;
* `load_addr >= 0x70000000`  -> a DSP *external bus* address (SoC aperture,
  0x73000000..0x733FFFFF on N3), i.e. code the core fetches out of shared RAM.

This tool only reads files.  It does not decrypt (the `IM*H` payload needs the
per-image TBIE content key), does not write anything and never touches a device.
It is deliberately independent of the CEVA assembler/disassembler SDK: every
number it prints is derived from the bytes of the file you give it.

Usage::

    # structure + address map of a plaintext BLLK
    python3 tools/dsp/dsp_records.py info dsp_BLLK.bin

    # the same, machine readable
    python3 tools/dsp/dsp_records.py info dsp_BLLK.bin --json

    # cross-check a plaintext against the container it came from:
    # container entry/chunk address and plain_cksum vs the payload's word sum
    python3 tools/dsp/dsp_records.py verify dsp.img dsp_BLLK.bin

    # where do the DSP image's own code/data refer to bus addresses?
    python3 tools/dsp/dsp_records.py constants dsp_BLLK.bin

    # synthetic self-test (no firmware needed, runs in CI)
    python3 tools/dsp/dsp_records.py selftest

Exit codes: 0 ok, 1 checks failed, 2 usage/parse error.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from dataclasses import dataclass, asdict
from pathlib import Path
from typing import Iterable, Sequence

RECORD_HEADER_SIZE = 32
RECORD_TERMINATOR = 0
TYPE_CODE = 1
TYPE_DATA = 2
# Everything at or above this is a DSP external-bus address, not core-local PMEM.
EXTERNAL_BASE = 0x70000000
PMEM_SIZE = 0x40000  # 256 KiB, CEVA-X PMEM byte addresses
DMEM_SIZE = 0x80000  # 512 KiB, CEVA-X DMEM byte addresses
# The N3/G3 SoC aperture the DSP shares with the M7-class cores (from the AP's
# own partition table, see findings/sdr/m7-dcache.md).
APERTURE_LO = 0x73000000
APERTURE_HI = 0x73400000

# Addresses this tool reports on; the interesting ones for the load path.
WATCHED_CONSTANTS = {
    "HARQRAM0 (container staging)": 0x73200000,
    "quiet window / ext code record": 0x73340000,
    "SHARERAM": 0x73100000,
    "HARQRAM1": 0x73300000,
    "DSP external stack window (base)": 0x733E0000,
    "DSP external stack top (image sp base)": 0x733F4800,
    "CP mailbox": 0x733C6000,
    "legacy note (no source found)": 0x20730000,
}


class RecordError(ValueError):
    """Raised when a BLLK does not parse as a record chain."""


@dataclass
class Record:
    offset: int
    type: int
    size: int
    load_addr: int
    reserved: bytes
    payload: bytes

    @property
    def end(self) -> int:
        return self.offset + RECORD_HEADER_SIZE + self.size

    @property
    def sha256(self) -> str:
        return hashlib.sha256(self.payload).hexdigest()

    @property
    def sum32(self) -> int:
        return sum32(self.payload)

    def as_dict(self) -> dict:
        d = asdict(self)
        d.pop("payload")
        d.pop("reserved")
        d["sha256"] = self.sha256
        d["sum32"] = self.sum32
        return d


def sum32(data: bytes) -> int:
    """Little-endian 32-bit word sum modulo 2**32 (the container's plain_cksum)."""
    if len(data) % 4:
        raise RecordError(f"sum32 needs a 4-byte multiple, got {len(data)}")
    total = 0
    for (word,) in struct.iter_unpack("<I", data):
        total = (total + word) & 0xFFFFFFFF
    return total


def parse_records(data: bytes) -> list[Record]:
    """Walk the record chain.  Raises RecordError on any structural violation."""
    records: list[Record] = []
    off = 0
    n = len(data)
    while True:
        if off + RECORD_HEADER_SIZE > n:
            raise RecordError(
                f"truncated at 0x{off:x}: no room for a 32-byte record header"
            )
        rtype, size, addr = struct.unpack_from("<III", data, off)
        reserved = data[off + 12 : off + RECORD_HEADER_SIZE]
        if off + RECORD_HEADER_SIZE + size > n:
            raise RecordError(
                f"record {len(records)} at 0x{off:x} overruns the file: "
                f"size 0x{size:x} needs 0x{off + RECORD_HEADER_SIZE + size:x} B, "
                f"file has 0x{n:x} B"
            )
        payload = data[off + RECORD_HEADER_SIZE : off + RECORD_HEADER_SIZE + size]
        records.append(Record(off, rtype, size, addr, reserved, payload))
        off += RECORD_HEADER_SIZE + size
        if rtype == RECORD_TERMINATOR:
            if size != 0:
                raise RecordError(
                    f"terminator at 0x{records[-1].offset:x} has size 0x{size:x}, "
                    "expected 0"
                )
            break
    if off != n:
        raise RecordError(
            f"trailing bytes: records end at 0x{off:x}, file is 0x{n:x} B"
        )
    return records


def segment_map(records: Sequence[Record]) -> dict:
    """Group records into the PMEM image, the external image and the data blob."""
    pmem = bytearray()
    ext = bytearray()
    data = bytearray()
    code_records = []
    ext_records = []
    data_records = []
    unknowns = []
    for r in records:
        if r.type == TYPE_CODE:
            if r.load_addr >= EXTERNAL_BASE:
                ext_records.append(r)
                ext += r.payload
            else:
                code_records.append(r)
                pmem += r.payload
        elif r.type == TYPE_DATA:
            data_records.append(r)
            data += r.payload
        elif r.type == RECORD_TERMINATOR:
            continue
        else:
            unknowns.append(r)
    return {
        "pmem_bytes": bytes(pmem),
        "ext_bytes": bytes(ext),
        "data_bytes": bytes(data),
        "code_records": code_records,
        "ext_records": ext_records,
        "data_records": data_records,
        "unknown_records": unknowns,
    }


def check_layout(records: Sequence[Record], segs: dict) -> list[tuple[bool, str]]:
    """Structural checks.  Returns (ok, description) pairs; no firmware assumptions."""
    checks: list[tuple[bool, str]] = []

    term = records[-1]
    checks.append((term.type == RECORD_TERMINATOR and term.size == 0,
                   f"terminator is the last record (type 0, size 0) at 0x{term.offset:x}"))

    bad_type = [r for r in records if r.type not in (TYPE_CODE, TYPE_DATA, RECORD_TERMINATOR)]
    checks.append((not bad_type,
                   f"every record type is 0/1/2 (found {len(bad_type)} other)"))

    bad_rsvd = [r for r in records if r.reserved != b"\x00" * 20]
    checks.append((not bad_rsvd,
                   f"reserved tail of every header is zero ({len(bad_rsvd)} not)"))

    # main PMEM code must tile [0, total) without gaps or overlaps
    ok, detail = _tiles(code_records := segs["code_records"])
    checks.append((ok, f"type-1 main records tile PMEM from 0: {detail}"))
    pmem_end = sum(r.size for r in code_records)
    checks.append((pmem_end <= PMEM_SIZE,
                   f"PMEM image is 0x{pmem_end:x} B, within the 0x{PMEM_SIZE:x} B PMEM"))

    # external code records must land inside the SoC aperture
    for r in segs["ext_records"]:
        lo, hi = r.load_addr, r.load_addr + r.size
        checks.append((APERTURE_LO <= lo and hi <= APERTURE_HI,
                       f"external code record 0x{r.load_addr:08x}+0x{r.size:x} "
                       f"is inside the 0x{APERTURE_LO:08x}..0x{APERTURE_HI:08x} aperture"))

    # data records: summarise the two destinations, do not judge their content
    core = [r for r in segs["data_records"] if r.load_addr < EXTERNAL_BASE]
    ext = [r for r in segs["data_records"] if r.load_addr >= EXTERNAL_BASE]
    if core:
        lo = min(r.load_addr for r in core)
        hi = max(r.load_addr + r.size for r in core)
        checks.append((hi <= DMEM_SIZE,
                       f"core-local data records: {len(core)} record(s), 0x{hi - lo:x} B, "
                       f"highest end 0x{hi:x} (DMEM is 0x{DMEM_SIZE:x})"))
    if ext:
        lo = min(r.load_addr for r in ext)
        hi = max(r.load_addr + r.size for r in ext)
        checks.append((APERTURE_LO <= lo < hi <= APERTURE_HI,
                       f"external data records: {len(ext)} record(s), 0x{lo:08x}..0x{hi:08x}"
                       f" (0x{hi - lo:x} B)"))
    return checks


def _tiles(records: Sequence[Record]) -> tuple[bool, str]:
    expect = 0
    for r in records:
        if r.load_addr != expect:
            return False, (f"record at file 0x{r.offset:x} loads to 0x{r.load_addr:x}, "
                           f"expected 0x{expect:x}")
        expect += r.size
    return True, f"0x{expect:x} B contiguous from 0 across {len(records)} records"


def find_constants(data: bytes, consts: Iterable[int]) -> dict[int, list[int]]:
    hits: dict[int, list[int]] = {}
    for c in consts:
        pat = struct.pack("<I", c)
        found = []
        i = -1
        while True:
            i = data.find(pat, i + 1)
            if i < 0:
                break
            found.append(i)
        hits[c] = found
    return hits


# --------------------------------------------------------------------------- CLI

def _load(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError as exc:
        raise RecordError(f"cannot read {path}: {exc}") from exc


def cmd_info(args: argparse.Namespace) -> int:
    data = _load(Path(args.image))
    try:
        records = parse_records(data)
    except RecordError as exc:
        print(f"PARSE FAILED: {exc}", file=sys.stderr)
        return 2
    segs = segment_map(records)
    checks = check_layout(records, segs)

    info = {
        "file": str(args.image),
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "records": len(records),
        "by_type": {t: sum(1 for r in records if r.type == t) for t in (0, 1, 2)},
        "pmem_bytes": len(segs["pmem_bytes"]),
        "ext_bytes": len(segs["ext_bytes"]),
        "data_bytes": len(segs["data_bytes"]),
        "pmem_sha256": hashlib.sha256(segs["pmem_bytes"]).hexdigest(),
        "ext_sha256": hashlib.sha256(segs["ext_bytes"]).hexdigest(),
        "ext_records": [r.as_dict() for r in segs["ext_records"]],
        "checks": [{"ok": ok, "check": c} for ok, c in checks if not c.startswith("data record")],
    }

    if args.json:
        print(json.dumps(info, indent=1))
        return 0 if all(c["ok"] for c in info["checks"]) else 1

    print(f"{args.image}")
    print(f"  size      {len(data):,} B")
    print(f"  sha256    {info['sha256']}")
    print(f"  records   {len(records)} (type1 {info['by_type'][1]}, "
          f"type2 {info['by_type'][2]}, term {info['by_type'][0]})")
    print(f"  PMEM      {len(segs['pmem_bytes']):,} B  sha256 {info['pmem_sha256'][:16]}…")
    print(f"  external  {len(segs['ext_bytes']):,} B  sha256 {info['ext_sha256'][:16]}…")
    print(f"  data      {len(segs['data_bytes']):,} B")
    print()
    print("  offset     type  size        load_addr   payload sha256")
    for r in records:
        print(f"  0x{r.offset:08x} {r.type:4d}  0x{r.size:08x}  0x{r.load_addr:08x}  "
              f"{'' if r.size == 0 else r.sha256[:16] + '…'}")
    print()
    for ok, c in checks:
        print(f"  [{'ok' if ok else 'FAIL'}] {c}")
    return 0 if all(ok for ok, _ in checks) else 1


def _container_meta(path: Path) -> dict | None:
    """Read IM*H v2 metadata without a key (chunk map, entry, checksums)."""
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pigeon"))
    try:
        import pigeon_unpack  # noqa: PLC0415  (optional, only for container mode)
    except Exception:
        return None
    try:
        c = pigeon_unpack.parse_container(path)
    except Exception as exc:  # pragma: no cover - container is optional
        raise RecordError(f"cannot parse container {path}: {exc}") from exc
    return {
        "name": c.name,
        "type": c.type,
        "entry_bytes": c.entry,
        "entry": struct.unpack("<Q", c.entry)[0],
        "plain_cksum": c.plain_cksum,
        "chunks": [
            {"id": ch.id, "offset": ch.offset, "size": ch.size, "load": ch.address}
            for ch in c.chunks
        ],
    }


def cmd_verify(args: argparse.Namespace) -> int:
    """Cross-check a plaintext BLLK against the container it was decrypted from."""
    plain = _load(Path(args.image))
    rc = 0
    print(f"container  {args.container}")
    meta = _container_meta(Path(args.container)) if args.container else None
    if meta:
        print(f"  type/name  {meta['type']} / {meta['name']}")
        print(f"  entry      0x{meta['entry']:016x}  "
              f"(raw bytes {meta['entry_bytes'].hex()})")
        print(f"  plain_cksum 0x{meta['plain_cksum']:08x}")
        for ch in meta["chunks"]:
            print(f"  chunk {ch['id']}  off 0x{ch['offset']:08x}  size 0x{ch['size']:08x}"
                  f"  load 0x{ch['load']:08x}")
        bllk = [ch for ch in meta["chunks"] if ch["id"] == "BLLK"]
        if len(bllk) != 1:
            print("  FAIL: expected exactly one BLLK chunk", file=sys.stderr)
            rc = 1
        else:
            ch = bllk[0]
            if ch["size"] != len(plain):
                print(f"  FAIL: container BLLK size 0x{ch['size']:x} != file 0x{len(plain):x}",
                      file=sys.stderr)
                rc = 1
            else:
                print("  ok: BLLK chunk size matches the plaintext")
            got = sum32(plain)
            if got != meta["plain_cksum"]:
                print(f"  FAIL: word sum 0x{got:08x} != plain_cksum 0x{meta['plain_cksum']:08x}",
                      file=sys.stderr)
                rc = 1
            else:
                print(f"  ok: word sum 0x{got:08x} matches plain_cksum")
            if meta["entry"] != ch["load"]:
                print(f"  note: entry 0x{meta['entry']:x} != chunk load 0x{ch['load']:x}")
    else:
        print("  (no container given)")
    try:
        records = parse_records(plain)
    except RecordError as exc:
        print(f"  FAIL: {exc}", file=sys.stderr)
        return 1
    segs = segment_map(records)
    print(f"  records    {len(records)}")
    print(f"  PMEM       0x{len(segs['pmem_bytes']):x} B")
    print(f"  external   0x{len(segs['ext_bytes']):x} B code in "
          f"{len(segs['ext_records'])} record(s)")
    ext_data = [r for r in segs["data_records"] if r.load_addr >= EXTERNAL_BASE]
    print(f"  ext data   0x{sum(r.size for r in ext_data):x} B in {len(ext_data)} record(s)")
    return rc


def cmd_constants(args: argparse.Namespace) -> int:
    data = _load(Path(args.image))
    consts = dict(WATCHED_CONSTANTS)
    for extra in args.const or []:
        consts[f"user {extra}"] = int(extra, 0)

    # Classify every hit as "record header" (loader metadata) or "payload"
    # (something the core itself names).  The distinction is the whole point:
    # a bus address that only appears in a header is a *load destination*, not
    # something the running image refers to.
    try:
        records = parse_records(data)
        header_ranges = [(r.offset, r.offset + RECORD_HEADER_SIZE) for r in records]
        payload_ranges = [(r.offset + RECORD_HEADER_SIZE, r.end) for r in records
                          if r.size]
    except RecordError:
        print(f"{args.image}: not a record chain, searching the whole file")
        header_ranges, payload_ranges = [], [(0, len(data))]

    def owner(off: int) -> str:
        # a hit is a header hit only if it lies completely inside a header
        for lo, hi in header_ranges:
            if lo <= off and off + 4 <= hi:
                return "header"
        for lo, hi in payload_ranges:
            if lo <= off and off + 4 <= hi:
                return "payload"
        return "other"

    print(f"{args.image}  {len(data):,} B, "
          f"{'record chain' if header_ranges else 'raw'}")
    print(f"{'constant':>10s}  {'where':8s} {'offset':>10s}  note")
    for name, c in consts.items():
        hits = find_constants(data, [c])[c]
        if not hits:
            print(f"0x{c:08x}  {'-':8s} {'-':>10s}  {name}: absent")
            continue
        for h in hits:
            print(f"0x{c:08x}  {owner(h):8s} 0x{h:08x}  {name}")
    return 0


# ------------------------------------------------------------------- self-test

def _build(records: Sequence[tuple[int, int, bytes]]) -> bytes:
    out = bytearray()
    for rtype, addr, payload in records:
        out += struct.pack("<III", rtype, len(payload), addr) + b"\x00" * 20 + payload
    out += struct.pack("<III", 0, 0, 0) + b"\x00" * 20
    return bytes(out)


def selftest(_args: argparse.Namespace | None = None) -> int:
    failures = []

    def expect(cond: bool, what: str) -> None:
        if not cond:
            failures.append(what)

    pmem = bytes(range(256)) * 4  # 1024 B, two records
    ext = b"\xaa" * 32
    datas = b"\x55" * 64
    img = _build([(1, 0, pmem[:512]), (1, 0x200, pmem[512:]),
                  (2, 0x00040000, datas), (1, 0x73340000, ext)])
    recs = parse_records(img)
    expect(len(recs) == 5, "self-test: 4 records + terminator")
    expect(recs[-1].type == 0 and recs[-1].size == 0, "self-test: terminator parsed")
    segs = segment_map(recs)
    expect(segs["pmem_bytes"] == pmem, "self-test: PMEM image reassembled in order")
    expect(segs["ext_bytes"] == ext, "self-test: external segment split out")
    expect(segs["data_bytes"] == datas, "self-test: data blob collected")
    ok, _ = _tiles(segs["code_records"])
    expect(ok, "self-test: contiguous tile check accepts a clean map")

    # a gap must be reported
    gap = parse_records(_build([(1, 0, b"\x01" * 16), (1, 0x20, b"\x02" * 16)]))
    ok, _ = _tiles(segment_map(gap)["code_records"])
    expect(not ok, "self-test: tile check rejects a hole between records")

    # structural violations must raise, not silently pass
    for bad, why in [
        (img[:-8], "truncated terminator header"),
        (img + b"\x00\x01", "trailing bytes after the terminator"),
        (_build([(1, 0, b"\x00" * 8)])[:-24] , "header claims more payload than exists"),
    ]:
        try:
            parse_records(bad)
        except RecordError:
            pass
        else:
            failures.append(f"self-test: {why} was not rejected")

    # word sum
    expect(sum32(b"\x01\x00\x00\x00\x02\x00\x00\x00") == 3, "self-test: sum32 adds words")
    expect(sum32(b"\xff\xff\xff\xff\x02\x00\x00\x00") == 1, "self-test: sum32 wraps at 2**32")

    # constant search must be exact and little-endian
    buf = struct.pack("<I", 0x73340000) + b"\x00" * 4 + struct.pack("<I", 0x00003473)
    hits = find_constants(buf, [0x73340000])
    expect(hits[0x73340000] == [0], "self-test: constant search is exact (no byte-swap)")
    expect(find_constants(buf, [0x00003473])[0x00003473] == [8],
           "self-test: constant search finds the byte-swapped twin at its own offset")

    if failures:
        for f in failures:
            print(f"FAIL {f}", file=sys.stderr)
        return 1
    print("selftest: all checks passed")
    return 0


def cmd_map(args: argparse.Namespace) -> int:
    """One CSV row per image: the numbers we cite in findings/dsp/n3-load-path.md."""
    cols = ["name", "bllk_bytes", "bllk_sha256", "plain_cksum", "records", "type1",
            "type2", "pmem_bytes", "pmem_end", "ext_code_addr", "ext_code_bytes",
            "ext_code_sha256_16", "ext_data_records", "ext_data_bytes",
            "ext_data_lo", "ext_data_hi"]
    print(",".join(cols))
    for spec in args.images:
        name, _, path = spec.rpartition("=") if "=" in spec else ("", "", spec)
        data = _load(Path(path))
        records = parse_records(data)
        segs = segment_map(records)
        ext_code = segs["ext_records"]
        ext_data = [r for r in segs["data_records"] if r.load_addr >= EXTERNAL_BASE]
        pmem_end = sum(r.size for r in segs["code_records"])
        row = [
            name or Path(path).parent.name,
            str(len(data)),
            hashlib.sha256(data).hexdigest(),
            f"0x{sum32(data):08x}",
            str(len(records)),
            str(sum(1 for r in records if r.type == TYPE_CODE)),
            str(sum(1 for r in records if r.type == TYPE_DATA)),
            str(len(segs["pmem_bytes"])),
            f"0x{pmem_end:x}",
            f"0x{ext_code[0].load_addr:08x}" if len(ext_code) == 1 else "",
            str(sum(r.size for r in ext_code)),
            hashlib.sha256(segs["ext_bytes"]).hexdigest()[:16],
            str(len(ext_data)),
            str(sum(r.size for r in ext_data)),
            f"0x{min((r.load_addr for r in ext_data), default=0):08x}",
            f"0x{max((r.load_addr + r.size for r in ext_data), default=0):08x}",
        ]
        print(",".join(row))
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="Read/validate the Sparrow2 DSP BLLK record container (offline).")
    sub = p.add_subparsers(dest="cmd", required=True)

    pi = sub.add_parser("info", help="record map and structural checks")
    pi.add_argument("image", help="plaintext dsp_BLLK.bin")
    pi.add_argument("--json", action="store_true")
    pi.set_defaults(func=cmd_info, needs_image=True)

    pv = sub.add_parser("verify", help="plaintext vs IM*H container metadata")
    pv.add_argument("image", help="plaintext dsp_BLLK.bin")
    pv.add_argument("--container", required=True, help="the dsp.img it came from")
    pv.set_defaults(func=cmd_verify, needs_image=True)

    pc = sub.add_parser("constants", help="which bus addresses the image itself uses")
    pc.add_argument("image", help="plaintext dsp_BLLK.bin")
    pc.add_argument("--const", action="append",
                    help="extra 32-bit constant to look for, e.g. 0x733e0000")
    pc.set_defaults(func=cmd_constants, needs_image=True)

    pm = sub.add_parser("map", help="CSV row per image, for the findings data table")
    pm.add_argument("images", nargs="+",
                    help="plaintext BLLK paths, optionally NAME=PATH")
    pm.set_defaults(func=cmd_map, needs_image=True)

    ps = sub.add_parser("selftest", help="synthetic checks, no firmware needed")
    ps.set_defaults(func=selftest, needs_image=False)
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
