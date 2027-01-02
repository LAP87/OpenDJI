#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline inventory of Pigeon (G2) and Sparrow2 (G3/N3) modem-firmware artifacts.

This tool is part of the WA020 (Neo 2) -> Pigeon porting study.  It reads local
plaintext/extracted firmware trees read-only, hashes every relevant file, and
emits a deterministic JSON inventory.  It never talks to a device, never
decrypts, never embeds keys, and never copies vendor binaries into the repo.

What is inventoried:

* DJI ``dji.json`` ``support_type`` entries for each platform root (G2 ``01.15``,
  G3 ``01.00.1600``, N3 ``01.00.1300`` and ``01.00.1500``).
* Pigeon ``/vendor/modem_firmware/{pigeon,pigeon_*}`` variants: file size,
  SHA-256, ``cp_info.txt`` text, and ``IM*H`` container metadata (header fields
  and chunk table) parsed with ``pigeon_unpack.parse_container`` (keyless).
* Sparrow2 ``/vendor/modem_firmware/sparrow2`` root + all variant directories:
  file size, SHA-256, SDRH/IM*H kind, and ``IM*H`` container metadata.
* Optional decrypted/plaintext chunk trees (G3 1600 ``radio-analysis``,
  N3 1500 live dumps, N3 1300 live AP/L1C dumps, ``decrypted-all`` and Pigeon
  variant chunk trees): size, SHA-256, and chunk ``.ini`` load metadata.
* NVRAM/auxiliary file comparison across variants (``cp_nvram.bin``,
  ``rf_nvram.bin``, ``rta7_nvram_r2.bin``, ``share_info.bin``, ``ipc.bin``,
  ``pwr.bin``): size/SHA-256 equality groups and byte-diff summaries.

Default roots are the local safe artifact paths used by the workplan
(``docs/pigeon-wa020-port-workplan.md``).  Override them with repeated
``--root LABEL=PATH`` arguments, or point ``--decrypted-root`` at a different
tree.  Missing roots are recorded as ``present: false`` and skipped unless
``--strict`` is given.

Usage::

    python3 tools/pigeon/wa020_inventory.py --out wa020_inventory.json --pretty
    python3 tools/pigeon/wa020_inventory.py --root g2_01.15.0000=/path/to/slot2

Output JSON contains hashes, sizes, metadata, relative paths and small text
fields (``cp_info.txt``) only; no vendor binaries and no key material.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any, Iterable

# Make the sibling keyless container reader importable when invoked from any cwd.
_HERE = Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))
import pigeon_unpack  # noqa: E402

SCHEMA = "pigeon-wa020-inventory-v1"

DEFAULT_ROOTS: dict[str, str] = {
    "g2_01.15.0000": "/home/lenny/.opendji-safe/zv900/plaintext/01.15.0000/extracted/slot2",
    "g3_01.00.1600": "/home/lenny/.opendji-safe/g3-1600-full/full",
    "n3_01.00.1300": "/home/lenny/.opendji-safe/zv300/live-1300-20270101",
    "n3_01.00.1500": "/home/lenny/.opendji-safe/zv300/live-1500-20261231",
}

# Optional plaintext/decrypted inputs used for W1.  These are not vendor
# partitions, so they are recorded in a separate section.
DEFAULT_DECRYPTED_ROOTS: dict[str, str] = {
    "decrypted-all": "/home/lenny/.opendji-safe/decrypted-all",
    "g3_1600_radio_decrypted": "/home/lenny/.opendji-safe/g3-1600-full/radio-analysis/decrypted",
    "n3_1500_radio_plaintext": "/home/lenny/.opendji-safe/zv300/plaintext/01.00.1500/radio/plaintext",
    "n3_1300_live_plaintext": "/home/lenny/.opendji-safe/n3-all-variants-20261225/plaintext",
    "pigeon_decrypted": "/home/lenny/.opendji-safe/zv900/pigeon_variants",
    "n3_0900_p5_plaintext": "/home/lenny/.opendji-safe/zv300/gap_run/plaintext/p5",
}

AUX_FILES = {
    "cp_nvram.bin",
    "rf_nvram.bin",
    "rta7_nvram_r2.bin",
    "share_info.bin",
    "ipc.bin",
    "pwr.bin",
}

# Pairwise byte-diff summaries produced by the script when both files exist.
DIFF_PAIRS = [
    ("Pigeon G2 za530 vs za530_lite rta7_nvram_r2",
     ("g2_01.15.0000", "pigeon_za530", "rta7_nvram_r2.bin"),
     ("g2_01.15.0000", "pigeon_za530_lite", "rta7_nvram_r2.bin")),
    ("Pigeon G2 za530 vs wa520 rta7_nvram_r2",
     ("g2_01.15.0000", "pigeon_za530", "rta7_nvram_r2.bin"),
     ("g2_01.15.0000", "pigeon_wa520", "rta7_nvram_r2.bin")),
    ("G3 1600 wa020 vs za530_lite cp_nvram.bin",
     ("g3_01.00.1600", "wa020", "cp_nvram.bin"),
     ("g3_01.00.1600", "za530_lite", "cp_nvram.bin")),
    ("G3 1600 wa020 vs za530_lite rf_nvram.bin",
     ("g3_01.00.1600", "wa020", "rf_nvram.bin"),
     ("g3_01.00.1600", "za530_lite", "rf_nvram.bin")),
    ("G3 1600 wa020 vs za530_lite share_info.bin",
     ("g3_01.00.1600", "wa020", "share_info.bin"),
     ("g3_01.00.1600", "za530_lite", "share_info.bin")),
    ("G3 1600 wa020 vs za530_lite ipc.bin",
     ("g3_01.00.1600", "wa020", "ipc.bin"),
     ("g3_01.00.1600", "za530_lite", "ipc.bin")),
    ("G3 1600 wa020 vs za530_lite pwr.bin",
     ("g3_01.00.1600", "wa020", "pwr.bin"),
     ("g3_01.00.1600", "za530_lite", "pwr.bin")),
    ("N3 1300 wa020 vs za530_lite pwr.bin",
     ("n3_01.00.1300", "wa020", "pwr.bin"),
     ("n3_01.00.1300", "za530_lite", "pwr.bin")),
    ("N3 1500 wa020 vs za530_lite pwr.bin",
     ("n3_01.00.1500", "wa020", "pwr.bin"),
     ("n3_01.00.1500", "za530_lite", "pwr.bin")),
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def file_kind(path: Path) -> str:
    with path.open("rb") as f:
        head = f.read(0x404)
    if head[:4] == b"IM*H" or (len(head) >= 0x404 and head[0x400:0x404] == b"IM*H"):
        return "imah"
    if head[:4] == b"SDRH":
        return "sdrs"
    return "raw"


def parse_container_safe(path: Path) -> dict[str, Any] | None:
    """Return keyless IM*H metadata using pigeon_unpack, or None."""
    try:
        c = pigeon_unpack.parse_container(path)
    except (ValueError, OSError, struct.error) as exc:  # pragma: no cover - defensive
        return {"error": f"{type(exc).__name__}: {exc}"}
    d = c.to_dict()
    # Remove absolute host path; the inventory uses logical relative paths.
    d.pop("path", None)
    return d


def read_text_safe(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def parse_kv_ini(path: Path) -> dict[str, str]:
    data: dict[str, str] = {}
    for line in read_text_safe(path).splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        data[k.strip()] = v.strip()
    return data


def record_file(path: Path, rel: str, include_container: bool = True) -> dict[str, Any]:
    kind = file_kind(path)
    rec: dict[str, Any] = {
        "rel_path": rel,
        "size": path.stat().st_size,
        "sha256": sha256_file(path),
        "kind": kind,
    }
    if path.name == "cp_info.txt" or path.suffix == ".txt":
        rec["text"] = read_text_safe(path).rstrip("\n")
    if include_container:
        if kind == "imah":
            rec["container"] = parse_container_safe(path)
        elif kind == "sdrs":
            rec["sdrs"] = parse_sdrs_header(path)
    return rec


def parse_sdrs_header(path: Path) -> dict[str, Any]:
    """Keyless SDRH v1.3 header/module metadata (no payload contents)."""
    data = path.read_bytes()
    if len(data) < 32 or data[:4] != b"SDRH" or data[0x10:0x14] != b"SDRH":
        return {"error": "not an SDRH v1.3 container"}
    total_size = struct.unpack_from("<I", data, 12)[0]
    section_id, load_addr, payload_size = struct.unpack_from("<III", data, 0x14)
    out: dict[str, Any] = {
        "version": data[4],
        "total_size": total_size,
        "total_size_matches": total_size == len(data),
        "section_id": section_id,
        "load_addr": load_addr,
        "payload_size": payload_size,
    }
    if len(data) >= 0x34 and struct.unpack_from("<I", data, 0x20)[0] == 0x0103CC55:
        magic, f24, f28, extra, checksum = struct.unpack_from("<IIIII", data, 0x20)
        out["module"] = {
            "magic": magic,
            "field_0x24": f24,
            "field_0x28": f28,
            "header_extra_size": extra,
            "header_checksum": checksum,
            "header_checksum_ok": checksum == (magic ^ f24 ^ f28 ^ extra),
            "payload_offset": 0x20 + extra,
        }
    return out


def find_dji_json(root: Path) -> Path | None:
    for rel in ("system/etc/dji.json", "vendor/etc/dji.json"):
        candidate = root / rel
        if candidate.is_file():
            return candidate
    return None


def extract_support_type(obj: Any) -> dict[str, Any] | None:
    """Return the multi_type_compatibility-like dict carrying support_type.

    Prefers the outer dict (with switch_ap_mask/firmware_path) when the list
    itself sits under ``multi_type_list``.
    """
    if isinstance(obj, dict):
        if "multi_type_list" in obj and isinstance(obj["multi_type_list"], dict):
            inner = obj["multi_type_list"]
            merged = dict(inner)
            for k in ("status", "switch_ap_mask", "pair_auto_switch", "firmware_path"):
                if k in obj:
                    merged.setdefault(k, obj[k])
            return merged
        if "support_type" in obj and isinstance(obj["support_type"], list):
            return obj
        for value in obj.values():
            found = extract_support_type(value)
            if found is not None:
                return found
    elif isinstance(obj, list):
        for value in obj:
            found = extract_support_type(value)
            if found is not None:
                return found
    return None


def inventory_dji_json(root: Path) -> dict[str, Any]:
    path = find_dji_json(root)
    if path is None:
        return {"present": False}
    raw = path.read_bytes()
    result: dict[str, Any] = {
        "present": True,
        "rel_path": path.relative_to(root).as_posix(),
        "size": len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
    }
    try:
        doc = json.loads(raw)
    except Exception as exc:  # pragma: no cover - defensive
        result["parse_error"] = f"{type(exc).__name__}: {exc}"
        return result
    mtc = extract_support_type(doc.get("sdrs_agent_service", {}).get("configuration", {}))
    if mtc is None:
        mtc = extract_support_type(doc)
    if mtc is not None:
        result["multi_type_default"] = mtc.get("multi_type_default")
        result["switch_ap_mask"] = mtc.get("switch_ap_mask")
        result["status"] = mtc.get("status")
        result["pair_auto_switch"] = mtc.get("pair_auto_switch")
        result["firmware_path"] = mtc.get("firmware_path")
        result["support_type"] = mtc.get("support_type", [])
        cfg = doc.get("sdrs_agent_service", {}).get("configuration", {})
        result["nvram_files"] = cfg.get("nvram_files")
        names = [
            e.get("drone_name")
            for e in result["support_type"]
            if isinstance(e, dict) and e.get("drone_name")
        ]
        result["support_type_names"] = names
        result["has_wa020"] = any(
            isinstance(e, dict)
            and (
                str(e.get("drone_name", "")).lower() == "wa020"
                or int(e.get("drone_type", -1)) == 124
                or int(e.get("sdr_id", -1)) == 158
            )
            for e in result["support_type"]
        )
    return result


def inventory_pigeon(root: Path) -> dict[str, Any]:
    mf = root / "vendor" / "modem_firmware"
    if not mf.is_dir():
        return {"present": False}
    variants: dict[str, Any] = {}
    for d in sorted([
        p for p in mf.iterdir()
        if p.is_dir() and (p.name == "pigeon" or p.name.startswith("pigeon_"))
    ]):
        files = []
        for p in sorted([x for x in d.rglob("*") if x.is_file()]):
            rel = p.relative_to(mf).as_posix()
            files.append(record_file(p, rel))
        variants[d.name] = {"files": files, "file_count": len(files), "total_size": sum(f["size"] for f in files)}
    if not variants:
        return {"present": False}
    return {"present": True, "root_rel": "vendor/modem_firmware", "variants": variants}


def inventory_sparrow2(root: Path) -> dict[str, Any]:
    mf = root / "vendor" / "modem_firmware" / "sparrow2"
    if not mf.is_dir():
        return {"present": False}
    root_files = []
    variants: dict[str, Any] = {}
    for p in sorted([x for x in mf.iterdir() if x.is_file()]):
        root_files.append(record_file(p, p.name))
    for d in sorted([p for p in mf.iterdir() if p.is_dir()]):
        files = []
        for p in sorted([x for x in d.rglob("*") if x.is_file()]):
            rel = p.relative_to(mf).as_posix()
            files.append(record_file(p, rel))
        variants[d.name] = {"files": files, "file_count": len(files), "total_size": sum(f["size"] for f in files)}
    return {
        "present": True,
        "root_rel": "vendor/modem_firmware/sparrow2",
        "files": root_files,
        "variants": variants,
    }


def inventory_plaintext_tree(root: Path) -> dict[str, Any]:
    if not root.is_dir():
        return {"present": False}
    groups: dict[str, Any] = {}
    for p in sorted(root.rglob("*.bin")):
        rel = p.relative_to(root).as_posix()
        parts = rel.split("/")
        group = parts[0] if len(parts) > 1 else "."
        variant = "/".join(parts[1:-1]) if len(parts) > 2 else ""
        ini = p.with_suffix(".ini")
        rec: dict[str, Any] = {
            "rel_path": rel,
            "size": p.stat().st_size,
            "sha256": sha256_file(p),
        }
        if ini.is_file():
            rec["ini"] = parse_kv_ini(ini)
        head = p.parent / (p.name.split("_")[0] + "_head.ini")
        if head.is_file():
            rec["head_ini"] = parse_kv_ini(head)
        g = groups.setdefault(group, {"variants": {}})
        v = g["variants"].setdefault(variant or ".", {"chunks": []})
        v["chunks"].append(rec)
    return {"present": True, "groups": groups}


def diff_bytes(a: bytes, b: bytes) -> dict[str, Any]:
    n = min(len(a), len(b))
    diffs = [i for i in range(n) if a[i] != b[i]]
    first = diffs[:16]
    return {
        "size_a": len(a),
        "size_b": len(b),
        "equal": a == b,
        "differing_bytes_in_common_prefix": len(diffs),
        "differing_byte_offsets_head": first,
        "trailing_bytes_a": len(a) - n,
        "trailing_bytes_b": len(b) - n,
    }


def file_lookup(root: Path, variant: str, name: str) -> Path | None:
    if variant == "pigeon":
        return root / "vendor" / "modem_firmware" / "pigeon" / name
    if variant == "sparrow2_root":
        return root / "vendor" / "modem_firmware" / "sparrow2" / name
    if variant.startswith("pigeon_") or variant.startswith("sparrow2_"):
        folder = variant.split("_", 1)[1] if variant.startswith("sparrow2_") else variant
        if variant.startswith("sparrow2_"):
            return root / "vendor" / "modem_firmware" / "sparrow2" / folder / name
        return root / "vendor" / "modem_firmware" / variant / name
    return root / "vendor" / "modem_firmware" / "sparrow2" / variant / name


def build_nvram_comparison(root_paths: dict[str, Path]) -> dict[str, Any]:
    aux: dict[str, Any] = {}
    for label, root in sorted(root_paths.items()):
        if not root.is_dir():
            continue
        base = root / "vendor" / "modem_firmware"
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*.bin")):
            if p.name not in AUX_FILES:
                continue
            rel = p.relative_to(base).as_posix()
            aux[f"{label}/{rel}"] = {
                "size": p.stat().st_size,
                "sha256": sha256_file(p),
            }
    groups: dict[str, list[str]] = {}
    for key, rec in aux.items():
        gid = f'{rec["size"]}:{rec["sha256"]}'
        groups.setdefault(gid, []).append(key)
    pairs = []
    for label, a, b in DIFF_PAIRS:
        ra, va, na = a
        rb, vb, nb = b
        root_a = root_paths.get(ra)
        root_b = root_paths.get(rb)
        pa = file_lookup(root_a, va, na) if root_a is not None else None
        pb = file_lookup(root_b, vb, nb) if root_b is not None else None
        if pa and pb and pa.is_file() and pb.is_file():
            ba, bb = pa.read_bytes(), pb.read_bytes()
            entry = {
                "pair": label,
                "a": f"{ra}/{va}/{na}",
                "b": f"{rb}/{vb}/{nb}",
                "sha256_a": hashlib.sha256(ba).hexdigest(),
                "sha256_b": hashlib.sha256(bb).hexdigest(),
            }
            entry.update(diff_bytes(ba, bb))
            pairs.append(entry)
        else:
            pairs.append({"pair": label, "a": f"{ra}/{va}/{na}", "b": f"{rb}/{vb}/{nb}", "present": False})
    return {"aux_files": aux, "equality_groups": groups, "pairs": pairs}


def parse_root_overrides(values: Iterable[str]) -> dict[str, str]:
    out: dict[str, str] = {}
    for value in values:
        if "=" not in value:
            raise SystemExit(f"--root expects LABEL=PATH, got: {value!r}")
        label, path = value.split("=", 1)
        if not label or not path:
            raise SystemExit(f"--root expects LABEL=PATH, got: {value!r}")
        out[label] = path
    return out


def build_inventory(root_paths: dict[str, Path], decrypted_paths: dict[str, Path]) -> dict[str, Any]:
    inv: dict[str, Any] = {
        "schema": SCHEMA,
        "roots": {},
        "decrypted": {},
    }
    root_entries: dict[str, Any] = {}
    for label, root in root_paths.items():
        entry: dict[str, Any] = {"present": root.is_dir()}
        if not entry["present"]:
            inv["roots"][label] = entry
            continue
        entry["dji_json"] = inventory_dji_json(root)
        pigeon = inventory_pigeon(root)
        sparrow2 = inventory_sparrow2(root)
        if pigeon.get("present"):
            entry["pigeon"] = pigeon
        if sparrow2.get("present"):
            entry["sparrow2"] = sparrow2
        inv["roots"][label] = entry
        root_entries[label] = entry
    for label, root in decrypted_paths.items():
        inv["decrypted"][label] = inventory_plaintext_tree(root)
    # Comparison helper uses paths transiently; not serialized.
    inv["nvram_comparison"] = build_nvram_comparison(root_paths)
    return inv


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--root", action="append", default=[], metavar="LABEL=PATH",
                   help="override or add a platform root (repeatable)")
    p.add_argument("--decrypted-root", action="append", default=[], metavar="LABEL=PATH",
                   help="override or add a plaintext/decrypted root (repeatable)")
    p.add_argument("--no-decrypted", action="store_true",
                   help="skip optional decrypted/plaintext trees")
    p.add_argument("--out", metavar="PATH", help="write JSON inventory to PATH")
    p.add_argument("--pretty", action="store_true", help="indent JSON output")
    p.add_argument("--strict", action="store_true", help="fail if any default root is missing")
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    roots = {k: Path(v) for k, v in DEFAULT_ROOTS.items()}
    roots.update({k: Path(v) for k, v in parse_root_overrides(args.root).items()})
    decrypted: dict[str, Path] = {}
    if not args.no_decrypted:
        decrypted = {k: Path(v) for k, v in DEFAULT_DECRYPTED_ROOTS.items()}
        decrypted.update({k: Path(v) for k, v in parse_root_overrides(args.decrypted_root).items()})
    missing = [k for k, p in roots.items() if not p.is_dir()]
    if args.strict and missing:
        print("missing required roots: " + ", ".join(missing), file=sys.stderr)
        return 2
    inv = build_inventory(roots, decrypted)
    text = json.dumps(inv, indent=2 if args.pretty else None, sort_keys=True)
    if args.out:
        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(text + "\n", encoding="utf-8")
        print(f"wrote {out_path} ({out_path.stat().st_size} bytes)")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
