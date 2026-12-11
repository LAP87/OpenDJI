#!/usr/bin/env python3
"""Static helpers for the Sparrow2 AP (Cortex-M7) firmware image.

The AP image (`ap_bllk.bin`) is a flat Thumb-2 blob linked at 0x00000000, so
file offset == virtual address.  Subcommands:

  listing <start> <end>     Thumb-2 disassembly for an address range
  xref    <addr> [lo] [hi]  PC-relative refs to <addr>, plus literal-pool words
                            that hold <addr> (the usual way a Thumb function
                            reaches a string or a global)
  str     <substring>       find strings and their refs in one shot
  word    <value>           find 4-byte words equal to <value> (literal pools)

It is deliberately dumb: a linear sweep with 2-byte resync, no CFG recovery.
The firmware mixes code and literal pools, so a "smart" analysis silently drops
basic blocks; a sweep fails loudly (garbage mnemonics) instead.

Usage:
  python3 sdr/m7usb/disasm.py listing 0x1287c 0x129c0
  python3 sdr/m7usb/disasm.py xref 0x12a04
  python3 sdr/m7usb/disasm.py str trb
  python3 sdr/m7usb/disasm.py word 0x00012a04

Requires: python3-capstone.
"""
import struct
import sys

try:
    from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS
    from capstone.arm import ARM_OP_MEM, ARM_OP_IMM, ARM_REG_PC
except ImportError:  # pragma: no cover
    sys.exit("need python3-capstone")

AP_BIN = "/home/lenny/Projekt/opendji-archive/artifacts/sparrow2-plaintext/ap_bllk.bin"
BASE = 0x00000000


def load(path=AP_BIN):
    with open(path, "rb") as f:
        return f.read()


def md():
    d = Cs(CS_ARCH_ARM, CS_MODE_THUMB + CS_MODE_MCLASS)
    d.detail = True
    return d


def sweep(img, lo=0, hi=None):
    """Yield decoded Thumb instructions, resyncing by 2 bytes on bad data."""
    hi = len(img) if hi is None else hi
    d = md()
    off = lo
    while off < hi:
        ins = next(d.disasm(img[off:off + 4], BASE + off), None)
        if ins is None:
            off += 2
            continue
        yield ins
        off += ins.size


def listing(img, start, end):
    return ["%08x  %-10s %s %s" % (i.address, i.bytes.hex(), i.mnemonic, i.op_str)
            for i in sweep(img, start, end)]


def lit_target(ins):
    """Address a Thumb PC-relative literal load or ADR resolves to, else None."""
    if ins.mnemonic == "adr":
        for op in ins.operands:
            if op.type == ARM_OP_IMM:
                # capstone leaves Thumb ADR's immediate unscaled-by-PC.
                return ((ins.address + 4) & ~3) + op.imm
    for op in ins.operands:
        if op.type == ARM_OP_MEM and op.mem.base == ARM_REG_PC:
            return ((ins.address + 4) & ~3) + op.mem.disp
    return None


def xref(img, target, lo=0, hi=None, window=0):
    """(decoded_refs, literal_pool_words)."""
    refs = []
    for ins in sweep(img, lo, hi):
        t = lit_target(ins)
        if t is not None and abs(t - target) <= window:
            refs.append((ins.address, ins.mnemonic, ins.op_str, t))
    return refs


def word_refs(img, value):
    pat = struct.pack("<I", value & 0xffffffff)
    out, i = [], 0
    while True:
        i = img.find(pat, i)
        if i < 0:
            return out
        if i % 2 == 0:
            out.append(i)
        i += 1


def find_strings(img, needle):
    res, i = [], 0
    low = img.lower()
    n = needle.lower().encode()
    while True:
        i = low.find(n, i)
        if i < 0:
            return res
        end = img.find(b"\x00", i)
        res.append((i, img[i:end][:120].decode("latin1")))
        i += 1


def report(img, target, label=None):
    print("%s0x%08x" % (label + ": " if label else "", target))
    for a, m, o, t in xref(img, target):
        print("  code  %08x  %-8s %-24s -> 0x%x" % (a, m, o, t))
    for w in word_refs(img, target):
        print("  pool  %08x  .word 0x%08x" % (w, target))
        for a, m, o, t in xref(img, w, window=0):
            print("          loaded at %08x  %-8s %s" % (a, m, o))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 0
    cmd, img = argv[1], load()
    if cmd == "listing":
        print("\n".join(listing(img, int(argv[2], 0), int(argv[3], 0))))
    elif cmd == "xref":
        lo = int(argv[3], 0) if len(argv) > 3 else 0
        hi = int(argv[4], 0) if len(argv) > 4 else None
        report(img, int(argv[2], 0), "xref")
        if lo or hi:
            print("  -- range %#x..%#x --" % (lo, hi or len(img)))
    elif cmd == "str":
        for off, s in find_strings(img, argv[2]):
            report(img, off, "str")
            print("      %r" % s)
    elif cmd == "word":
        v = int(argv[2], 0)
        for w in word_refs(img, v):
            print("  pool  %08x  .word 0x%08x" % (w, v))
            for a, m, o, t in xref(img, w):
                print("          loaded at %08x  %-8s %s" % (a, m, o))
    else:
        print(__doc__)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv) or 0)
