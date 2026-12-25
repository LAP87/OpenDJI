#!/usr/bin/env python3
"""Static CEVA-X decoder extensions and coverage audit helpers.

This file contains original OpenDJI rules. It does not vendor or copy the
external E420Z CEVA-X SDK (AGPL-3.0); pass an SDK checkout with ``--sdk`` or
``CEVAX_SDK`` and use its ``cevax`` module only through its public ``decode``
API. Firmware images are never included here.

The audit stream applies the conservative layers documented in
``findings/dsp/static-coverage-audit.md`` and ``findings/dsp/tooling.md``:

* the external SDK decoder first;
* generalized ``SC.out``/``SC.in`` CPM field forms;
* exact fixed-encoding and 2-cell form bit-14 parallel variants;
* ``parallel_vector_form``: bit-14 variants of the SDK 3-cell extension
  families (``VB.vadd16``/``vsub16``/``vadd32``/``vsub32``/``vand``/``vxor``
  and ``LS0.vstdw``) when the next cell is not that family's documented
  extension cell (``0x3808`` or ``0x3E00..0x3E03``);
* ``SQ.modlci lci0-1`` for ``0x3C81`` and ``0x3Dxx`` packet-header metadata;
* the canonical 1-cell ``.cells XXXX`` fallback.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from types import SimpleNamespace

sys.dont_write_bytecode = True

BIT14_EXTENSION_FAMILIES = (
    "VB.vadd16",
    "VB.vsub16",
    "VB.vadd32",
    "VB.vsub32",
    "VB.vand",
    "VB.vxor",
    "LS0.vstdw",
)
RECOGNIZED_TAGS = {
    "sdk",
    "generalized_sc_out",
    "generalized_sc_in",
    "parallel_fixed",
    "parallel_form",
    "parallel_vector_form",
    "generalized_vlbf_field",
    "generalized_modlci",
}
METADATA_TAGS = {"packet_header"}
VLBF_FIELDS = {"vps0": 0xC6, "vmsn0": 0xAC, "vsatmod": 0xC2, "vrndx": 0xCA, "vrndv": 0x9E}


def logical_cells(blob: bytes) -> list[int]:
    """Convert little-endian 16-bit cells to execution order (16-byte line reversal)."""
    cells = list(struct.unpack("<%dH" % (len(blob) // 2), blob[: len(blob) // 2 * 2]))
    out: list[int] = []
    for line in range(0, len(cells), 8):
        out.extend(cells[line : line + 8][::-1])
    return out


def parse_record_container(blob: bytes):
    """Parse a 32-byte-header typed record container (1=code, 2=data, 0=end)."""
    records = []
    errors = []
    off = 0
    while off < len(blob):
        if off + 32 > len(blob):
            errors.append(f"truncated header at 0x{off:X}")
            break
        header = struct.unpack_from("<8I", blob, off)
        typ, size, addr = header[:3]
        if any(header[3:]):
            errors.append(f"record {len(records)} reserved header words are nonzero")
        if typ not in (0, 1, 2):
            errors.append(f"record {len(records)} unknown type {typ}")
            break
        if off + 32 + size > len(blob):
            errors.append(f"record {len(records)} payload overflow")
            break
        payload = blob[off + 32 : off + 32 + size]
        records.append(
            {"type": typ, "size": size, "load_addr": addr, "payload": payload, "offset": off}
        )
        off += 32 + size
        if typ == 0:
            if off != len(blob):
                errors.append(f"bytes after terminator: {len(blob) - off}")
            break
    if not records or records[-1]["type"] != 0:
        errors.append("missing type-0 terminator")
    if off != len(blob):
        errors.append(f"container consumed 0x{off:X} of 0x{len(blob):X} bytes")
    return records, off, errors


def slot_layout(cells: list[int]):
    """Tile cells into 16/32-bit parcels from bit 15 of each parcel head.

    Returns ``(slots, starts, cell_to_slot)`` where each slot is
    ``(cell_index, cell_count)``.
    """
    slots = []
    i = 0
    n = len(cells)
    while i < n:
        count = 2 if (cells[i] & 0x8000) and i + 1 < n else 1
        slots.append((i, count))
        i += count
    starts = {i for i, _ in slots}
    cell_to_slot = {}
    for si, (i, count) in enumerate(slots):
        for k in range(count):
            cell_to_slot[i + k] = si
    return slots, starts, cell_to_slot


def is_three_cell_extension_family(text: str) -> bool:
    stripped = text[3:].strip() if text.startswith("|| ") else text.strip()
    return any(stripped.startswith(family) for family in BIT14_EXTENSION_FAMILIES)


def matches_three_cell_extension(text: str, cell: int) -> bool:
    """Return True when ``cell`` is the documented 3rd cell of ``text``'s family."""
    stripped = text[3:].strip() if text.startswith("|| ") else text.strip()
    if stripped.startswith("VB."):
        return cell == 0x3808
    if stripped.startswith("LS0.vstdw"):
        return (cell & 0xFFFC) == 0x3E00
    return False


def decode_sc_out(cells: list[int], i: int):
    if i + 1 >= len(cells):
        return None
    c0, c1 = cells[i], cells[i + 1]
    if (c0 & ~0x4000) != 0xB3B9 or (c1 & 0xFF00) != 0xA000:
        return None
    dr = c1 & 0x1F
    if dr >= 16:
        return None
    reg = f"r{dr}" if dr < 8 else f"g{dr - 8}"
    ptr = (c1 >> 5) & 7
    parallel = "|| " if c0 & 0x4000 else ""
    return f"{parallel}SC.out{{dw,cpm}} {reg},(r{ptr})", 2


def decode_sc_in(cells: list[int], i: int):
    if i + 1 >= len(cells):
        return None
    c0, c1 = cells[i], cells[i + 1]
    if (c0 & ~0x4000) != 0xB3B8 or (c1 & 0xFE00) != 0xA000:
        return None
    ptr = c1 & 0x1F
    if ptr >= 8:
        return None
    code = ((c1 >> 5) & 7) | (((c1 >> 8) & 1) << 3)
    reg = f"r{code}" if code < 8 else f"g{code - 8}"
    parallel = "|| " if c0 & 0x4000 else ""
    return f"{parallel}SC.in{{dw,cpm}} (r{ptr}),{reg}", 2


def decode_vlbf_unknown_field(cells: list[int], i: int):
    if i + 1 >= len(cells):
        return None
    c0, c1 = cells[i], cells[i + 1]
    if c0 not in (0xBFF5, 0xFFF5):
        return None
    high = (c1 >> 8) & 0xFF
    if high in VLBF_FIELDS.values():
        return None
    imm = c1 & 0xFF
    parallel = "|| " if c0 & 0x4000 else ""
    return f"{parallel}VB.vlbf #0x{imm:X},field_0x{high:02X}", 2


def match_parallel_vector_form(cells: list[int], i: int, pc: int, backend, starts: set[int]):
    """Classify a bit-14 variant of an SDK 3-cell extension family as 2-cell.

    The SDK 3-cell forms use bit 14 as an extension indicator and a fixed
    1-cell extension (``0x3808`` for VB ALU or ``0x3E00..0x3E03`` for
    ``LS0.vstdw``). If clearing bit 14 yields a valid 2-cell SDK form but the
    following cell is not that documented extension cell, the 3-cell reading is
    structurally excluded and the 2-cell bit-14 (packet continuation) form is
    emitted. This rule is gated to true parcel heads and never overrides an SDK
    decode.
    """
    if i not in starts or i + 1 >= len(cells):
        return None
    c0 = cells[i]
    if (c0 & 0xC000) != 0xC000:
        return None
    cleared = list(cells[i : i + 8])
    cleared[0] = c0 & ~0x4000
    text, n = backend.decode(cleared, 0, pc)
    if text.startswith(".cells") or n != 2:
        return None
    if not is_three_cell_extension_family(text):
        return None
    next_cell = cells[i + 2] if i + 2 < len(cells) else None
    if next_cell is not None and matches_three_cell_extension(text, next_cell):
        return None
    return "|| " + text, 2


def decode_stream(cells: list[int], base: int, backend, rules: str = "audit"):
    """Decode an execution-order cell list with the selected rule tier.

    ``rules`` is ``sdk`` (pure SDK), ``deep2`` (the 2026-12-18 extensions) or
    ``audit`` (``deep2`` plus ``parallel_vector_form``). ``backend`` needs
    ``decode(cells, i, pc) -> (text, n)`` and a ``fixed_set`` of exact tuples.
    """
    if rules not in ("sdk", "deep2", "audit"):
        raise ValueError(f"unknown rules tier: {rules}")
    nlog = len(cells)
    _, starts, _ = slot_layout(cells)
    out = []
    i = 0
    while i < nlog:
        pc = base + 2 * i
        text, n = backend.decode(cells, i, pc)
        if not text.startswith(".cells"):
            out.append((pc, cells[i : i + n], text, "sdk"))
            i += n
            continue
        c0 = cells[i]
        if rules in ("deep2", "audit"):
            result = decode_sc_out(cells, i)
            if result:
                out.append((pc, cells[i : i + result[1]], result[0], "generalized_sc_out"))
                i += result[1]
                continue
            if c0 & 0x4000:
                cleared = list(cells[i : i + 8])
                cleared[0] = c0 & ~0x4000
                text2, n2 = backend.decode(cleared, 0, pc)
                if not text2.startswith(".cells") and tuple(cleared[:n2]) in backend.fixed_set:
                    out.append((pc, cells[i : i + n2], "|| " + text2, "parallel_fixed"))
                    i += n2
                    continue
        if rules in ("deep2", "audit"):
            if i in starts:
                result = decode_sc_in(cells, i)
                if result:
                    out.append((pc, cells[i : i + result[1]], result[0], "generalized_sc_in"))
                    i += result[1]
                    continue
                result = decode_vlbf_unknown_field(cells, i)
                if result:
                    out.append((pc, cells[i : i + result[1]], result[0], "generalized_vlbf_field"))
                    i += result[1]
                    continue
                if c0 & 0xC000 == 0xC000 and i + 1 < nlog:
                    cleared = list(cells[i : i + 8])
                    cleared[0] = c0 & ~0x4000
                    text2, n2 = backend.decode(cleared, 0, pc)
                    if not text2.startswith(".cells") and n2 == 2:
                        if not is_three_cell_extension_family(text2):
                            out.append((pc, cells[i : i + 2], "|| " + text2, "parallel_form"))
                            i += 2
                            continue
                        if rules == "audit":
                            result = match_parallel_vector_form(cells, i, pc, backend, starts)
                            if result:
                                out.append(
                                    (pc, cells[i : i + result[1]], result[0], "parallel_vector_form")
                                )
                                i += result[1]
                                continue
                if c0 == 0x3C81:
                    out.append((pc, cells[i : i + 1], "SQ.modlci lci0-1", "generalized_modlci"))
                    i += 1
                    continue
                if (c0 >> 8) == 0x3D:
                    slots_count = 1 + (c0 & 7) + ((c0 >> 3) & 7)
                    cross = (c0 >> 6) & 3
                    out.append(
                        (
                            pc,
                            cells[i : i + 1],
                            f".packet slots={slots_count},cross={cross}",
                            "packet_header",
                        )
                    )
                    i += 1
                    continue
        out.append((pc, cells[i : i + 1], ".cells %04X" % c0, "unknown"))
        i += 1
    return out


def load_backend(sdk_path: str | None):
    """Load an external CEVA-X SDK checkout through its public API only."""
    if not sdk_path:
        raise SystemExit("pass --sdk PATH or set CEVAX_SDK to a checkout of the external E420Z SDK")
    sdk = Path(sdk_path).expanduser().resolve()
    if not (sdk / "cevax" / "__init__.py").is_file():
        raise SystemExit(f"not an E420Z CEVA-X SDK checkout: {sdk}")
    sys.dont_write_bytecode = True
    old_path = list(sys.path)
    for name in [key for key in sys.modules if key == "cevax" or key.startswith("cevax.")]:
        del sys.modules[name]
    sys.path.insert(0, str(sdk))
    try:
        import cevax  # type: ignore
        import cevax.codec  # type: ignore
    finally:
        sys.path[:] = old_path
    fixed_set = {tuple(cells) for cells in cevax.codec.FIXED.values()}
    return SimpleNamespace(decode=cevax.decode, fixed_set=fixed_set)


def summarize(entries, top_n: int = 15):
    tags = {}
    recognized_entries = recognized_cells = metadata_entries = metadata_cells = unknown_cells = 0
    unknown_values: dict[int, int] = {}
    for _, cs, _, tag in entries:
        tags[tag] = tags.get(tag, 0) + 1
        ncells = len(cs)
        if tag in RECOGNIZED_TAGS:
            recognized_entries += 1
            recognized_cells += ncells
        elif tag in METADATA_TAGS:
            metadata_entries += 1
            metadata_cells += ncells
        elif tag == "unknown":
            unknown_cells += ncells
            unknown_values[cs[0]] = unknown_values.get(cs[0], 0) + 1
    top_unknown = sorted(unknown_values.items(), key=lambda kv: (-kv[1], kv[0]))[:top_n]
    return {
        "entries": len(entries),
        "recognized_instruction_entries": recognized_entries,
        "recognized_instruction_cells": recognized_cells,
        "metadata_entries": metadata_entries,
        "metadata_cells": metadata_cells,
        "unknown_cells": unknown_cells,
        "tags": dict(sorted(tags.items())),
        "top_unknown": [[f"0x{k:04X}", v] for k, v in top_unknown],
    }


def decode_blob(blob: bytes, backend, rules: str = "audit", base: int = 0):
    cells = logical_cells(blob)
    entries = decode_stream(cells, base, backend, rules=rules)
    out = summarize(entries)
    out["cells"] = len(cells)
    return out, entries


def decode_container(blob: bytes, backend, rules: str = "audit"):
    records, _, errors = parse_record_container(blob)
    main_records = [r for r in records if r["type"] == 1 and r["load_addr"] < 0x100000]
    ext_records = [r for r in records if r["type"] == 1 and r["load_addr"] >= 0x100000]
    if errors:
        return {"parse_errors": errors, "records": len(records)}, []
    segments = []
    if main_records:
        main_blob = b"".join(r["payload"] for r in main_records)
        segments.append(("main", main_blob, 0))
    for rec in ext_records:
        segments.append((f"ext_{rec['load_addr']:x}", rec["payload"], rec["load_addr"]))
    all_entries = []
    totals = {
        "records": len(records),
        "cells": 0,
        "entries": 0,
        "recognized_instruction_entries": 0,
        "recognized_instruction_cells": 0,
        "metadata_entries": 0,
        "metadata_cells": 0,
        "unknown_cells": 0,
        "tags": {},
        "top_unknown": [],
    }
    unknown_values: dict[int, int] = {}
    for name, seg_blob, seg_base in segments:
        stats, entries = decode_blob(seg_blob, backend, rules=rules, base=seg_base)
        all_entries.extend(entries)
        for key in (
            "cells",
            "entries",
            "recognized_instruction_entries",
            "recognized_instruction_cells",
            "metadata_entries",
            "metadata_cells",
            "unknown_cells",
        ):
            totals[key] += stats[key]
        for tag, count in stats["tags"].items():
            totals["tags"][tag] = totals["tags"].get(tag, 0) + count
        for addr, count in stats["top_unknown"]:
            value = int(addr, 16)
            unknown_values[value] = unknown_values.get(value, 0) + count
    totals["tags"] = dict(sorted(totals["tags"].items()))
    totals["top_unknown"] = [
        [f"0x{k:04X}", v]
        for k, v in sorted(unknown_values.items(), key=lambda kv: (-kv[1], kv[0]))[:15]
    ]
    return totals, all_entries


def looks_like_container(blob: bytes) -> bool:
    if len(blob) < 32:
        return False
    records, _, errors = parse_record_container(blob)
    return not errors and bool(records) and any(record["type"] == 1 for record in records)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("images", nargs="+", help="record-container or flat DSP images")
    parser.add_argument("--sdk", default=None, help="external E420Z SDK checkout (or CEVAX_SDK)")
    parser.add_argument("--rules", choices=("sdk", "deep2", "audit"), default="audit")
    parser.add_argument("--format", choices=("auto", "container", "flat"), default="auto")
    parser.add_argument("--base", type=lambda x: int(x, 0), default=0, help="flat-image base PC")
    parser.add_argument("--json", action="store_true", help="emit JSON")
    parser.add_argument("--top", type=int, default=15)
    args = parser.parse_args(argv)
    import os

    backend = load_backend(args.sdk or os.environ.get("CEVAX_SDK"))
    results = {}
    aggregate = {
        "files": 0,
        "cells": 0,
        "entries": 0,
        "recognized_instruction_entries": 0,
        "recognized_instruction_cells": 0,
        "metadata_entries": 0,
        "metadata_cells": 0,
        "unknown_cells": 0,
    }
    for filename in args.images:
        blob = Path(filename).read_bytes()
        fmt = args.format
        if fmt == "auto":
            fmt = "container" if looks_like_container(blob) else "flat"
        if fmt == "container":
            stats, _ = decode_container(blob, backend, rules=args.rules)
        else:
            stats, _ = decode_blob(blob, backend, rules=args.rules, base=args.base)
        stats["sha256"] = hashlib.sha256(blob).hexdigest()
        stats["size"] = len(blob)
        stats["format"] = fmt
        if stats.get("top_unknown") and args.top != 15:
            stats["top_unknown"] = stats["top_unknown"][: args.top]
        results[filename] = stats
        aggregate["files"] += 1
        for key in (
            "cells",
            "entries",
            "recognized_instruction_entries",
            "recognized_instruction_cells",
            "metadata_entries",
            "metadata_cells",
            "unknown_cells",
        ):
            aggregate[key] += stats.get(key, 0)
    if args.json:
        print(json.dumps({"per_image": results, "totals": aggregate}, indent=2, sort_keys=True))
    else:
        for filename, stats in results.items():
            print(
                "%s: %d cells, %d recognized entries / %d cells, metadata %d, unknown %d"
                % (
                    filename,
                    stats.get("cells", 0),
                    stats.get("recognized_instruction_entries", 0),
                    stats.get("recognized_instruction_cells", 0),
                    stats.get("metadata_cells", 0),
                    stats.get("unknown_cells", 0),
                )
            )
            if stats.get("top_unknown"):
                print("  top unknown:", " ".join(f"{c}:{n}" for c, n in stats["top_unknown"][:10]))
        print("TOTAL:", json.dumps(aggregate, sort_keys=True))


if __name__ == "__main__":
    main()
