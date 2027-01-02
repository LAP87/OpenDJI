#!/usr/bin/env python3
"""Clean-room decoder coverage report for G2 Pigeon cp.img DSP chunks.

Inputs are read-only local references; no reference code is copied into OpenDJI.
Outputs: out/decoder_coverage.json, out/decoder_report.md
Evidence labels: HOST/STATIC for local measurements, EXTERNAL for reference tools.
"""
from __future__ import annotations
import collections, csv, json, os, re, struct, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import g2_ceva_common as cc

REFS = Path(os.environ.get("OPENDJI_REFS", str(Path(__file__).resolve().parents[3] / "references/repos")))
OPENOFDM_DIR = REFS / "OpenOFDM/openofdm/fw/dsp"
E420Z_DIR = REFS / "E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm"
ORACLE16 = REFS / "EklavyaSehraway/FreeFPV/external/seewa-eks/info/t32_insn_bruteforce/insn_16.txt"
ATLAS = REFS / "MangoLambda/xc-dsp-toolbox/findings/n3/encodings.csv"
CP_DIR = Path(os.environ.get("PIGEON_CP_DIR", "pigeon-cp"))
IMAGES = {name: CP_DIR / f"cp_{name}.bin" for name in ("X164", "X450", "X451")}
OUT = Path(os.environ.get("CEVA_OUT", "ceva-out"))
OUT.mkdir(parents=True, exist_ok=True)


def load_oracle16():
    t = {}
    for line in ORACLE16.read_text(errors="replace").splitlines():
        if line.startswith("0x"):
            w, _, text = line.partition(" ")
            t[int(w, 16)] = text
    if len(t) != 65536:
        raise ValueError("oracle table incomplete")
    return t


def load_atlas():
    rows = list(csv.DictReader(open(ATLAS, newline="", encoding="utf-8")))
    by_pair = {r["encoding"].upper(): r for r in rows}
    return rows, by_pair


def e420z_metrics(segs):
    sys.path.insert(0, str(E420Z_DIR))
    import cevax
    total_cells = rec_cells = entries = rec_entries = 0
    top_unknown = collections.Counter()
    for seg in segs:
        data = seg["data"]
        cells = list(struct.unpack(f"<{len(data)//2}H", data[: len(data) // 2 * 2]))
        ents = cevax.disassemble(cells, base=seg["address"], show_nops=True)
        for pc, cs, text in ents:
            entries += 1
            total_cells += len(cs)
            if text.startswith(".cells"):
                top_unknown[f"{cs[0]:04X}"] += 1
            else:
                rec_entries += 1
                rec_cells += len(cs)
    return {
        "entries": entries,
        "recognized_entries": rec_entries,
        "unknown_entries": entries - rec_entries,
        "cells": total_cells,
        "recognized_cells": rec_cells,
        "cell_coverage": round(rec_cells / total_cells, 4) if total_cells else 0,
        "entry_coverage": round(rec_entries / entries, 4) if entries else 0,
        "top_unknown_words": [[w, n] for w, n in top_unknown.most_common(20)],
    }


def openofdm_metrics(segs):
    sys.path.insert(0, str(OPENOFDM_DIR))
    import ceva_asm
    instructions = rec = unk = 0
    total_cells = rec_cells = 0
    top_hword = collections.Counter()
    for seg in segs:
        words = cc.mem_to_exec_cells(seg["data"])
        i = 0
        while i < len(words):
            try:
                text, n = ceva_asm.decode_one(words, i, 0)
                text = text.strip()
            except Exception:
                text, n = ".hword", 1
            n = max(1, n)
            instructions += 1
            total_cells += n
            if text.startswith(".hword") or text.startswith("undef"):
                unk += 1
                if n == 1:
                    top_hword[f"{words[i]:04X}"] += 1
            else:
                rec += 1
                rec_cells += n
            i += n
    return {
        "instructions": instructions,
        "recognized": rec,
        "unknown": unk,
        "cells": total_cells,
        "recognized_cells": rec_cells,
        "cell_coverage": round(rec_cells / total_cells, 4) if total_cells else 0,
        "entry_coverage": round(rec / instructions, 4) if instructions else 0,
        "top_hword": [[w, n] for w, n in top_hword.most_common(20)],
    }


def freefpv_oracle_metrics(segs, oracle16):
    """Load the cached FreeFPV reversed listing if present; otherwise report cache-only."""
    base = OUT / "oracle_reversed"
    out = {}
    for name in IMAGES:
        p = base / f"{name}.lst"
        if not p.exists():
            continue
        lines = p.read_text(errors="replace").splitlines()
        st = dict(lines=0, prefix=0, undef16=0, undef32=0, rec16=0, rec32=0,
                  cells=0, cells_rec=0, low8=0, unknown16_words=collections.Counter())
        for l in lines:
            if not l or l.startswith(";"):
                continue
            m = re.match(r"^([0-9a-f]{8}):\s+([0-9a-f]+)\s+(.*)$", l)
            if not m:
                continue
            raw, rest = m.group(2), m.group(3).strip()
            ncell = len(raw) // 4
            text = rest.split(" [")[0].split(";")[0].strip()
            st["lines"] += 1
            st["cells"] += ncell
            if text.startswith("SQ.prefix"):
                st["prefix"] += 1
                st["cells_rec"] += ncell
            elif text.startswith("undef"):
                if ncell == 1:
                    st["undef16"] += 1
                    w = int(raw[:4], 16)
                    # raw is execution-order cell hex? oracle listing raw is little-endian bytes printed hex; first cell is low 4 hex? see generator
                else:
                    st["undef32"] += 1
            else:
                if ncell == 1:
                    st["rec16"] += 1
                else:
                    st["rec32"] += 1
                st["cells_rec"] += ncell
            if "low8=" in rest:
                st["low8"] += 1
        instrs = st["lines"] - st["prefix"]
        out[name] = {
            "instructions_including_prefix": st["lines"],
            "prefix": st["prefix"],
            "instructions": instrs,
            "recognized_instructions": st["rec16"] + st["rec32"],
            "undef16": st["undef16"],
            "undef32": st["undef32"],
            "cells": st["cells"],
            "cells_recognized": st["cells_rec"],
            "cell_coverage": round(st["cells_rec"] / st["cells"], 4) if st["cells"] else 0,
            "instruction_coverage": round((st["rec16"] + st["rec32"]) / instrs, 4) if instrs else 0,
            "low8_annotated": st["low8"],
        }
    return out


def atlas_metrics(segs, by_pair):
    hits = collections.Counter()
    total_pairs = 0
    for seg in segs:
        ex = cc.mem_to_exec_cells(seg["data"])
        for i in range(len(ex) - 1):
            total_pairs += 1
            pair = f"{ex[i]:04X} {ex[i+1]:04X}"
            r = by_pair.get(pair)
            if r:
                hits[(r["family"], r["status"])] += 1
    return {
        "pairs": total_pairs,
        "atlas_pair_hits": sum(hits.values()),
        "top_families": [[f"{f} ({s})", n] for (f, s), n in hits.most_common(12)],
    }


def main():
    oracle16 = load_oracle16()
    atlas_rows, by_pair = load_atlas()
    old = json.loads((OUT / "decoder_coverage.json").read_text()) if (OUT / "decoder_coverage.json").exists() else {}
    result = {}
    for name, path in IMAGES.items():
        data = path.read_bytes()
        recs, term = cc.parse_records(data)
        segs1 = cc.reassemble(data, recs, 1)
        entry = old.get(name, {})
        entry.update({
            "path": str(path),
            "size": len(data),
            "sha256": cc.sha256(data),
            "records": len(recs),
            "type1_segments": [[hex(s["address"]), len(s["data"])] for s in segs1],
            "e420z_sdk": e420z_metrics(segs1),
            "openofdm_decoder": openofdm_metrics(segs1),
            "atlas_pairs": atlas_metrics(segs1, by_pair),
        })
        # include extended hybrid walker if already computed
        if "extended_hybrid_walker" not in entry:
            entry["extended_hybrid_walker"] = {}
        result[name] = entry
    ff = freefpv_oracle_metrics({k: None for k in IMAGES}, oracle16)
    for k, v in ff.items():
        result[k]["freefpv_public_x1622_oracle_reversed"] = v
    # attach cached oracle summary if available
    summ = OUT / "oracle_reversed" / "summary.json"
    if summ.exists():
        s = json.loads(summ.read_text())
        for k, v in s.items():
            result[k]["freefpv_oracle_reversed_summary"] = v

    (OUT / "decoder_coverage.json").write_text(json.dumps(result, indent=2) + "\n")

    md = ["# G2 Pigeon CEVA decoder coverage (HOST + STATIC)", ""]
    md += [
        "Inputs: wm169 `cp_X164.bin`, `cp_X450.bin`, `cp_X451.bin` from "
        f"`{CP_DIR}` (read-only, `PIGEON_CP_DIR`). All counts use "
        "reassembled type-1 segments only. License/evidence note: E420Z SDK and "
        "MangoLambda toolbox are AGPL and used read-only as reference/oracle; "
        "OpenOFDM `fw/dsp` is MIT clean-room; FreeFPV oracle tables are read-only "
        "facts. No code was copied into the OpenDJI tree.",
        "",
        "| Image | Records (type1/type2) | E420Z SDK cell / entry | OpenOFDM cell / entry | FreeFPV X1622 oracle cell / entry |",
        "|---|---:|---:|---:|---:|",
    ]
    for name in IMAGES:
        e = result[name]
        recs_data = cc.parse_records(IMAGES[name].read_bytes())[0]
        c1 = sum(r.type == 1 for r in recs_data)
        c2 = sum(r.type == 2 for r in recs_data)
        a = e["e420z_sdk"]
        b = e["openofdm_decoder"]
        f = e.get("freefpv_public_x1622_oracle_reversed", {})
        def pct(x):
            return f"{100*x:.1f}%" if x else "n/a"
        md.append(
            f"| {name} | {len(recs_data)} ({c1}/{c2}) | "
            f"{pct(a['cell_coverage'])} / {pct(a['entry_coverage'])} | "
            f"{pct(b['cell_coverage'])} / {pct(b['entry_coverage'])} | "
            f"{pct(f.get('cell_coverage'))} / {pct(f.get('instruction_coverage'))} |"
        )
    md += ["", "## Notes and limits", "",
           "- E420Z SDK uses raw memory-order cells; OpenOFDM and the FreeFPV X1622 oracle walker expect execution-order cells (16-byte line reversal restored by `g2_ceva_common.mem_to_exec_cells`).",
           "- The FreeFPV X1622 oracle covers 16-bit zero-tail forms plus field templates learned from public X1622 tables; its higher coverage is a reference decoder upper bound, not proof of G2 execution semantics.",
           f"- Top E420Z unknown words and OpenOFDM `.hword` counts are in `{OUT / 'decoder_coverage.json'}`; common 32-bit/compact G2 forms remain undecoded by both.",
           "- No device, ADB, RF or partition writes were used."]
    (OUT / "decoder_report.md").write_text("\n".join(md) + "\n")
    print(json.dumps({k: {
        "e420z": result[k]["e420z_sdk"]["cell_coverage"],
        "openofdm": result[k]["openofdm_decoder"]["cell_coverage"],
        "x1622": result[k].get("freefpv_public_x1622_oracle_reversed", {}).get("cell_coverage"),
    } for k in IMAGES}, indent=2))


if __name__ == "__main__":
    main()
