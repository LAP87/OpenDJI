#!/usr/bin/env python3
"""gate_stats.py — summarise a `gate-scan.txt` receive-cycle log.

The daemon writes one line per sample:

    # t_ms c0 c1 c2 c3 c3hi dma
    76 4 263 52 33 1168 1931313960

This tool turns that into the numbers the receive-cycle finding needs: the envelope
period, the duty of the strong phase, whether all four chains move together, and
whether the DMA pointer stalled.  It also accepts the older three-column layout.

    ./tools/gate_stats.py gate-scan.txt
    ./tools/gate_stats.py gate-scan.txt --json
    ./tools/gate_stats.py --selftest
"""

from __future__ import annotations

import argparse
import json
import math
import statistics
import sys

CHAINS = ["c0", "c1", "c2", "c3"]


def parse(path):
    header = []
    rows = []
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            if line.startswith("#"):
                header = line.lstrip("#").split()
                continue
            try:
                rows.append([int(x) for x in line.split()])
            except ValueError:
                continue
    return header, rows


def columns(header, n):
    """Map column names to indices, tolerating the old header."""
    if len(header) >= 6 and header[0] == "t_ms":
        names = header[:n]
    else:
        names = (["t_ms", "rx_pwr_lo", "rx_pwr_hi", "dma_ptr"] + [f"x{i}" for i in range(n)])[:n]
    return {name: i for i, name in enumerate(names)}


def otsu_threshold(values):
    """Split positive values into low/high on log10, robust to outliers."""
    vals = [max(0, v) for v in values]
    if not vals:
        return 0.0
    logs = sorted(math.log10(v + 1.0) for v in vals)
    lo, hi = logs[0], logs[-1]
    if hi - lo < 1e-9:
        return vals[0]
    bins = 64
    hist = [0] * bins
    for x in logs:
        b = min(bins - 1, int((x - lo) / (hi - lo) * bins))
        hist[b] += 1
    total = len(logs)
    sum_all = sum(i * hist[i] for i in range(bins))
    wb = 0
    sum_b = 0
    best = -1.0
    best_t = lo
    for i in range(bins):
        wb += hist[i]
        if wb == 0:
            continue
        wf = total - wb
        if wf == 0:
            break
        sum_b += i * hist[i]
        mb = sum_b / wb
        mf = (sum_all - sum_b) / wf
        var = wb * wf * (mb - mf) ** 2
        if var > best:
            best = var
            best_t = lo + (i + 0.5) * (hi - lo) / bins
    return 10 ** best_t - 1.0


def rising_edges(times, high):
    return [times[i] for i in range(1, len(high)) if high[i] and not high[i - 1]]


def analyse(header, rows):
    if not rows:
        return {"error": "no samples"}
    ncol = min(len(r) for r in rows)
    cols = columns(header, ncol)
    times = [r[cols.get("t_ms", 0)] for r in rows]

    chain_cols = [cols[c] for c in CHAINS if c in cols and cols[c] < ncol]
    if not chain_cols:
        chain_cols = [i for i in range(1, min(4, ncol))]

    series = {CHAINS[i] if i < len(CHAINS) else f"x{i}":
              [r[ci] for r in rows] for i, ci in enumerate(chain_cols)}

    # Pick the chain with the widest dynamic range as the reference.
    def span(v):
        return (max(v) + 1) / (min(v) + 1)
    ref_name = max(series, key=lambda k: span(series[k]))
    ref = series[ref_name]

    thr = otsu_threshold(ref)
    # The first split often separates "dead" from "weak + strong".  Split the upper
    # class again when it is wide enough, so `duty` is the strong phase, not the
    # sum of weak and strong.
    above = [v for v in ref if v > thr]
    if len(above) >= 8 and max(above) > (min(above) + 1) * 4:
        thr_strong = otsu_threshold(above)
        if thr_strong > thr:
            thr = thr_strong
    high = [v > thr for v in ref]
    edges = rising_edges(times, high)
    periods = [b - a for a, b in zip(edges, edges[1:]) if b > a]
    med = statistics.median(periods) if periods else 0
    # Drop obvious outliers (missed triggers) from the range.
    core = [p for p in periods if med and 0.3 * med <= p <= 2.0 * med]

    lock_ok = 0
    for i in range(len(rows)):
        same = True
        for name, vals in series.items():
            t = otsu_threshold(vals)
            if (vals[i] > t) != high[i]:
                same = False
                break
        if same:
            lock_ok += 1

    dma = None
    if "dma" in cols and cols["dma"] < ncol:
        dma = [r[cols["dma"]] for r in rows]
    elif "dma_ptr" in cols and cols["dma_ptr"] < ncol:
        dma = [r[cols["dma_ptr"]] for r in rows]

    out = {
        "samples": len(rows),
        "span_ms": times[-1] - times[0],
        "reference_chain": ref_name,
        "threshold": round(thr, 2),
        "duty": round(sum(high) / len(high), 3),
        "period_median_ms": int(med),
        "period_min_ms": min(core) if core else None,
        "period_max_ms": max(core) if core else None,
        "cycles": len(edges),
        "lockstep": f"{lock_ok}/{len(rows)}",
        "chains": {},
    }
    for name, vals in series.items():
        out["chains"][name] = {
            "min": min(vals),
            "p50": int(statistics.median(vals)),
            "max": max(vals),
        }
    if dma is not None:
        out["dma_zeros"] = sum(1 for v in dma if v == 0)
        out["dma_min"] = min(dma)
        out["dma_max"] = max(dma)
    return out


def selftest():
    """A synthetic 500 ms cycle at 50 ms sampling must come back as ~500 ms."""
    rows = []
    for i in range(200):
        t = i * 50
        phase = (t % 500)
        # weak 0-200, strong 200-400, dead 400-500
        c1 = 6000 if 200 <= phase < 400 else (800 if phase < 200 else 30)
        rows.append([t, c1 // 4, c1, c1 // 8, c1 // 6, c1, 0x1000 + t])
    r = analyse(["t_ms", "c0", "c1", "c2", "c3", "c3hi", "dma"], rows)
    ok = abs(r["period_median_ms"] - 500) <= 60 and 0.3 <= r["duty"] <= 0.5
    print(json.dumps(r, indent=2))
    print("selftest:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


def main(argv=None):
    ap = argparse.ArgumentParser(description="summarise a gate-scan.txt log")
    ap.add_argument("path", nargs="?")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not a.path:
        ap.error("need a gate-scan.txt path (or --selftest)")
    header, rows = parse(a.path)
    r = analyse(header, rows)
    if a.json:
        print(json.dumps(r, indent=2))
        return 0
    if "error" in r:
        print(r["error"], file=sys.stderr)
        return 1
    print(f"samples: {r['samples']}  span: {r['span_ms']} ms  reference: {r['reference_chain']}")
    for name, c in r["chains"].items():
        print(f"  {name:4s} min {c['min']:>9}  p50 {c['p50']:>9}  max {c['max']:>9}")
    print(f"threshold: {r['threshold']}  duty: {r['duty']}")
    print(f"period: median {r['period_median_ms']} ms  "
          f"({r['period_min_ms']}..{r['period_max_ms']} ms, {r['cycles']} cycles)")
    print(f"lockstep: {r['lockstep']}   dma zeros: {r.get('dma_zeros', 'n/a')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
