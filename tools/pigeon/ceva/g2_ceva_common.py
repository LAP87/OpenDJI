#!/usr/bin/env python3
"""Clean-room helpers for G2 Pigeon CEVA-X record containers.

Container format documented from static image inspection:
  record = 8 x u32 LE header {type, size, addr, 0,0,0,0} + size bytes payload
  type 0 zero-length record terminates the image.
Type 1 = code-like payload, type 2 = data/initialised payload.
This module only maps/reassembles bytes; it does not decode instructions.
"""
from __future__ import annotations
import hashlib, json, struct
from dataclasses import dataclass, asdict
from pathlib import Path

HDR = struct.Struct("<8I")


@dataclass
class Record:
    index: int
    header_offset: int
    type: int
    size: int
    address: int
    payload_offset: int


def parse_records(data: bytes):
    recs = []
    off = 0
    while off < len(data):
        if off + 32 > len(data):
            raise ValueError(f"truncated header at {off:#x}")
        typ, size, addr, *reserved = HDR.unpack_from(data, off)
        if any(reserved):
            raise ValueError(f"nonzero reserved word at {off:#x}")
        rec = Record(len(recs), off, typ, size, addr, off + 32)
        if typ == 0:
            if size or addr or off + 32 != len(data):
                raise ValueError(f"bad terminator at {off:#x}")
            return recs, rec
        if typ not in (1, 2) or size == 0:
            raise ValueError(f"bad record type/size at {off:#x}: {typ}/{size}")
        if rec.payload_offset + size > len(data):
            raise ValueError(f"payload beyond image at {off:#x}")
        recs.append(rec)
        off = rec.payload_offset + size
    raise ValueError("no terminator record")


def reassemble(data: bytes, records, record_type: int):
    """Return list of contiguous logical segments for one record type."""
    items = []
    for r in records:
        if r.type == record_type:
            items.append((r.address, data[r.payload_offset:r.payload_offset + r.size], r))
    items.sort(key=lambda x: x[0])
    segs = []
    for addr, payload, rec in items:
        if segs and segs[-1]["address"] + len(segs[-1]["data"]) == addr:
            segs[-1]["data"] += payload
            segs[-1]["records"].append(rec.index)
        else:
            segs.append({"type": record_type, "address": addr, "data": payload,
                         "records": [rec.index]})
    return segs


def mem_to_exec_lines(data: bytes):
    """Reverse each 16-byte line (8 cells) memory order -> execution order.

    Returns list of (logical_byte_offset_within_segment, [cells in exec order]).
    Partial trailing line is padded with zero cells like hardware fetch.
    """
    lines = []
    for off in range(0, len(data), 16):
        chunk = data[off:off + 16].ljust(16, b"\x00")
        cells = list(struct.unpack("<8H", chunk))[::-1]
        lines.append((off, cells))
    return lines


def mem_to_exec_cells(data: bytes):
    cells = []
    for off, line in mem_to_exec_lines(data):
        cells.extend(line)
    return cells


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def describe_container(path: Path):
    data = path.read_bytes()
    recs, term = parse_records(data)
    out = {
        "path": str(path),
        "size": len(data),
        "sha256": sha256(data),
        "terminator_offset": term.header_offset,
        "counts": {"type1": sum(r.type == 1 for r in recs),
                   "type2": sum(r.type == 2 for r in recs)},
        "segments": {},
    }
    for t in (1, 2):
        segs = reassemble(data, recs, t)
        out["segments"][f"type{t}"] = [
            {"address": hex(s["address"]), "size": len(s["data"]),
             "sha256": sha256(s["data"]), "records": len(s["records"])}
            for s in segs
        ]
    return out
