#!/usr/bin/env python3
"""Decode G2 type-1 segments with the public X1622 oracle tables after
restoring execution order (line reversal).  Uses FreeFPV's oracle helper
functions read-only; no code copied into OpenDJI."""
from __future__ import annotations
import importlib.util, json, os, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import g2_ceva_common as cc

REFS = Path(os.environ.get("OPENDJI_REFS", str(Path(__file__).resolve().parents[3] / "references/repos")))
FREEFPV = Path(os.environ.get("FREEFPV_DIR", str(REFS / "EklavyaSehraway/FreeFPV")))
sys.path.insert(0, str(FREEFPV / "tools"))
spec = importlib.util.spec_from_file_location("fx", FREEFPV / "tools/ceva_x_disasm.py")
fx = importlib.util.module_from_spec(spec)
sys.modules["fx"] = fx
spec.loader.exec_module(fx)

CEVA_OUT = Path(os.environ.get("CEVA_OUT", "ceva-out"))
OUT = CEVA_OUT / "oracle_reversed"
OUT.mkdir(parents=True, exist_ok=True)
CP_DIR = Path(os.environ.get("PIGEON_CP_DIR", "pigeon-cp"))
IMAGES = {name: str(CP_DIR / f"cp_{name}.bin") for name in ("X164", "X450", "X451")}

def reverse_lines_bytes(data: bytes):
    out = bytearray()
    for off in range(0, len(data), 16):
        line = data[off:off+16].ljust(16, b"\x00")
        cells = list(struct.unpack("<8H", line))[::-1]
        out += struct.pack("<8H", *cells)
    return bytes(out)

def main():
    print("loading 16-bit oracle", flush=True)
    t16 = fx.load_16(fx.DEFAULT_16)
    # reuse cached 16-bit fields from previous run
    cache = CEVA_OUT / "freefpv_listings/x1622_16bit_fields.json"
    if cache.exists():
        print("loading 16-bit field cache", flush=True)
        # build Field objects from JSON
        raw = json.loads(cache.read_text())
        fields16 = {}
        # note: not needed by decode_segment; only tables/fields32 used
    print("collecting 32-bit oracle keys from reversed streams", flush=True)
    all_segments = {}
    keys = set()
    for name, path in IMAGES.items():
        d = Path(path).read_bytes()
        recs, term = cc.parse_records(d)
        segs = cc.reassemble(d, recs, 1)
        revsegs = [{"address": s["address"], "data": reverse_lines_bytes(s["data"])} for s in segs]
        all_segments[name] = revsegs
        for s in revsegs:
            # collect_keys walks bytes assuming logical order
            keys |= fx.collect_keys(s["data"])
    print(f"{len(keys)} 32-bit keys", flush=True)
    t32 = fx.lookup_32(fx.DEFAULT_32, keys)
    templates = {fx.tokenize(text)[0] for text in t32.values() if not text.startswith("undef")}
    print(f"solving {len(templates)} templates", flush=True)
    fields, invariant = fx.learn_fields(fx.DEFAULT_32, templates)
    result = {}
    for name, segs in all_segments.items():
        entries = []
        stats = {"kinds": {}, "label_counts": {}, "instructions": 0, "undef16": 0, "undef32": 0,
                 "recognized": 0, "low8": 0, "prefix": 0, "cells": 0, "cells_known": 0}
        for s in segs:
            insns = fx.decode_segment(s["data"], s["address"], t16, t32, fields, invariant)
            fx.label_insns(s["data"], s["address"], insns)
            for insn in insns:
                entries.append((insn.address, insn.raw, insn.text, insn.kind, insn.labels))
                stats["instructions"] += 1
                ncell = len(insn.raw)//2
                stats["cells"] += ncell
                if insn.kind == "prefix":
                    stats["prefix"] += 1; stats["cells_known"] += ncell
                elif insn.kind == "x1622-16" or insn.kind == "x1622-32":
                    stats["recognized"] += 1; stats["cells_known"] += ncell
                elif insn.kind == "undef-16":
                    stats["undef16"] += 1
                else:
                    stats["undef32"] += 1
                if "low8=" in insn.text:
                    stats["low8"] += 1
                l = stats["kinds"]
                l[insn.kind] = l.get(insn.kind, 0) + 1
        stats["cell_coverage"] = round(stats["cells_known"]/stats["cells"], 4) if stats["cells"] else 0
        stats["instruction_coverage"] = round(stats["recognized"]/max(1, stats["instructions"]-stats["prefix"]), 4)
        result[name] = stats
        print(name, stats["kinds"], "cellcov", stats["cell_coverage"], "instrcov", stats["instruction_coverage"], "low8", stats["low8"], flush=True)
        # write compact listing
        with (OUT/(name+".lst")).open("w") as f:
            f.write(f"; {name} type-1, reversed to execution order, public X1622 oracle decoder\n")
            f.write(f"; stats {json.dumps(stats, sort_keys=True)}\n")
            for addr, raw, text, kind, labels in entries:
                f.write(f"{addr:08x}: {raw.hex():<10} {text} [{','.join(labels)}]\n")
    (OUT/"summary.json").write_text(json.dumps(result, indent=2)+"\n")
    p = CEVA_OUT / "decoder_coverage.json"
    data = json.loads(p.read_text())
    for k, v in result.items(): data[k]["x1622_oracle_reversed"] = v
    p.write_text(json.dumps(data, indent=2)+"\n")

if __name__ == "__main__":
    main()
