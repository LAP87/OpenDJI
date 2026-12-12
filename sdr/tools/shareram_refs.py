#!/usr/bin/env python3
"""shareram_refs.py — which SHARERAM addresses do the plaintext Sparrow2 images use?

Offline, read-only.  Reads raw stage images (N3 0900 plaintext dumps) and reports the
32-bit constants in 0x73000000..0x733fffff that the *code* actually loads, by decoding
every Thumb-2 PC-relative literal load and reading the word it points at.  A plain byte
scan is also available for tables, but it produces many false positives (ASCII like
"G:s2", and values that straddle two instructions), so the default is the pool scan.

Usage:
    shareram_refs.py pool  <image> <base>
    shareram_refs.py bytes <image> <base>

    <base> is the load address: ap 0x0, l1c 0x71200000, cp 0x70200000, dsp 0x72000000.

Background and the conclusions drawn from this: findings/sdr/m7-dcache.md.
"""
import struct
import sys

WINDOW = (0x73000000, 0x73400000)


def ldr_targets(data, base):
    """Yield (insn_addr, literal_addr) for Thumb-2 PC-relative literal loads."""
    n = len(data)
    for off in range(0, n - 3, 2):
        a = base + off
        hw = struct.unpack_from('<H', data, off)[0]
        if (hw & 0xF800) == 0x4800:                      # LDR Rd,[pc,#imm8*4]
            yield a, ((a + 4) & ~3) + (hw & 0xff) * 4
            continue
        if hw == 0xF8DF and off + 4 <= n:                # LDR.W Rd,[pc,#imm12]
            hw2 = struct.unpack_from('<H', data, off + 2)[0]
            yield a, ((a + 4) & ~3) + (hw2 & 0xfff)


def pool(path, base):
    data = open(path, 'rb').read()
    seen = {}
    for insn, tgt in ldr_targets(data, base):
        off = tgt - base
        if not 0 <= off <= len(data) - 4:
            continue
        v = struct.unpack_from('<I', data, off)[0]
        if WINDOW[0] <= v < WINDOW[1]:
            seen.setdefault(v, []).append(insn)
    print(f"== {path}: {len(seen)} distinct SHARERAM constant(s) loaded by code")
    for v in sorted(seen):
        sites = seen[v]
        print(f"  0x{v:08x}  <- {len(sites)} site(s): " +
              " ".join(f"0x{i:08x}" for i in sites[:8]))


def bytescan(path, base):
    data = open(path, 'rb').read()
    hits = []
    for off in range(0, len(data) - 3, 4):
        v = struct.unpack_from('<I', data, off)[0]
        if not WINDOW[0] <= v < WINDOW[1] or v & 3:
            continue
        if all(0x20 <= c <= 0x7e for c in struct.pack('<I', v)):
            continue                                     # ASCII, not an address
        hits.append((base + off, v))
    print(f"== {path}: {len(hits)} byte-scan hit(s) (verify each against the disassembly)")
    for a, v in hits:
        print(f"   va 0x{a:08x}  ->  0x{v:08x}")


if __name__ == '__main__':
    if len(sys.argv) != 4 or sys.argv[1] not in ('pool', 'bytes'):
        print(__doc__)
        sys.exit(2)
    (pool if sys.argv[1] == 'pool' else bytescan)(sys.argv[2], int(sys.argv[3], 0))
