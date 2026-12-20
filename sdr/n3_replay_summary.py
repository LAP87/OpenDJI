#!/usr/bin/env python3
"""Read n3_replay.sh logs after the timed run has finished on the N3."""
import argparse
import csv
import math
import statistics
import sys
from pathlib import Path


def read_trace(path):
    lines = Path(path).read_text().splitlines()
    legacy = "field,edge_us,ready_us,color,rows"
    header = legacy + ",interpolated,held,blank"
    detailed = header in lines
    start = lines.index(header if detailed else legacy) + 1
    rows = [tuple(map(int, row)) for row in csv.reader(lines[start:])]
    if len(rows) != 1799 or any(len(row) != (8 if detailed else 5) for row in rows):
        raise ValueError(f"{path}: expected 1799 complete NTSC records")
    ids, edges, ready, colors, heights, *repairs = zip(*rows)
    if detailed and any(min(row[4:]) < 0 or sum(row[4:]) != 240 for row in rows):
        raise ValueError(f"{path}: invalid NTSC row counts")
    if list(ids) != list(range(1, 1800)):
        raise ValueError(f"{path}: missing or duplicate field")
    for times in edges, ready:
        if any(a >= b for a, b in zip(times, times[1:])):
            raise ValueError(f"{path}: nonmonotonic trace")
    lag = sorted(r - e for r, e in zip(ready, edges))
    if lag[0] < 0:
        raise ValueError(f"{path}: ready before source edge")
    if any(c not in (0, 1) for c in colors):
        raise ValueError(f"{path}: invalid color flag")
    return rows, lag


def summarize(path, *, require_deadlines=False):
    rows, lag = read_trace(path)
    _, edges, ready, colors, heights, *repairs = zip(*rows)
    detailed = bool(repairs)
    if require_deadlines:
        # Only the deterministic 15.36 MS/s NTSC fixture has this edge pattern.
        if any(b - a not in (16683, 16684) for a, b in zip(edges, edges[1:])):
            raise ValueError(f"{path}: unexpected source cadence")
        if not detailed or min(heights) != 240 or any(c != 1 for c in colors):
            raise ValueError(f"{path}: need 240 original color rows per field")
        if lag[-1] > 16683:
            raise ValueError(f"{path}: {sum(t > 16683 for t in lag)} late fields")
    return [Path(path).stem, len(rows), round(1e6*(len(rows)-1)/(ready[-1]-ready[0]), 3),
            sum(t > 16683 for t in lag), statistics.median(lag),
            lag[math.ceil(0.95 * len(lag))-1], lag[-1],
            sum(c == 1 for c in colors), min(heights),
            *([sum(column) for column in repairs] if detailed else ["", "", ""])]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--require-deadlines", action="store_true",
                        help="fail on late, repaired or non-color NTSC fixture fields")
    parser.add_argument("logs", nargs="+")
    args = parser.parse_args()
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["run", "fields", "fields_per_s", "late", "median_us", "p95_us",
                  "max_us", "color_fields", "min_rows", "interpolated", "held", "blank"])
    for filename in args.logs:
        try:
            out.writerow(summarize(filename, require_deadlines=args.require_deadlines))
        except ValueError as exc:
            sys.exit(str(exc))
