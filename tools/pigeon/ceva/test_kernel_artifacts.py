#!/usr/bin/env python3
"""Assemble and verify clean-room offline CEVA kernel artifacts (HOST only)."""
import json, os, subprocess, sys
from pathlib import Path
REFS = Path(os.environ.get("OPENDJI_REFS", str(Path(__file__).resolve().parents[3] / "references/repos")))
E420Z = Path(os.environ.get("CEVA_SDK", str(REFS / "E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm")))
ART = Path(__file__).resolve().parent / "artifacts"
OUT = Path(os.environ.get("CEVA_OUT", "ceva-out"))
OUT.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(E420Z))
import cevax
from cevax.sim import X, XErr

def assemble(name, layout="pack"):
    src = ART / f"{name}.s"
    out = ART / f"{name}.bin"
    subprocess.check_call([sys.executable, "-B", "cevasm.py", str(src), "-o", str(out), "--layout", layout], cwd=E420Z, stdout=subprocess.DEVNULL)
    return src, out

def main():
    res = {}
    # 1. sign of life
    src, out = assemble("sign_of_life", layout="pack")
    mem = {}
    x = X(mem, check=True).run(src.read_text().splitlines(), layout="pack")
    res["sign_of_life"] = {
        "source": str(src), "bin": str(out), "bin_bytes": out.stat().st_size,
        "packets": x.packets,
        "mem_64000": f"0x{mem.get(0x64000,0):08x}",
        "mem_64004": f"0x{mem.get(0x64004,0):08x}",
        "mem_64008": f"0x{mem.get(0x64008,0):08x}",
        "pass": mem.get(0x64000,0) == 0x5A17C0DE and mem.get(0x64004,0) == 1 and mem.get(0x64008,0) == 2,
    }
    # 2. MRC4 scalar combiner
    src, out = assemble("mrc4_scalar_combine", layout="line")
    # build deterministic test vectors: small int16 so products fit int16 with weights +-1/+-2
    weights = [0x00010002, 0xFFFF0001, 0x0002FFFE, 0xFFFD0003]  # (Q<<16)|I, signed 16 halves
    samples = []
    # deterministic values small: I in [-4..4], Q in [-4..4]
    import random
    rng = random.Random(1234)
    for s in range(32):
        for a in range(4):
            I = rng.randint(-4, 4) & 0xFFFF
            Q = rng.randint(-4, 4) & 0xFFFF
            samples.append((Q << 16) | I)
    mem = {0x63100 + 4*i: w for i, w in enumerate(weights)}
    for i, v in enumerate(samples):
        mem[0x63200 + 4*i] = v
    x = X(mem, check=True).run(src.read_text().splitlines(), layout="line")
    # Python reference using signed int16 halves, 16-bit wrapping output
    def halves(w):
        I = w & 0xFFFF; Q = (w >> 16) & 0xFFFF
        I = I - 0x10000 if I & 0x8000 else I
        Q = Q - 0x10000 if Q & 0x8000 else Q
        return I, Q
    W = [halves(w) for w in weights]
    ok = True; bad = []
    for s in range(32):
        re = im = 0
        for a in range(4):
            I, Q = halves(samples[s*4+a]); Iw, Qw = W[a]
            re += I*Iw + Q*Qw
            im += Q*Iw - I*Qw
        exp = ((im & 0xFFFF) << 16) | (re & 0xFFFF)
        got = mem.get(0x64000 + 4*s, 0)
        if got != exp:
            ok = False; bad.append((s, hex(got), hex(exp)))
    res["mrc4_scalar_combine"] = {
        "source": str(src), "bin": str(out), "bin_bytes": out.stat().st_size,
        "packets": x.packets,
        "samples": 32, "mismatches": len(bad), "first_bad": bad[:3],
        "pass": ok,
    }
    (OUT/"kernel_artifacts_result.json").write_text(json.dumps(res, indent=2)+"\n")
    print(json.dumps(res, indent=2))

if __name__ == "__main__":
    main()
