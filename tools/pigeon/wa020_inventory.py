#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline artifact and hash inventory tool for Pigeon vs Sparrow2 WA020 analysis.

Walks one or more local firmware variant directories (never writes to devices,
never embeds vendor keys or binaries), computes file sizes and SHA-256 digests,
extracts IM*H v2 container headers via `pigeon_unpack.parse_container`, parses
`cp_info.txt` and `dji.json` `multi_type_compatibility` entries, and diffs
selected NVRAM/config binaries byte-for-byte.

Example::

    python3 tools/pigeon/wa020_inventory.py \\
      --dji-json g2=/path/to/g2/system/etc/dji.json \\
      --dji-json g3=/path/to/g3/system/etc/dji.json \\
      --variant g2:pigeon_za530=/path/to/g2/vendor/modem_firmware/pigeon_za530 \\
      --variant g3:wa020=/path/to/g3/vendor/modem_firmware/sparrow2/wa020 \\
      --diff rta7_za530_vs_lite=/path/a/rta7_nvram_r2.bin:/path/b/rta7_nvram_r2.bin \\
      --json-out /tmp/opencode/wa020-analysis/wa020_inventory.json \\
      --md-out /tmp/opencode/wa020-analysis/wa020_inventory.md
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_unpack as pu


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def inspect_file(path: Path, rel_name: str) -> dict[str, Any]:
    data = path.read_bytes()
    entry: dict[str, Any] = {
        "rel_path": rel_name,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "is_imh": False,
        "is_sdrh": False,
    }
    if (len(data) >= pu.HEADER_SIZE and data[:4] == pu.MAGIC) or (
        len(data) >= 0x400 + pu.HEADER_SIZE and data[0x400:0x404] == pu.MAGIC
    ):
        try:
            c = pu.parse_container(path)
            entry["is_imh"] = True
            entry["imh"] = {
                "base_offset": c.base_offset,
                "header_version": c.header_version,
                "name": c.name,
                "type": c.type,
                "auth_key": c.auth_key,
                "enc_key": c.enc_key,
                "header_size": c.header_size,
                "signature_size": c.signature_size,
                "payload_size": c.payload_size,
                "plain_cksum": f"0x{c.plain_cksum:08x}",
                "encr_cksum": f"0x{c.encr_cksum:08x}",
                "entry": c.entry.hex(),
                "chunks": [
                    {
                        "id": ch.id,
                        "offset": f"0x{ch.offset:x}",
                        "size": ch.size,
                        "address": f"0x{ch.address:x}",
                        "attrib": f"0x{ch.attrib:x}",
                    }
                    for ch in c.chunks
                ],
            }
        except ValueError as exc:
            entry["imh_error"] = str(exc)
    elif len(data) >= 16 and data[:4] == b"SDRH":
        ver, total_len, hdr_crc = struct.unpack_from("<III", data, 4)
        entry["is_sdrh"] = True
        entry["sdrh"] = {
            "word1": f"0x{ver:08x}",
            "word2": f"0x{total_len:08x}",
            "word3": f"0x{hdr_crc:08x}",
        }
    return entry


def parse_dji_json(path: Path) -> dict[str, Any]:
    raw = json.loads(path.read_text(encoding="utf-8"))
    mtc = raw.get("sdrs_agent_service", {}).get("configuration", {}).get("multi_type_compatibility", {})
    return {
        "path": str(path),
        "sha256": sha256_file(path),
        "size": path.stat().st_size,
        "status": mtc.get("status"),
        "switch_ap_mask": mtc.get("switch_ap_mask"),
        "pair_auto_switch": mtc.get("pair_auto_switch"),
        "firmware_path": mtc.get("firmware_path"),
        "multi_type_default": mtc.get("multi_type_list", {}).get("multi_type_default"),
        "support_type": mtc.get("multi_type_list", {}).get("support_type", []),
    }


def match_dji_json_entries(
    dji_info: dict[str, Any] | None, variant_name: str
) -> list[dict[str, Any]]:
    if not dji_info:
        return []
    matches: list[dict[str, Any]] = []
    for item in dji_info.get("support_type", []):
        if (
            item.get("firmware_fold") == variant_name
            or item.get("firmware_nvram") == variant_name
            or item.get("drone_name") == variant_name
        ):
            matches.append(item)
    return matches


def inspect_variant(
    platform: str,
    variant_name: str,
    root: Path,
    dji_info: dict[str, Any] | None = None,
) -> dict[str, Any]:
    files = sorted(p for p in root.rglob("*") if p.is_file())
    file_entries = [inspect_file(p, str(p.relative_to(root))) for p in files]
    cp_info_path = root / "cp_info.txt"
    cp_info = (
        cp_info_path.read_text(encoding="utf-8", errors="replace").strip()
        if cp_info_path.is_file()
        else None
    )
    return {
        "platform": platform,
        "variant": variant_name,
        "root": str(root),
        "file_count": len(file_entries),
        "cp_info": cp_info,
        "dji_json_matches": match_dji_json_entries(dji_info, variant_name),
        "files": file_entries,
    }


def diff_binary_pair(name: str, path_a: Path, path_b: Path, max_ranges: int = 64) -> dict[str, Any]:
    a = path_a.read_bytes()
    b = path_b.read_bytes()
    common = min(len(a), len(b))
    diff_offsets = [i for i in range(common) if a[i] != b[i]]

    ranges: list[dict[str, Any]] = []
    if diff_offsets:
        start = prev = diff_offsets[0]
        for off in diff_offsets[1:]:
            if off == prev + 1:
                prev = off
            else:
                ranges.append(
                    {
                        "start": f"0x{start:x}",
                        "end": f"0x{prev:x}",
                        "length": prev - start + 1,
                        "a_hex": a[start : min(prev + 1, start + 16)].hex(),
                        "b_hex": b[start : min(prev + 1, start + 16)].hex(),
                    }
                )
                start = prev = off
        ranges.append(
            {
                "start": f"0x{start:x}",
                "end": f"0x{prev:x}",
                "length": prev - start + 1,
                "a_hex": a[start : min(prev + 1, start + 16)].hex(),
                "b_hex": b[start : min(prev + 1, start + 16)].hex(),
            }
        )

    return {
        "name": name,
        "path_a": str(path_a),
        "path_b": str(path_b),
        "size_a": len(a),
        "size_b": len(b),
        "sha256_a": hashlib.sha256(a).hexdigest(),
        "sha256_b": hashlib.sha256(b).hexdigest(),
        "identical": a == b,
        "diff_byte_count": len(diff_offsets) + abs(len(a) - len(b)),
        "diff_range_count": len(ranges),
        "diff_ranges": ranges[:max_ranges],
        "diff_ranges_truncated": len(ranges) > max_ranges,
    }


def render_markdown(report: dict[str, Any]) -> str:
    lines: list[str] = []
    lines.append("# W0 Artifact and Hash Inventory — Pigeon vs Sparrow2 WA020")
    lines.append("")
    lines.append("## `dji.json` compatibility tables")
    lines.append("")
    for plat, info in report.get("dji_json", {}).items():
        lines.append(
            f"- **{plat}** (`{info['size']}` B, SHA-256 `{info['sha256'][:16]}…`): "
            f"default=`{info['multi_type_default']}`, `switch_ap_mask={info['switch_ap_mask']}`, "
            f"`support_type` count={len(info['support_type'])}"
        )
    lines.append("")

    lines.append("## Variant file matrix")
    lines.append("")
    lines.append("| Platform | Variant | File | Size (B) | SHA-256 (16) | Format / Chunks |")
    lines.append("|---|---|---|---:|---|---|")
    for v in report.get("variants", []):
        for f in v["files"]:
            fmt = "raw"
            if f["is_imh"] and "imh" in f:
                imh = f["imh"]
                chunks = ", ".join(f"{c['id']}:{c['size']}@{c['address']}" for c in imh["chunks"])
                fmt = f"IM*H v{imh['header_version']} {imh['auth_key']}/{imh['enc_key']} ({chunks})"
            elif f["is_sdrh"]:
                fmt = "SDRH"
            lines.append(
                f"| `{v['platform']}` | `{v['variant']}` | `{f['rel_path']}` | "
                f"{f['size']:,} | `{f['sha256'][:16]}` | {fmt} |"
            )
    lines.append("")

    lines.append("## Variant `cp_info.txt` and `dji.json` entries")
    lines.append("")
    for v in report.get("variants", []):
        matches = ", ".join(
            f"{m.get('drone_name')} (drone_type={m.get('drone_type')}, sdr_id=0x{int(m.get('sdr_id', 0)):x})"
            for m in v["dji_json_matches"]
        )
        lines.append(f"- **`{v['platform']}:{v['variant']}`**: dji.json=[{matches or 'none'}]")
        if v["cp_info"]:
            lines.append(f"  - `cp_info.txt`: `{v['cp_info']}`")
    lines.append("")

    if report.get("binary_diffs"):
        lines.append("## Binary NVRAM / config diffs")
        lines.append("")
        lines.append("| Comparison | Size A / B | Identical | Diff bytes | Ranges |")
        lines.append("|---|---|---|---:|---|")
        for d in report["binary_diffs"]:
            if d["identical"]:
                rng = "identical"
            else:
                parts = [
                    f"{r['start']}..{r['end']} ({r['a_hex']} vs {r['b_hex']})"
                    for r in d["diff_ranges"][:6]
                ]
                if d["diff_range_count"] > 6:
                    parts.append(f"… +{d['diff_range_count'] - 6} more")
                rng = "; ".join(parts)
            lines.append(
                f"| `{d['name']}` | {d['size_a']:,} / {d['size_b']:,} | "
                f"{'yes' if d['identical'] else 'no'} | {d['diff_byte_count']:,} | {rng} |"
            )
        lines.append("")

    return "\n".join(lines)


def _parse_kv(spec: str, sep: str = "=") -> tuple[str, str]:
    if sep not in spec:
        raise ValueError(f"expected KEY{sep}VALUE, got {spec!r}")
    k, v = spec.split(sep, 1)
    return k.strip(), v.strip()


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument(
        "--dji-json",
        action="append",
        default=[],
        metavar="PLATFORM=PATH",
        help="dji.json file to parse for a platform label",
    )
    p.add_argument(
        "--variant",
        action="append",
        default=[],
        metavar="PLATFORM:VARIANT=DIR",
        help="variant directory to inventory",
    )
    p.add_argument(
        "--diff",
        action="append",
        default=[],
        metavar="NAME=PATH_A:PATH_B",
        help="binary file pair to diff byte-for-byte",
    )
    p.add_argument("--json-out", type=Path, help="write full JSON inventory to path")
    p.add_argument("--md-out", type=Path, help="write markdown summary to path")
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    dji_map: dict[str, dict[str, Any]] = {}
    for spec in args.dji_json:
        plat, raw_path = _parse_kv(spec)
        dji_map[plat] = parse_dji_json(Path(raw_path))

    variants: list[dict[str, Any]] = []
    for spec in args.variant:
        lhs, raw_dir = _parse_kv(spec)
        plat, vname = _parse_kv(lhs, ":")
        variants.append(inspect_variant(plat, vname, Path(raw_dir), dji_map.get(plat)))

    diffs: list[dict[str, Any]] = []
    for spec in args.diff:
        name, pair = _parse_kv(spec)
        pa, pb = _parse_kv(pair, ":")
        diffs.append(diff_binary_pair(name, Path(pa), Path(pb)))

    report = {
        "dji_json": dji_map,
        "variants": variants,
        "binary_diffs": diffs,
    }

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    md = render_markdown(report)
    if args.md_out:
        args.md_out.parent.mkdir(parents=True, exist_ok=True)
        args.md_out.write_text(md, encoding="utf-8")
    if not args.json_out and not args.md_out:
        print(md)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
