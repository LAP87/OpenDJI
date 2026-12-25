#!/usr/bin/env python3
"""n3_ap_mpu_audit.py - offline static audit of the N3 1000/1300 AP MPU table.

The Cortex-M7 AP hook maps its D-cache window in MPU R13 and turns CCR.DC on.
m7c_on() refuses if any other enabled region is cacheable, but that runtime
interlock is only a safety net: the target policy in m7_cache.h is based on a
static audit of the stock AP MPU table.

Evidence (STATIC, no device access in this script):

* N3 1000 (build 32056) and N3 1300 (build 38448) live LK dumps contain the
  same 316,716-byte AP plaintext (md5 7496ace034dd2190b26c8501306b7697).  The
  12-entry stock AP MPU table sits at VA 0x37570, i.e. file offset 0x37170
  with the AP load base 0x400.
* The N3 0900 plaintext AP image has the byte-identical 192-byte table at
  VA 0x46f00 (file offset 0x46b00), verified from the local archive image.
* The table-init loop at AP VA 0x28508 (file offset 0x28108) walks 16-byte
  entries {u8 region, pad[3], u32 base, u32 size_bits, u32 rasr_attrs} and
  writes RBAR = (base & ~31) | 0x10 | region and RASR = size_bits | rasr_attrs.
  It only enables MPU_CTRL at the end; the AP image contains no D-cache
  maintenance register literal.  Its single 0xe000ed14 literal is used as the
  base for the MPU RNR/RBAR/RASR registers (+0x84/+0x88/+0x8c), not as a CCR
  write.

The checked-in table below is the audit fixture.  It is deliberately small
text constants rather than a checked-in firmware binary.  Optional --*-ap
arguments verify the same bytes against a locally available plaintext image.

Run with --selftest (what build.sh/CI run) to check the checked-in fixture.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import struct
import sys

ENTRY_COUNT = 12
ENTRY_SIZE = 16
AP_LOAD_BASE = 0x400
N3_1000_1300_MPU_VA = 0x37570
N3_1000_1300_MPU_FILE_OFF = N3_1000_1300_MPU_VA - AP_LOAD_BASE  # 0x37170
N3_0900_MPU_VA = 0x46F00
N3_0900_MPU_FILE_OFF = N3_0900_MPU_VA - AP_LOAD_BASE  # 0x46b00

QUIET_BASE = 0x73340000
QUIET_LEN = 0x00080000
HOOK_R12_BASE = 0x73000000
HOOK_R12_LEN = 0x00400000
HOOK_R12_RASR = 0x1308002B

# (region, base, size_bits, rasr_attrs), exact little-endian words from the
# 192-byte stock table.  rasr = size_bits | rasr_attrs is what the init loop
# writes to MPU_RASR.
N3_1000_1300_TABLE = (
    (0, 0x00000000, 0x00000026, 0x06080001),  # 1 MiB, Normal non-cacheable, RO, XN=0
    (1, 0x20000000, 0x00000026, 0x13080001),  # 1 MiB, Normal non-cacheable, RW XN
    (2, 0x40000000, 0x00000038, 0x13010001),  # 512 MiB, Device shareable, RW XN
    (3, 0x52000000, 0x00000020, 0x13010001),  # 128 KiB, Device shareable, RW XN
    (4, 0x61000000, 0x00000028, 0x13080001),  # 2 MiB, Normal non-cacheable, RW XN
    (5, 0x70200000, 0x00000026, 0x13080001),  # 1 MiB, Normal non-cacheable, RW XN
    (6, 0x71200000, 0x00000026, 0x13080001),  # 1 MiB, Normal non-cacheable, RW XN
    (7, 0x72000000, 0x00000024, 0x13080001),  # 512 KiB, Normal non-cacheable, RW XN
    (8, 0x733EC000, 0x0000001A, 0x13080001),  # 16 KiB, Normal non-cacheable, RW XN
    (9, 0xE0000000, 0x00000026, 0x13000001),  # 1 MiB, Strongly ordered, RW XN
    (10, 0x73000000, 0x00000024, 0x13080001),  # 512 KiB, Normal non-cacheable, RW XN
    (11, 0x733C0000, 0x00000024, 0x13080001),  # 512 KiB, Normal non-cacheable, RW XN
)

# N3 0900's table at VA 0x46f00 (file 0x46b00), recorded separately so the
# selftest actually checks byte-identical equality with the N3 1000/1300 table.
N3_0900_TABLE = (
    (0, 0x00000000, 0x00000026, 0x06080001),
    (1, 0x20000000, 0x00000026, 0x13080001),
    (2, 0x40000000, 0x00000038, 0x13010001),
    (3, 0x52000000, 0x00000020, 0x13010001),
    (4, 0x61000000, 0x00000028, 0x13080001),
    (5, 0x70200000, 0x00000026, 0x13080001),
    (6, 0x71200000, 0x00000026, 0x13080001),
    (7, 0x72000000, 0x00000024, 0x13080001),
    (8, 0x733EC000, 0x0000001A, 0x13080001),
    (9, 0xE0000000, 0x00000026, 0x13000001),
    (10, 0x73000000, 0x00000024, 0x13080001),
    (11, 0x733C0000, 0x00000024, 0x13080001),
)

# Cache maintenance register addresses (ARMv7-M) that would indicate stock AP
# cache maintenance.  The AP plaintext contains none of these literals.
CACHE_MAINT_REGS = {
    0xE000EF50: "ICIALLU",
    0xE000EF58: "ICIMVAU",
    0xE000EF5C: "DCIMVAC",
    0xE000EF60: "DCISW",
    0xE000EF64: "DCCMVAU",
    0xE000EF68: "DCCMVAC",
    0xE000EF6C: "DCCSW",
    0xE000EF70: "DCCIMVAC",
    0xE000EF74: "DCCISW",
}

RASR_XN = 1 << 28
RASR_AP_RW = 3 << 24
RASR_TEX_WBWA = 1 << 19
RASR_C = 1 << 17
RASR_B = 1 << 16
RASR_EN = 1 << 0


@dataclass(frozen=True)
class MpuRegion:
    rnr: int
    base: int
    size_bits: int
    rasr_attrs: int
    rasr: int
    size_bytes: int
    xn: int
    ap: int
    tex: int
    s: int
    c: int
    b: int
    srd: int
    enabled: bool
    cacheable: bool
    memory_type: str


def pack_entry(entry: tuple[int, int, int, int]) -> bytes:
    rnr, base, size_bits, rasr_attrs = entry
    return struct.pack("<B3xIII", rnr, base, size_bits, rasr_attrs)


def pack_table(entries) -> bytes:
    return b"".join(pack_entry(e) for e in entries)


def rasr_cacheable(rasr: int) -> bool:
    """Same predicate as m7c_rasr_cacheable(): Normal + C=1, TEX 0/1."""
    tex = (rasr >> 19) & 7
    c = (rasr >> 17) & 1
    return bool(c and tex in (0, 1))


def decode_entry(raw: bytes) -> MpuRegion:
    if len(raw) != ENTRY_SIZE:
        raise ValueError(f"MPU entry must be {ENTRY_SIZE} bytes, got {len(raw)}")
    rnr, base, size_bits, rasr_attrs = struct.unpack("<B3xIII", raw)
    if size_bits & ~0x3E:
        raise ValueError(f"entry R{rnr}: size_bits 0x{size_bits:08x} has reserved bits")
    rasr = size_bits | rasr_attrs
    size_field = (rasr >> 1) & 0x1F
    size_bytes = 1 << (size_field + 1)
    tex = (rasr >> 19) & 7
    c = (rasr >> 17) & 1
    b = (rasr >> 16) & 1
    if tex == 0 and c == 0 and b == 0:
        memory_type = "strongly-ordered"
    elif tex == 0 and c == 0 and b == 1:
        memory_type = "device"
    elif tex == 1 and c == 0 and b == 0:
        memory_type = "normal-nc"
    else:
        memory_type = "other"
    return MpuRegion(
        rnr=rnr,
        base=base,
        size_bits=size_bits,
        rasr_attrs=rasr_attrs,
        rasr=rasr,
        size_bytes=size_bytes,
        xn=(rasr >> 28) & 1,
        ap=(rasr >> 24) & 7,
        tex=tex,
        s=(rasr >> 18) & 1,
        c=c,
        b=b,
        srd=(rasr >> 8) & 0xFF,
        enabled=bool(rasr & RASR_EN),
        cacheable=rasr_cacheable(rasr),
        memory_type=memory_type,
    )


def decode_table(entries) -> list[MpuRegion]:
    return [decode_entry(pack_entry(e)) for e in entries]


def plan_window(base: int, length: int):
    """Python mirror of m7c_plan(); returns (rbase, rlen, srd) or None."""
    if length < 32 or (length & 31) or (base & 31) or base + length < base:
        return None
    rlen = 32
    while rlen <= 0x80000000:
        sub = rlen >> 3
        rbase = base & ~(rlen - 1)
        if (sub >= 32 and (base & (sub - 1)) == 0
                and (length & (sub - 1)) == 0
                and base + length <= rbase + rlen):
            srd = 0
            for i in range(8):
                start = rbase + i * sub
                if start < base or start + sub > base + length:
                    srd |= 1 << i
            return rbase, rlen, srd
        if rlen == 0x80000000:
            break
        rlen <<= 1
    return None


def rasr_wb(rlen: int, srd: int) -> int:
    size = rlen.bit_length() - 2
    return (RASR_XN | RASR_AP_RW | RASR_TEX_WBWA | RASR_C | RASR_B
            | ((srd & 0xFF) << 8) | ((size & 0x1F) << 1) | RASR_EN)


def overlaps(base: int, size: int, other_base: int, other_size: int) -> bool:
    return base < other_base + other_size and other_base < base + size


def audit_fixture(entries=N3_1000_1300_TABLE,
                  n3_0900_entries=N3_0900_TABLE):
    """Return (errors, decoded).  Pure function over the checked-in fixture."""
    errors: list[str] = []
    if len(entries) != ENTRY_COUNT:
        errors.append(f"expected {ENTRY_COUNT} entries, got {len(entries)}")
        return errors, []

    if pack_table(entries) != pack_table(n3_0900_entries):
        errors.append("N3 1000/1300 table is not byte-identical to the N3 0900 table")
    if len(pack_table(entries)) != ENTRY_COUNT * ENTRY_SIZE:
        errors.append("packed table has wrong size")

    try:
        decoded = decode_table(entries)
    except ValueError as exc:
        return [str(exc)], []

    if [r.rnr for r in decoded] != list(range(ENTRY_COUNT)):
        errors.append("region numbers are not exactly R0..R11 in order")
    if any(r.rnr in (12, 13) for r in decoded):
        errors.append("stock table uses R12 or R13; R13 must be free")

    type_counts = {"normal-nc": 0, "device": 0, "strongly-ordered": 0}
    for r in decoded:
        if not r.enabled:
            errors.append(f"R{r.rnr} is disabled")
        if r.cacheable:
            errors.append(f"R{r.rnr} is Normal-cacheable (RASR 0x{r.rasr:08x})")
        if r.srd != 0:
            errors.append(f"R{r.rnr} has non-zero SRD 0x{r.srd:02x}")
        if r.memory_type not in type_counts:
            errors.append(f"R{r.rnr} has unexpected memory type {r.memory_type}")
        else:
            type_counts[r.memory_type] += 1
        # R11 is deliberately recorded as base 0x733c0000 with a 512 KiB size
        # field (not naturally aligned); it is non-cacheable and cannot make
        # the window cacheable, so the audit only checks the overlap below.
        if overlaps(r.base, r.size_bytes, QUIET_BASE, QUIET_LEN):
            errors.append(f"R{r.rnr} overlaps the quiet window")

    # The runtime hook maps R12 non-cacheably over the whole 4 MiB aperture.
    if rasr_cacheable(HOOK_R12_RASR):
        errors.append("hook R12 mapping is cacheable")
    if not overlaps(HOOK_R12_BASE, HOOK_R12_LEN, QUIET_BASE, QUIET_LEN):
        errors.append("hook R12 mapping does not cover the quiet window")

    # The quiet window plan must be exact and match m7_cache.h.
    plan = plan_window(QUIET_BASE, QUIET_LEN)
    if plan is None:
        errors.append("quiet window cannot be planned as one MPU region")
    else:
        rbase, rlen, srd = plan
        if (rbase, rlen, srd) != (0x73300000, 0x00100000, 0xC3):
            errors.append(
                f"quiet plan = 0x{rbase:08x}/0x{rlen:x}/0x{srd:02x}, "
                "expected 0x73300000/0x100000/0xc3")
        if rasr_wb(rlen, srd) != 0x130BC327:
            errors.append(f"quiet RASR = 0x{rasr_wb(rlen, srd):08x}, expected 0x130bc327")

    # The audit summary recorded in findings/sdr/m7-dcache.md.
    expected_types = {"normal-nc": 9, "device": 2, "strongly-ordered": 1}
    if type_counts != expected_types:
        errors.append(f"memory-type counts {type_counts} != {expected_types}")

    return errors, decoded


def audit_ap_image(data: bytes, table_off: int, label: str) -> list[str]:
    """Verify the exact table bytes and absence of cache-maintenance literals."""
    errors: list[str] = []
    expected = pack_table(N3_1000_1300_TABLE)
    got = data[table_off:table_off + len(expected)]
    if got != expected:
        errors.append(
            f"{label}: table bytes at file offset 0x{table_off:x} do not match "
            f"the checked-in fixture ({len(got)} bytes read)")
    for addr, name in CACHE_MAINT_REGS.items():
        if addr.to_bytes(4, "little") in data:
            errors.append(
                f"{label}: found cache-maintenance register literal 0x{addr:08x} ({name})")
    return errors


def print_summary(decoded: list[MpuRegion]) -> None:
    for r in decoded:
        print(f"  R{r.rnr:<2d} base=0x{r.base:08x} size=0x{r.size_bytes:x} "
              f"RASR=0x{r.rasr:08x} {r.memory_type:15s} "
              f"XN={r.xn} AP={r.ap} TEX={r.tex} C={r.c} B={r.b} "
              f"cacheable={int(r.cacheable)}")
    print("  R12 hook map: 0x73000000..0x733fffff RASR=0x1308002b non-cacheable")
    print("  R13 free; quiet plan 0x73300000/1 MiB SRD=0xc3 RASR=0x130bc327")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--selftest", action="store_true",
                    help="check the checked-in N3 AP MPU fixture")
    ap.add_argument("--n3-1000-ap", metavar="PATH",
                    help="optional local N3 1000 AP plaintext to check at 0x37170")
    ap.add_argument("--n3-1300-ap", metavar="PATH",
                    help="optional local N3 1300 AP plaintext to check at 0x37170")
    ap.add_argument("--n3-0900-ap", metavar="PATH",
                    help="optional local N3 0900 AP plaintext to check at 0x46b00")
    args = ap.parse_args(argv)

    errors, decoded = audit_fixture()
    for label, path, off in (
        ("n3-1000", args.n3_1000_ap, N3_1000_1300_MPU_FILE_OFF),
        ("n3-1300", args.n3_1300_ap, N3_1000_1300_MPU_FILE_OFF),
        ("n3-0900", args.n3_0900_ap, N3_0900_MPU_FILE_OFF),
    ):
        if not path:
            continue
        try:
            data = Path(path).read_bytes()
        except OSError as exc:
            errors.append(f"{label}: cannot read {path}: {exc}")
            continue
        errors.extend(audit_ap_image(data, off, label))

    if errors:
        for err in errors:
            print(f"  FAIL: {err}", file=sys.stderr)
        print(f"n3_ap_mpu_audit: {len(errors)} FAILURE(S)", file=sys.stderr)
        return 1

    if args.selftest or not (args.n3_1000_ap or args.n3_1300_ap or args.n3_0900_ap):
        print("N3 1000/1300 AP MPU fixture (STATIC, 12 entries, all non-cacheable):")
        print_summary(decoded)
        print("  N3 0900 table byte-identical; R0..R11 enabled; R13 free")
    print("n3_ap_mpu_audit: ALL PASS (offline static fixture"
          + (", local AP images matched" if (args.n3_1000_ap or args.n3_1300_ap or args.n3_0900_ap) else "")
          + ")")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
