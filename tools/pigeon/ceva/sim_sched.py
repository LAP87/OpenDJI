#!/usr/bin/env python3
"""Clean-room CEVA-XC4500 scheduler/simulator PoC for G2 X450/X451 rules.

Written from the published HaloOS DSP_CODING observations (EXTERNAL facts) and
OpenDJI findings; no vendor/reference SDK code copied.  It is deliberately a
small text-level model: scalar S/M0/LS0/SC/SQ subset plus vector-packet cost,
not a bit-accurate ISA simulator.
"""
from __future__ import annotations
import json, re, sys
from dataclasses import dataclass, field
from pathlib import Path

MASK32 = 0xFFFFFFFF
MASK40 = (1 << 40) - 1


def s32(v):
    v &= MASK32
    return v - (1 << 32) if v & 0x80000000 else v


def s40(v):
    v &= MASK40
    return v - (1 << 40) if v & (1 << 39) else v


def signed(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> (bits - 1) else v


# HaloOS DSP_CODING.md Rule 1 table (packets until readable; 1 = next packet)
HALO_DELAY = {
    "S.shift": 1, "S.mov": 1, "S.inc": 1, "S.and": 1, "S.or": 1, "M1.add": 1,
    "LS0.ld": 2, "S.extract": 2, "M0.mpy": 2, "M0.max": 2, "M0.min": 2,
    "M0.abs": 2, "M0.neg": 2, "M0.add": 2, "M0.sub": 2,  # ambiguous form: take 2 until measured
    "M0.mac": 3, "M0.cmp": 4,
}
# Additional explicit rules from HaloOS docs
A_TO_SC_DELAY = 4          # any a register read by SC.mov (also 2 more than producer)
A_TO_LSCI0_DELAY = 6       # SQ.mov aN,lci0 reads old 1..5 packets, new from 6
STORE_VALUE_ADVANCE = 1    # a store reads its value one packet late


@dataclass
class Instr:
    text: str
    name: str = field(init=False)
    mods: tuple = field(init=False)
    args: list = field(init=False)
    unit: str = field(init=False)
    reads: list = field(init=False)
    writes: list = field(init=False)
    pointer: str | None = field(init=False)
    bumps: bool = field(init=False)

    def __post_init__(self):
        t = self.text.strip()
        if "||" in t:
            raise ValueError("one operation per line for this model")
        head, _, rest = t.partition(" ")
        self.name = head.split("{")[0]
        self.mods = tuple(x for x in head[len(head.split("{")[0]):].strip("{}").split(",") if x)
        self.args = [a.strip() for a in rest.split(",")] if rest else []
        self.unit = self.name.split(".")[0]
        reg = lambda a: re.sub(r"[()+]", "", a.replace("#", ""))
        full = lambda a: a[:-1] if re.fullmatch(r"a\d+[lh]", a) else a
        reads, writes = [], []
        if self.name == "LS0.ld":
            reads, writes = [reg(self.args[0])], [self.args[1]]
        elif self.name == "LS0.st":
            reads = [self.args[0], reg(self.args[1])]
        elif self.name == "SQ.mov":
            reads, writes = [self.args[0]], ["lci0"]
        elif self.name not in ("SQ.nop", "SQ.call", "SQ.ret", "SQ.bkrep"):
            reads = [full(a) for a in self.args[:-1] if a and a[0] != "#"]
            writes = [self.args[-1]] if self.args else []
            if self.name == "M0.mac":
                reads.append(self.args[-1])
        self.reads, self.writes = reads, writes
        self.pointer = reg(self.args[0 if self.name == "LS0.ld" else 1]) if self.unit in ("LS0", "LS1") and len(self.args) > 1 else None
        self.bumps = self.unit == "LS0" and ")+" in self.text

    def delay(self, reg, naive=False):
        if naive:
            return 1
        if self.bumps and reg == self.pointer:
            return 1
        return HALO_DELAY.get(self.name, 1)

    def late(self, reg):
        if self.name == "LS0.st" and reg == self.args[0]:
            return STORE_VALUE_ADVANCE
        if self.name == "M0.mac" and reg == self.args[-1]:
            return 2
        return 0

    def all_writes(self):
        return self.writes + ([self.pointer] if self.bumps else [])


def schedule(lines, naive=False):
    """List instructions -> list of packets (lists of Instr) honoring HaloOS delays."""
    todo = [Instr(t) for t in lines if t.strip() and not t.strip().startswith("//")]
    placed = []  # (packet_time, instr)
    for ins in todo:
        t = 0
        for old_t, old in placed:
            for r in ins.reads:
                # SQ.mov aN,lci0 special early sequencer read: new value only at packet 6
                if ins.name == "SQ.mov" and r.startswith("a"):
                    if r in old.all_writes():
                        need = A_TO_LSCI0_DELAY
                        if naive: need = 1
                        t = max(t, old_t + need)
                        continue
                if r in old.all_writes():
                    need = old.delay(r, naive) - (0 if naive else ins.late(r))
                    if ins.name in ("M0.max", "M0.min", "M0.abs", "M0.neg") and not naive:
                        need = max(need, 2)
                    if r.startswith("a") and ins.name == "SC.mov":
                        need = max(need, A_TO_SC_DELAY if not naive else 1)
                    t = max(t, old_t + max(1, need))
            # two writes to same register / unit conflicts serialize
            if set(ins.all_writes()) & set(old.all_writes()) or ins.unit == old.unit and ins.name != "SQ.nop":
                t = max(t, old_t + 1)
        placed.append((t, ins))
    if not placed:
        return []
    packets = [[] for _ in range(max(t for t, _ in placed) + 1)]
    for t, ins in placed:
        packets[t].append(ins)
    return packets


class Sim:
    """Packet-level execution with delayed writeback and early-read capture."""

    def __init__(self):
        self.r = {f"r{i}": 0 for i in range(8)}
        self.g = {f"g{i}": 0 for i in range(8)}
        self.a = {f"a{i}": 0 for i in range(16)}
        self.pred = {f"pr{p}": False for p in range(4)}
        self.pred.update({f"prs{p}": False for p in range(4)})
        self.pred.update({f"prg{p}": False for p in range(4)})
        self.lci0 = 0
        self.retreg = None
        self.mem = {}
        self.pending = []      # (ready_time, reg, value, kind)
        self.early = []
        self.cycles = 0
        self.calls = []

    def read_reg(self, name, now):
        # register file returns latest committed value; pending not visible yet
        if name.startswith("r"):
            return self.r[name]
        if name.startswith("g"):
            return self.g[name]
        if name.startswith("a"):
            base = name[:2] if len(name) > 2 and name[2] in "lh" else name
            v = self.a.get(base, 0)
            if name.endswith("l"):
                return signed(v & 0xFFFF, 16)
            if name.endswith("h"):
                return signed((v >> 16) & 0xFFFF, 16)
            return v
        if name in self.pred:
            return self.pred[name]
        if name == "lci0":
            return self.lci0
        return 0

    def _set(self, name, value, kind="reg"):
        if name.startswith("r"):
            self.r[name] = value & MASK32
        elif name.startswith("g"):
            self.g[name] = value & MASK32
        elif name.startswith("a") and name[1:].isdigit():
            self.a[name] = s40(value)
        elif name in self.pred:
            self.pred[name] = bool(value)
        elif name == "lci0":
            self.lci0 = value & 0xFFFF

    def commit(self, now):
        keep = []
        for ready, name, val, kind in self.pending:
            if ready <= now:
                self._set(name, val, kind)
            else:
                keep.append((ready, name, val, kind))
        self.pending = keep

    def check_read(self, ins, name, now):
        # any pending older write to same reg that is not ready yet is an early read
        for ready, wname, val, kind in self.pending:
            if wname == name and ready > now:
                self.early.append((now, ins.text, name, ready - now))
                return

    def step_packet(self, packet, now):
        self.cycles += 1
        # two vector loads in one packet cost a second cycle (HaloOS)
        vloads = sum(1 for i in packet if i.name in ("LS0.vlddw", "LS1.vlddw"))
        if vloads >= 2:
            self.cycles += 1
        self.commit(now)
        writes = []
        for ins in packet:
            for r in ins.reads:
                self.check_read(ins, r, now)
            n = ins.name
            if n == "SQ.nop":
                continue
            if n == "S.mov":
                if len(ins.args) == 2:
                    src, dst = ins.args
                    if src.startswith("#"):
                        v = int(src[1:], 0)
                        if "u" in ins.mods:
                            # HaloOS quirk: small negative {u} is not sign-extended (-9 -> 0x7F7)
                            if v < 0:
                                v = v & 0x7FF
                        writes.append((dst, v))
                    else:
                        writes.append((dst, self.read_reg(src, now)))
                else:
                    # S.mov #imm,modg
                    writes = writes
            elif n == "S.inc":
                src, dst = ins.args
                writes.append((dst, self.read_reg(src, now) + 1))
            elif n in ("S.shift", "S.shiftw"):
                src, imm, dst = ins.args
                v = self.read_reg(src, now)
                sh = int(imm[1:], 0)
                if sh >= 0:
                    v = v << sh
                elif "lg" in ins.mods:
                    v = (v & MASK32) >> (-sh)
                else:
                    v = v >> (-sh)
                writes.append((dst, v))
            elif n == "S.extract":
                src, imm, dst = ins.args
                bits = int(imm[1:], 0)
                v = self.read_reg(src, now)
                v = signed(v & ((1 << bits) - 1), bits) if bits < 40 else v
                writes.append((dst, v))
            elif n in ("S.and", "S.or", "S.xor"):
                src, dst = ins.args
                v = self.read_reg(dst, now)
                x = self.read_reg(src, now)
                v = (v & x) if n == "S.and" else (v | x) if n == "S.or" else (v ^ x)
                writes.append((dst, v))
            elif n in ("M0.add", "M1.add"):
                a1, a2, d = ins.args
                x = int(a2[1:], 0) if a2.startswith("#") else self.read_reg(a2, now)
                v = self.read_reg(a1, now) + x
                if len(ins.args) == 3:
                    writes.append((d, v))
            elif n in ("M0.sub", "M1.sub"):
                a1, a2, d = ins.args
                x = int(a2[1:], 0) if a2.startswith("#") else self.read_reg(a2, now)
                writes.append((d, self.read_reg(a1, now) - x))
            elif n in ("M0.max", "M0.min"):
                a1, a2, d = ins.args
                x, y = self.read_reg(a1, now), self.read_reg(a2, now)
                writes.append((d, max(x, y) if n == "M0.max" else min(x, y)))
            elif n == "M0.cmp":
                a1, a2, p = ins.args
                x = self.read_reg(a1, now)
                y = int(a2[1:], 0) if a2.startswith("#") else self.read_reg(a2, now)
                if isinstance(y, int) and str(a2).startswith("#") and 0x40 <= y <= 0x7F:
                    y = signed(y, 7)   # signed 7-bit short compare
                writes.append((p, x == y if "eq" in ins.mods else x != y))
            elif n == "M0.mac":
                a1, a2, d = ins.args
                writes.append((d, self.read_reg(d, now) + self.read_reg(a1, now) * self.read_reg(a2, now)))
            elif n == "M0.mpy":
                a1, a2, d = ins.args
                writes.append((d, self.read_reg(a1, now) * self.read_reg(a2, now)))
            elif n == "LS0.ld":
                addr = self.read_reg(ins.args[0].lstrip("(").rstrip(")+").replace("+", ""), now)
                v = self.mem.get(addr, 0)
                writes.append((ins.args[1], v))
                if ins.bumps:
                    writes.append((ins.pointer, (self.read_reg(ins.pointer, now) + 4) & MASK32))
            elif n == "LS0.st":
                val = self.read_reg(ins.args[0], now)
                addr = self.read_reg(ins.args[1].lstrip("(").rstrip(")+").replace("+", ""), now)
                self.mem[addr] = val & MASK32
                if ins.bumps:
                    writes.append((ins.pointer, (self.read_reg(ins.pointer, now) + 4) & MASK32))
            elif n == "SQ.mov":
                src = ins.args[0]
                writes.append(("lci0", self.read_reg(src, now) & 0xFFFF))
            elif n == "SQ.call":
                # return address not available in the same/first packet; model writes next packet
                self.retreg = ("ret", now + 1)
                self.calls.append(ins.args[0])
            elif n == "SC.mov":
                src, dst = ins.args
                v = self.read_reg(src, now)
                if isinstance(v, int):
                    if dst.startswith("a"):
                        writes.append((dst, v))
                    else:
                        writes.append((dst, v & MASK32))
            elif n == "SC.adds":
                src, imm, dst = ins.args
                writes.append((dst, self.read_reg(src, now) + int(imm[1:], 0)))
            elif n == "SC.cmpzs":
                src, p = ins.args
                writes.append((p, (self.read_reg(src, now) & MASK32) == 0))
            elif n in ("M0.mpy{2b}"):
                a1, a2, d = ins.args
                x, y = self.read_reg(a1, now) & MASK32, self.read_reg(a2, now) & MASK32
                writes.append((d, ((x & 0xFF) * (y & 0xFF)) | ((((x >> 16) & 0xFF) * ((y >> 16) & 0xFF)) << 16)))
            # vector ops modeled only as unit occupancy for packet cost
        for dst, v in writes:
            if dst.startswith("p") and dst[2:].isdigit():
                self.pending.append((now + 4, dst, v, "reg"))  # compare condition usable 4 packets later
            elif dst.startswith("a") and ins.name == "SQ.mov":
                self.pending.append((now + 1, dst, v, "reg"))
            else:
                delay = HALO_DELAY.get(ins.name, 1)
                if ins.name == "LS0.st":
                    # store reads value late, writeback immediate
                    delay = 0
                elif dst.startswith("p"):
                    delay = 4
                elif dst == "lci0":
                    delay = 1
                self.pending.append((now + delay, dst, v, "reg"))
        self.commit(now + 1)

    def run(self, packets):
        for now, pkt in enumerate(packets):
            self.step_packet(pkt, now)
        self.commit(len(packets) + 100)
        return self


def static_checks(lines):
    """HaloOS documented static traps."""
    findings = []
    for ln, t in enumerate(lines, 1):
        s = t.strip()
        if not s or s.startswith("//"):
            continue
        # signed 7-bit short compare range
        m = re.search(r"\b(?:M0|M1|SC)\.cmp[^#]*#(0x[0-9a-fA-F]+|\d+)", s)
        if m and any(k in s for k in ("M0.cmp", "SC.cmps")):
            v = int(m.group(1), 0)
            if 0x40 <= v <= 0x7F:
                findings.append({"line": ln, "kind": "short_compare_negative", "text": s,
                                 "detail": f"#{v:#x} is read as {signed(v, 7)} by 7-bit signed compare"})
        # 6-bit signed load pointer step
        m = re.search(r"\bLS[01]\.(?:ld|st)\w*[^#]*#(-?(?:0x[0-9a-fA-F]+|\d+))", s)
        if m:
            v = int(m.group(1), 0)
            if not -32 <= v <= 31:
                findings.append({"line": ln, "kind": "load_step_out_of_range", "text": s,
                                 "detail": f"step {v} outside signed 6-bit range -32..31"})
    # DMA wait without limit: a CPM input poll followed by a backward branch
    # without a visible bounded counter/limit in the poll window.
    labels = {}
    for i, t in enumerate(lines):
        m = re.match(r"^\s*([A-Za-z_.][\w.]*):\s*$", t)
        if m:
            labels[m.group(1)] = i
    for i, t in enumerate(lines):
        if "SC.in" in t and "cpm" in t:
            window_lines = lines[i:i + 12]
            for j, w in enumerate(window_lines):
                m = re.search(r"\bSQ\.br\S*\s+(?:\w+\s+)?(\w+)", w)
                if m and m.group(1) in labels and labels[m.group(1)] <= i:
                    window = " ".join(window_lines)
                    if not re.search(r"\b(?:SC\.(?:dec|subs)|[Ll]imit|counter)\b", window):
                        findings.append({"line": i + 1, "kind": "dma_wait_no_limit", "text": t,
                                         "detail": "CPM DMA poll branch has no visible bounded counter/limit in next 12 lines"})
                        break
    return findings


SELFTESTS = [
    ("neg_u_quirk", ["S.mov{u} #-9,a1", "S.mov #-9,a2"], lambda sim: sim.a["a1"] == 0x7F7 and sim.a["a2"] == -9),
    ("delayed_add", ["S.mov #1,a1", "M0.add a1,#2,a2", "S.mov a2,a3"], None),
    ("short_compare_signed", ["M0.cmp{eq} a1,#0x40,pr0"], None),
    ("lci0_late_read", ["S.mov #3,a1", "SQ.mov a1,lci0"], None),
    ("extract_sign", ["S.mov #0x8000,a1", "S.extract a1,#0x10,a2"], lambda sim: sim.a["a2"] == -32768),
    ("max40_vs_signext", ["S.mov #0xFFFFFFFF,a1", "S.mov #1,a2", "M0.max a1,a2,a3", "S.extract a1,#0x20,a4", "M0.max a4,a2,a5"], None),
]

def selftest():
    out = {}
    # 1 negative unsigned quirk
    pk = schedule(["S.mov{u} #-9,a1", "S.mov #-9,a2"])
    sim = Sim().run(pk)
    out["neg_u_quirk"] = {"pass": sim.a["a1"] == 0x7F7 and sim.a["a2"] == -9,
                          "a1": sim.a["a1"], "a2": sim.a["a2"]}
    if "a1" in sim.a and sim.a["a1"] == 0x7F7:
        out["neg_u_quirk"]["a1_hex"] = hex(sim.a["a1"])
    # 2 early read: naive schedule yields old value and early-read warning
    src = ["S.mov #1,a1", "M0.add a1,#2,a2", "S.mov a2,a3"]
    naive = schedule(src, naive=True)
    sim_n = Sim().run(naive)
    correct = schedule(src)
    sim_c = Sim().run(correct)
    out["delayed_add"] = {
        "pass": sim_c.a["a3"] == 3 and len(sim_c.early) == 0 and len(sim_n.early) > 0,
        "naive_packets": len(naive), "correct_packets": len(correct),
        "naive_early_reads": len(sim_n.early), "correct_value_a3": sim_c.a["a3"],
        "naive_a3": sim_n.a["a3"],
    }
    # 3 short compare signed 7-bit: 0x40 is -64, not +64
    pk = schedule(["S.mov #-64,a1", "M0.cmp{eq} a1,#0x40,pr0"])
    sim = Sim().run(pk)
    out["short_compare_signed"] = {"pass": sim.pred["pr0"] is True, "pr0": sim.pred["pr0"]}
    # static trap detector
    out["static_short_trap"] = {"pass": any(x["kind"] == "short_compare_negative" for x in static_checks(["M0.cmp{eq} a1,#0x40,pr0"]))}
    # 4 SQ.mov aN,lci0 needs 6 packets
    pk = schedule(["S.mov #3,a1", "SQ.mov a1,lci0"])
    t_a = pk.index(next(p for p in pk if p and p[0].name == "S.mov"))
    t_m = pk.index(next(p for p in pk if p and p[0].name == "SQ.mov"))
    sim = Sim().run(pk)
    out["lci0_late_read"] = {"pass": (t_m - t_a) >= 6 and sim.lci0 == 3, "distance": t_m - t_a, "lci0": sim.lci0}
    # 5 extract sign extension
    pk = schedule(["S.mov #0x8000,a1", "S.extract a1,#0x10,a2"])
    sim = Sim().run(pk)
    out["extract_sign"] = {"pass": sim.a["a2"] == -32768, "a2": sim.a["a2"]}
    # 6 max/min compare all 40 bits; unsigned 32-bit positive needs extract sign
    pk = schedule(["S.mov #0xFFFFFFFF,a1", "S.mov #1,a2", "S.extract a1,#0x20,a4"])
    # simulate separately: compare unsigned value vs sign-extended
    s1 = Sim().run(schedule(["S.mov #0xFFFFFFFF,a1", "S.mov #1,a2", "M0.max a1,a2,a3"]))
    s2 = Sim().run(schedule(["S.mov #0xFFFFFFFF,a1", "S.mov #1,a2", "S.extract a1,#0x20,a4", "M0.max a4,a2,a5"]))
    out["max40_vs_signext"] = {"pass": s1.a["a3"] == 0xFFFFFFFF and s2.a["a5"] == 1,
                               "raw_max": s1.a["a3"], "signext_max": s2.a["a5"]}
    # 7 two vector loads in one packet cost 2 cycles
    pk = [[Instr("LS0.vlddw{8dw} (r0)+,vi0[0]"), Instr("LS1.vlddw{8dw} (r1)+,vi1[0]")]]
    sim = Sim(); sim.run(pk)
    out["two_vector_loads_cost"] = {"pass": sim.cycles == 2, "cycles": sim.cycles}
    # 8 loop tail / DMA static checks
    out["dma_wait_no_limit"] = {"pass": any(x["kind"] == "dma_wait_no_limit" for x in static_checks(
        ["wait:", "SC.in{dw,cpm} (r1),g1", "SC.tsts{bit} g1,#0x1D,prs0", "SQ.br{nt} wait,?prs0"]))}
    # 9 call retreg write not available in first packet (model records pending return)
    sim = Sim()
    sim.step_packet([Instr("SQ.call 0x100")], 0)
    out["call_retreg_delay"] = {"pass": sim.retreg == ("ret", 1), "retreg": str(sim.retreg)}
    return out

if __name__ == "__main__":
    res = selftest()
    print(json.dumps(res, indent=2, sort_keys=True))
    if not all(v.get("pass") for v in res.values()):
        sys.exit(1)
