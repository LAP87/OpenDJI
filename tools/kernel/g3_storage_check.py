#!/usr/bin/env python3
"""Read-only ext4 geometry and 124 MiB slice inspection for G3 storage checks.

The N3 runtime permissive image is a 4 MiB ext4 filesystem placed in the
inactive vendor slot at offset 124 MiB.  This helper checks the same geometry
on G3 vendor images without modifying them: ext4 superblock values, group
descriptor and block-bitmap state for the slice, free-tail extent, and the
SHA-256 of the slice bytes.

It reads files only.  No mount, loop device, debugfs write or block-device
access is used.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import sys
from pathlib import Path

EXT4_MAGIC = 0xEF53
SECTOR = 512
DEFAULT_OFFSET_MIB = 124
DEFAULT_LENGTH_BYTES = 4 << 20


def sha256_file(path: str | Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def zeros_sha256(size: int) -> str:
    h = hashlib.sha256()
    block = b"\0" * (1 << 16)
    while size > 0:
        n = min(size, len(block))
        h.update(block[:n])
        size -= n
    return h.hexdigest()


def _bit_used(bitmap: bytes, index: int) -> bool:
    return bool((bitmap[index // 8] >> (index % 8)) & 1)


def inspect_ext4(
    path: str | Path,
    offset_mib: int = DEFAULT_OFFSET_MIB,
    length_bytes: int = DEFAULT_LENGTH_BYTES,
) -> dict:
    """Return a JSON-serialisable read-only summary of an ext4 image."""
    path = Path(path)
    file_size = path.stat().st_size
    result: dict = {
        "path": str(path),
        "file_size": file_size,
        "sha256": sha256_file(path),
        "slice": {
            "offset_mib": offset_mib,
            "offset_bytes": offset_mib << 20,
            "length_bytes": length_bytes,
            "sector_start": (offset_mib << 20) // SECTOR,
            "sectors": length_bytes // SECTOR,
        },
    }
    with open(path, "rb") as f:
        f.seek(1024)
        sb = f.read(1024)
        if len(sb) < 1024:
            raise ValueError(f"{path}: shorter than an ext4 superblock")
        magic = struct.unpack_from("<H", sb, 0x38)[0]
        if magic != EXT4_MAGIC:
            raise ValueError(f"{path}: not ext4 at offset 1024 (magic {magic:#x})")
        inodes = struct.unpack_from("<I", sb, 0x00)[0]
        blocks_lo = struct.unpack_from("<I", sb, 0x04)[0]
        free_blocks_lo = struct.unpack_from("<I", sb, 0x0C)[0]
        free_inodes = struct.unpack_from("<I", sb, 0x10)[0]
        log_block_size = struct.unpack_from("<I", sb, 0x18)[0]
        block_size = 1024 << log_block_size
        blocks_per_group = struct.unpack_from("<I", sb, 0x20)[0]
        inodes_per_group = struct.unpack_from("<I", sb, 0x28)[0]
        incompat = struct.unpack_from("<I", sb, 0x60)[0]
        ro_compat = struct.unpack_from("<I", sb, 0x64)[0]
        compat = struct.unpack_from("<I", sb, 0x5C)[0]
        desc_size = struct.unpack_from("<H", sb, 0xFE)[0] or 32
        blocks_hi = struct.unpack_from("<I", sb, 0x150)[0] if incompat & 0x80 else 0
        free_hi = struct.unpack_from("<I", sb, 0x158)[0] if incompat & 0x80 else 0
        blocks = blocks_lo | (blocks_hi << 32)
        free_blocks = free_blocks_lo | (free_hi << 32)
        expected_size = blocks * block_size
        result.update(
            {
                "block_size": block_size,
                "block_count": blocks,
                "expected_size": expected_size,
                "shortfall_bytes": expected_size - file_size,
                "inode_count": inodes,
                "inodes_per_group": inodes_per_group,
                "free_blocks": free_blocks,
                "free_bytes": free_blocks * block_size,
                "free_mib": round(free_blocks * block_size / (1 << 20), 2),
                "free_inodes": free_inodes,
                "blocks_per_group": blocks_per_group,
                "groups": (blocks + blocks_per_group - 1) // blocks_per_group,
                "desc_size": desc_size,
                "features": {"compat": compat, "incompat": incompat, "ro_compat": ro_compat},
            }
        )

        group_count = (blocks + blocks_per_group - 1) // blocks_per_group
        gdt_offset = (2 if block_size == 1024 else 1) * block_size
        groups = []
        for g in range(group_count):
            f.seek(gdt_offset + g * desc_size)
            desc = f.read(desc_size)
            if len(desc) < 32:
                raise ValueError(f"{path}: truncated group descriptor {g}")
            bb_lo, ib_lo, it_lo = struct.unpack_from("<III", desc, 0)
            free_b, free_i, used_dirs = struct.unpack_from("<HHH", desc, 12)
            flags = struct.unpack_from("<H", desc, 18)[0]
            valid_blocks = min(blocks_per_group, blocks - g * blocks_per_group)
            entry = {
                "group": g,
                "block_start": g * blocks_per_group,
                "valid_blocks": valid_blocks,
                "block_bitmap": bb_lo,
                "inode_bitmap": ib_lo,
                "inode_table": it_lo,
                "free_blocks": free_b,
                "free_inodes": free_i,
                "used_dirs": used_dirs,
                "flags": flags,
            }
            if valid_blocks <= 0 or bb_lo * block_size >= file_size:
                entry["bitmap_available"] = False
                groups.append(entry)
                continue
            f.seek(bb_lo * block_size)
            bitmap = f.read((valid_blocks + 7) // 8)
            if len(bitmap) * 8 < valid_blocks:
                entry["bitmap_available"] = False
                groups.append(entry)
                continue
            used_bits = [
                i for i in range(valid_blocks) if _bit_used(bitmap, i)
            ]
            entry["bitmap_available"] = True
            entry["used_blocks_from_bitmap"] = len(used_bits)
            entry["highest_used_block"] = (g * blocks_per_group + used_bits[-1]) if used_bits else None
            if g == 0:
                free_tail = 0
                for i in range(valid_blocks - 1, -1, -1):
                    if _bit_used(bitmap, i):
                        break
                    free_tail += 1
                entry["free_tail_blocks"] = free_tail
                entry["free_tail_start_block"] = valid_blocks - free_tail
                entry["free_tail_start_mib"] = round(
                    (valid_blocks - free_tail) * block_size / (1 << 20), 2
                )
            groups.append(entry)
        result["groups_detail"] = groups

        slice_offset = offset_mib << 20
        slice_end = slice_offset + length_bytes
        slice_blocks = list(range(slice_offset // block_size, (slice_end + block_size - 1) // block_size))
        bitmap_states = []
        for b in slice_blocks:
            g = b // blocks_per_group
            in_group = b % blocks_per_group
            if g >= len(groups) or not groups[g].get("bitmap_available"):
                bitmap_states.append(None)
                continue
            # Re-read only when needed; group bitmaps are cached below.
            bitmap_states.append((g, in_group))
        bitmap_cache: dict[int, bytes] = {}
        used_in_slice: int | None = 0
        for state in bitmap_states:
            if state is None or used_in_slice is None:
                used_in_slice = None
                break
            g, in_group = state
            if g not in bitmap_cache:
                f.seek(groups[g]["block_bitmap"] * block_size)
                bitmap_cache[g] = f.read((groups[g]["valid_blocks"] + 7) // 8)
            if _bit_used(bitmap_cache[g], in_group):
                used_in_slice += 1
        f.seek(slice_offset)
        available = min(length_bytes, max(0, file_size - slice_offset))
        slice_data = f.read(available)
        result["slice"].update(
            {
                "read_bytes": len(slice_data),
                "short_read": len(slice_data) != length_bytes,
                "nonzero_bytes": sum(1 for b in slice_data if b),
                "all_zero": len(slice_data) == length_bytes and not any(slice_data),
                "sha256": hashlib.sha256(slice_data).hexdigest(),
                "zeros_sha256": zeros_sha256(length_bytes),
                "blocks": len(slice_blocks),
                "bitmap_used_blocks": used_in_slice,
            }
        )
        return result


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("images", nargs="+", help="raw ext4 image files (read-only)")
    ap.add_argument("--offset-mib", type=int, default=DEFAULT_OFFSET_MIB)
    ap.add_argument("--length-bytes", type=int, default=DEFAULT_LENGTH_BYTES)
    ap.add_argument("--json", action="store_true", help="emit JSON")
    args = ap.parse_args(argv)
    out = []
    for path in args.images:
        try:
            out.append(inspect_ext4(path, args.offset_mib, args.length_bytes))
        except (OSError, ValueError) as exc:
            if args.json:
                out.append({"path": path, "error": str(exc)})
            else:
                print(f"{path}: ERROR: {exc}", file=sys.stderr)
                return 1
    if args.json:
        print(json.dumps(out if len(out) != 1 else out[0], indent=2))
    else:
        for r in out:
            if "error" in r:
                print(f"{r['path']}: ERROR: {r['error']}")
                continue
            s = r["slice"]
            print(
                f"{r['path']}: size={r['file_size']} sha256={r['sha256']} "
                f"blocks={r['block_count']} block_size={r['block_size']} "
                f"free={r['free_blocks']} ({r['free_mib']} MiB) "
                f"shortfall={r['shortfall_bytes']} "
                f"slice@{s['offset_mib']}MiB zero={s['all_zero']} "
                f"bitmap_used={s['bitmap_used_blocks']} sha256={s['sha256']}"
            )
            if r.get("groups_detail"):
                g0 = r["groups_detail"][0]
                print(
                    f"  group0: used={g0.get('used_blocks_from_bitmap')} "
                    f"free_tail={g0.get('free_tail_blocks')} blocks "
                    f"from {g0.get('free_tail_start_mib')} MiB"
                )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
