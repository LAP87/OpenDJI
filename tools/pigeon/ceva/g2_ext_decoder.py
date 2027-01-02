#!/usr/bin/env python3
"""Clean-room G2 CEVA-X extended decode walker + coverage test.

Adds two layers over the reference SDK's narrow form list:
  * correct 16-byte line reversal before decoding;
  * the complete public CEVA-X1622 16-bit zero-tail oracle table (facts only,
    loaded read-only, not copied) for 16-bit cells;
  * explicit 0x3Dxx packet-header handling (not decoded as data/instr).
32-bit / extended formula forms are delegated to a caller-supplied decoder
callback (analysis uses the reference cevax decoder read-only).  Unknown cells
are reported, never guessed.
"""
from __future__ import annotations
import json, os, struct, sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import g2_ceva_common as cc

REFS = Path(os.environ.get("OPENDJI_REFS", str(Path(__file__).resolve().parents[3] / "references/repos")))
ORACLE16 = REFS / "EklavyaSehraway/FreeFPV/external/seewa-eks/info/t32_insn_bruteforce/insn_16.txt"


def load_oracle16(path=ORACLE16):
    table = {}
    for line in Path(path).read_text(errors="replace").splitlines():
        if line.startswith("0x"):
            w, _, text = line.partition(" ")
            table[int(w, 16)] = text
    if len(table) != 65536:
        raise ValueError(f"expected 65536 rows, got {len(table)}")
    return table


def decode_stream(words, decoder32=None):
    """Walk an execution-order cell stream. Returns entries list."""
    out = []
    i = 0
    n = len(words)
    while i < n:
        c0 = words[i]
        if c0 == 0x3CA0:
            out.append((i, [c0], "nop", "formula")); i += 1; continue
        if c0 == 0x3007:
            out.append((i, [c0], "halt", "formula")); i += 1; continue
        if 0x3D00 <= c0 <= 0x3DFF:
            out.append((i, [c0], f"SQ.prefix 0x{c0:04X}", "packet")); i += 1; continue
        if c0 & 0x8000:
            recognized = False
            if decoder32 is not None:
                try:
                    text, nc = decoder32(words[i:], i)
                    if text and not text.startswith(".cells") and nc >= 1:
                        out.append((i, words[i:i+nc], text, "formula32")); i += nc; recognized = True
                except Exception:
                    pass
            if recognized:
                continue
            # structural fallback length: F8xx prefix is 4 cells, otherwise 2
            nc = 4 if (c0 & 0xFF00) == 0xF800 else 2
            nc = min(nc, n - i)
            out.append((i, words[i:i+nc], ".cells " + " ".join(f"{x:04X}" for x in words[i:i+nc]), "unknown32"))
            i += nc
            continue
        # 16-bit cell
        out.append((i, [c0], None, "oracle16")); i += 1
    return out


def apply_oracle16(entries, oracle16):
    out = []
    for off, cells, text, kind in entries:
        if kind == "oracle16":
            c = cells[0]
            t = oracle16.get(c, "undef")
            if not t.startswith("undef"):
                out.append((off, cells, t, "x1622_16"))
            else:
                out.append((off, cells, f".cells {c:04X}", "unknown16"))
        else:
            out.append((off, cells, text, kind))
    return out


def metrics(entries, total_cells):
    known = sum(len(cells) for _, cells, text, kind in entries if not kind.startswith("unknown"))
    unk = sum(len(cells) for _, cells, text, kind in entries if kind.startswith("unknown"))
    # count packet headers as recognized metadata, not instruction?
    instr = [e for e in entries if e[3] != "packet"]
    instr_known = [e for e in instr if not e[3].startswith("unknown")]
    return {
        "entries_including_prefix": len(entries),
        "instructions": len(instr),
        "recognized_instructions": len(instr_known),
        "unknown_instructions": len(instr) - len(instr_known),
        "packet_prefix_cells": len(entries) - len(instr),
        "cells_total": total_cells,
        "cells_known": known,
        "cells_unknown": unk,
        "cell_coverage": round(known / total_cells, 4) if total_cells else 0,
        "entry_coverage": round(len(instr_known) / len(instr), 4) if instr else 0,
        "kinds": dict(Counter(e[3] for e in entries)),
    }
