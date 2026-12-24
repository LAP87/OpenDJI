#!/usr/bin/env python3
"""Find Thumb-2 LDR-literal references to a value inside a raw firmware blob.

Given a raw image (no ELF), a load address and a target 32-bit value, scan the
literal pools for the value and walk backwards for the `ldr rX, [pc, #imm]`
instructions (T1: 01001 Rt imm8, and T2: 1111 1000 U101 1111 Rt imm12) that
point at it.  Used for the Sparrow2 dump-engine analysis; the firmware is
untrusted data and nothing here is executed.

Usage:
  find_literal_refs.py <blob> <load_addr> <value> [--width 4095]
"""
from __future__ import annotations

import struct
import sys


def ldr_targets(blob: bytes, base: int, pool_addr: int) -> list[tuple[int, int, str]]:
    """Return (insn_addr, rt, kind) for every ldr-literal that loads pool_addr."""
    hits = []
    lo = max(base, pool_addr - 4096)
    # T1 ldr: halfword aligned, 01001 Rt imm8
    a = lo
    while a < pool_addr:
        off = a - base
        if off + 2 <= len(blob):
            hw = struct.unpack_from("<H", blob, off)[0]
            if (hw & 0xF800) == 0x4800:
                rt = (hw >> 8) & 7
                imm = (hw & 0xFF) * 4
                pc = ((a + 4) & ~3)
                if pc + imm == pool_addr:
                    hits.append((a, rt, "T1"))
        a += 2
    # T2 ldr.w: 1111 1000 U101 1111 Rt imm12  (first halfword F8Dx/F85x)
    a = lo
    while a + 4 <= pool_addr:
        off = a - base
        if off + 4 <= len(blob):
            hw1, hw2 = struct.unpack_from("<HH", blob, off)
            if (hw1 & 0xFF7F) == 0xF85F:  # ldr.w Rt,[pc,#imm12]
                rt = (hw1 >> 12) & 0xF
                imm = hw2 & 0xFFF
                pc = ((a + 4) & ~3)
                if pc + imm == pool_addr:
                    hits.append((a, rt, "T2"))
        a += 2
    return hits


def main() -> int:
    blob_path = sys.argv[1]
    base = int(sys.argv[2], 0)
    value = int(sys.argv[3], 0)
    blob = open(blob_path, "rb").read()
    pat = struct.pack("<I", value)
    pools = []
    i = 0
    while True:
        i = blob.find(pat, i)
        if i < 0:
            break
        pools.append(base + i)
        i += 1
    print(f"{blob_path}: {len(blob)} B @ {base:#x}, {len(pools)} literal(s) of {value:#010x}")
    for pool in pools:
        refs = ldr_targets(blob, base, pool)
        if not refs:
            print(f"  pool {pool:#010x} (file {pool-base:#x}): no ldr-literal found")
        for insn, rt, kind in refs:
            print(f"  pool {pool:#010x} (file {pool-base:#x}) <- {insn:#010x} "
                  f"(file {insn-base:#x}) ldr r{rt} [{kind}]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
