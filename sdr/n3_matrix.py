"""Analyze complete local NTSC replay matrices. No hardware access."""
import argparse
import csv
import math
import statistics
import sys
from pathlib import Path

from n3_replay_summary import read_trace

BUILDS = ("scalar", "neon", "q24", "q28", "q34", "q38")
HEADER = ("signal", "build", "round", "fields_per_s", "late", "p50_us", "p95_us",
          "p99_us", "max_us", "max_gap_us", "irregular_edges", "color_fields", "repaired_rows",
          "reference_match", "deadline_pass")


def metrics(path, reference):
    rows, lag = read_trace(path)
    if len(rows[0]) != 8:
        raise ValueError(f"{path}: missing repair counts")
    # Keep every edge, field ID, color decision and repair count. Only the
    # completion timestamp may differ from scalar on the same input.
    signature = [r[:2] + r[3:] for r in rows]
    match = signature == reference
    edges = [r[1] for r in rows]
    ready = [r[2] for r in rows]
    colors = sum(r[3] for r in rows)
    repairs = sum(240 - r[4] for r in rows)
    late = sum(t > 16683 for t in lag)
    irregular = sum(b-a not in (16683, 16684) for a, b in zip(edges, edges[1:]))
    passed = match and not irregular and not late and colors == len(rows) and not repairs
    rate = round(1e6 * (len(rows)-1) / (ready[-1]-ready[0]), 3)
    return (rate, late, statistics.median(lag), lag[math.ceil(.95*len(lag))-1],
            lag[math.ceil(.99*len(lag))-1], lag[-1],
            max(b-a for a, b in zip(ready, ready[1:])), irregular, colors, repairs, match, passed)


def matrix(root):
    for signal in ("clean", "noisy"):
        scalar = root / f"{signal}-scalar-1.csv"
        reference = [r[:2] + r[3:] for r in read_trace(scalar)[0]]
        for build in BUILDS:
            for trial in range(1, 4):
                path = root / f"{signal}-{build}-{trial}.csv"
                yield (signal, build, trial, *metrics(path, reference))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paced", type=Path)
    parser.add_argument("--require-deadlines", action="store_true")
    args = parser.parse_args()
    try:
        results = list(matrix(args.paced))
    except (OSError, ValueError) as exc:
        sys.exit(str(exc))
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(HEADER)
    writer.writerows(results)
    if not all(row[-2] for row in results):
        sys.exit("field metadata differs from scalar")
    if args.require_deadlines and not all(row[-1] for row in results):
        sys.exit("at least one trace fails the clean NTSC deadline or quality criteria")
