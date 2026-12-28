#!/usr/bin/env python3
"""Build a fixed-receive-gain copy of the G2 Pigeon `rf_nvram.bin` for volatile bringup.

The Goggles 2 `/cali/sdr/nvram/rf_nvram.bin` calibration file (114,736 bytes,
`SDRH` header/footer, CRC-16) is loaded as the radio's `modem-rf_nvram`
staging partition at every LK bringup.  It contains 36 copies of the
45-row receive gain ladder (levels -80..+8 dB in 2 dB steps): 6 A copies
and 30 B copies, 184 bytes apart (45 little-endian u32 gain words plus a
4-byte trailer).  The X164 search/AGC still steps through its three states,
but when every ladder row holds the same stock gain word the RF gain stays
constant and the weak/overload steps collapse to one level.

This tool only rewrites the 180-byte row arrays and recomputes the file
CRC; it never touches the input file or `/cali`.  Pass the output to
`pigeon_bringup.py --rf-nvram` (or use `g2_analog_start.sh --rf-gain LEVEL`)
so it is staged as the volatile `modem-rf_nvram` partition.  A power cycle
or `pigeon_bringup.py --restore` returns the stock calibration.

Format/layout evidence: live G2 `/cali/sdr/nvram/rf_nvram.bin` plus the
external `gilboash/naco-goggles2-mod` G2 findings (2026-12-24/25).  This is
a clean-room implementation; no external code is copied.
"""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

RF_NVRAM_SIZE = 114736
RF_NVRAM_MAGIC = b"SDRH"
CRC_OFFSET = RF_NVRAM_SIZE - 18
CRC_START = 0x20
LADDER_ROWS = 45
LADDER_ROW_BYTES = 4
LADDER_BYTES = LADDER_ROWS * LADDER_ROW_BYTES
LADDER_STRIDE = 0xB8
LEVEL_MIN = -80
LEVEL_MAX = 8
LEVEL_STEP = 2

# (group, first ladder offset, number of consecutive ladders)
LADDER_GROUPS = (
    ("A", 0x378, 2),
    ("B", 0x4E8, 10),
    ("A", 0x3C7C, 2),
    ("B", 0x3DEC, 10),
    ("A", 0x7580, 2),
    ("B", 0x76F0, 10),
)
EXPECTED_LADDERS = {"A": 6, "B": 30}


def crc16(data: bytes) -> int:
    """Reflected CRC-16 (poly 0x8408, init 0x3692) used by rf_nvram.bin."""
    crc = 0x3692
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0x8408 if crc & 1 else crc >> 1
    return crc


def ladder_offsets() -> list[tuple[str, int]]:
    out: list[tuple[str, int]] = []
    for group, base, count in LADDER_GROUPS:
        for i in range(count):
            out.append((group, base + i * LADDER_STRIDE))
    return out


def validate(data: bytes) -> dict[str, int]:
    """Validate size, magics, CRC and ladder layout; return summary counters."""
    if len(data) != RF_NVRAM_SIZE:
        raise ValueError(f"rf_nvram size {len(data)} != expected {RF_NVRAM_SIZE}")
    if data[:4] != RF_NVRAM_MAGIC or data[-16:-12] != RF_NVRAM_MAGIC:
        raise ValueError("missing SDRH header/footer (not a Pigeon rf_nvram.bin?)")
    stored = struct.unpack_from("<H", data, CRC_OFFSET)[0]
    actual = crc16(data[CRC_START:CRC_OFFSET])
    if stored != actual:
        raise ValueError(f"checksum mismatch: stored 0x{stored:04x}, computed 0x{actual:04x}")
    counts = {"A": 0, "B": 0}
    for group, off in ladder_offsets():
        if off < CRC_START or off + LADDER_BYTES > CRC_OFFSET:
            raise ValueError(f"ladder offset 0x{off:x} out of range")
        words = struct.unpack_from(f"<{LADDER_ROWS}I", data, off)
        if any(w > 0xFFFF for w in words):
            raise ValueError(f"ladder at 0x{off:x} is not a 45-word gain ladder")
        counts[group] += 1
    if counts != EXPECTED_LADDERS:
        raise ValueError(f"ladder counts {counts} != expected {EXPECTED_LADDERS}")
    return {"stored_crc": stored, "actual_crc": actual, "ladders_a": counts["A"], "ladders_b": counts["B"]}


def _check_level(name: str, value: int) -> None:
    if value % LEVEL_STEP or not LEVEL_MIN <= value <= LEVEL_MAX:
        raise ValueError(f"{name} must be even and in {LEVEL_MIN}..{LEVEL_MAX} dB, got {value}")


def _row_index(level: int) -> int:
    return (level - LEVEL_MIN) // LEVEL_STEP


def fixed_gain(
    data: bytes,
    level: int,
    edge: int | None = None,
    edge_level: int | None = None,
) -> tuple[bytes, dict[str, object]]:
    """Flatten every receive gain ladder row to the stock level's gain word.

    With ``edge``/``edge_level`` set, rows at levels >= ``edge`` get the stock
    gain word of ``edge_level`` instead (e.g. -50 everywhere, -70 from -40 up).
    """
    validate(data)
    _check_level("level", level)
    if (edge is None) != (edge_level is None):
        raise ValueError("--edge and --edge-level must be given together")
    if edge is not None and edge_level is not None:
        _check_level("edge", edge)
        _check_level("edge_level", edge_level)

    out = bytearray(data)
    row = _row_index(level)
    edge_row = _row_index(edge) if edge is not None else None
    edge_row_word = _row_index(edge_level) if edge_level is not None else None
    chosen_base: dict[str, int] = {}
    chosen_edge: dict[str, int] = {}
    rewritten = 0
    for group, off in ladder_offsets():
        words = struct.unpack_from(f"<{LADDER_ROWS}I", data, off)
        low_word = words[row]
        chosen_base[group] = low_word
        if edge_row is not None and edge_row_word is not None:
            high_word = words[edge_row_word]
            chosen_edge[group] = high_word
            new_words = [low_word if i < edge_row else high_word for i in range(LADDER_ROWS)]
        else:
            new_words = [low_word] * LADDER_ROWS
        changed = new_words != list(words)
        if changed:
            struct.pack_into(f"<{LADDER_ROWS}I", out, off, *new_words)
            rewritten += 1
    crc = crc16(out[CRC_START:CRC_OFFSET])
    struct.pack_into("<H", out, CRC_OFFSET, crc)
    changed_bytes = sum(1 for a, b in zip(data, out) if a != b)
    return bytes(out), {
        "level": level,
        "edge": edge,
        "edge_level": edge_level,
        "row": row,
        "edge_row": edge_row,
        "ladders": len(ladder_offsets()),
        "rewritten_ladders": rewritten,
        "changed_bytes": changed_bytes,
        "crc": crc,
        "base_a": chosen_base.get("A", 0),
        "base_b": chosen_base.get("B", 0),
        "edge_a": chosen_edge.get("A", 0),
        "edge_b": chosen_edge.get("B", 0),
        "sha256": hashlib.sha256(out).hexdigest(),
    }


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("input", type=Path, help="stock rf_nvram.bin (read only)")
    ap.add_argument("output", type=Path, help="patched copy for pigeon_bringup.py --rf-nvram")
    ap.add_argument("--level", type=int, required=True, help="fixed receive gain in dB (even, -80..+8)")
    ap.add_argument("--edge", type=int, help="rows at this level and above use --edge-level instead")
    ap.add_argument("--edge-level", type=int, help="gain level for rows >= --edge")
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        data = args.input.read_bytes()
        patched, info = fixed_gain(data, args.level, args.edge, args.edge_level)
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    args.output.write_bytes(patched)
    print(
        f"rf_nvram: {len(data)} B, CRC 0x{info['crc']:04x}, "
        f"{info['ladders']} ladders (6 A + 30 B) x {LADDER_ROWS} rows"
    )
    split = ""
    if info["edge"] is not None:
        split = (
            f"; rows >= {info['edge']} dB -> {info['edge_level']} dB "
            f"(A=0x{info['edge_a']:x} B=0x{info['edge_b']:x})"
        )
    print(
        f"fixed gain: {info['level']} dB (row {info['row']}, gain words A=0x{info['base_a']:x} "
        f"B=0x{info['base_b']:x}){split}; {info['rewritten_ladders']} ladders rewritten, "
        f"{info['changed_bytes']} bytes changed"
    )
    print(f"wrote {args.output} sha256={info['sha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
