"""Summarize host candidates and independent NTSC RAM deadline margins."""
import argparse
import csv
import math
import statistics
import sys
from pathlib import Path

from n3_replay_summary import read_trace

PERIOD_US = 16683


def margins(path):
    _, lag = read_trace(path)
    # A fixed delay per publication, with no carry-over to the next field.
    # This is an optimistic sensitivity check, not a scheduler simulation.
    return (path.stem, PERIOD_US - statistics.median(lag),
            PERIOD_US - lag[math.ceil(.99*len(lag))-1], PERIOD_US - lag[-1],
            *(sum(t + delay > PERIOD_US for t in lag) for delay in (0, 250, 500, 1000)))


def groups(path, keys, index, expected):
    result = {}
    with path.open() as f:
        for record in csv.DictReader(f):
            key = tuple(record[k] for k in keys)
            trial = int(record[index])
            group = result.setdefault(key, {})
            if trial in group:
                raise ValueError(f"{path}: duplicate {key} {trial}")
            group[trial] = record
    for key, group in result.items():
        if set(group) != set(expected):
            raise ValueError(f"{path}: incomplete {key}")
        yield key, list(group.values())


def reduce_metrics(rows, keys, reducer):
    for key in keys:
        values = [float(r[key]) for r in rows]
        if not all(math.isfinite(v) and v >= 0 for v in values):
            raise ValueError(f"invalid {key}")
        yield round(reducer(values), 6)


def quality(path):
    for key, rows in groups(path, ("std", "snr_db", "mode"), "field", range(2, 10)):
        yield (*key, *reduce_metrics(rows, ("psnr_db", "chroma_mae", "edge_mae", "uv_drift"),
                                    statistics.mean))


def fusion(path):
    for key, rows in groups(path, ("scenario", "lanes"), "trial", range(1, 6)):
        for r in rows:
            r["total_us"] = float(r["front_us"]) + float(r["decode_us"])
        yield (*key, *reduce_metrics(rows, ("front_us", "decode_us", "total_us", "psnr_db",
                                           "chroma_mae"), statistics.median))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("quality", "fusion", "margins"))
    parser.add_argument("files", nargs="+", type=Path)
    args = parser.parse_args()
    out = csv.writer(sys.stdout, lineterminator="\n")
    if args.mode == "margins":
        out.writerow("run median_margin_us p99_margin_us worst_margin_us late late250 late500 late1000".split())
        out.writerows(map(margins, args.files))
    else:
        if len(args.files) != 1:
            parser.error("supply one host CSV")
        if args.mode == "quality":
            out.writerow("std snr_db mode psnr_db chroma_mae edge_mae uv_drift".split())
            out.writerows(quality(args.files[0]))
        else:
            out.writerow("scenario lanes front_us decode_us total_us psnr_db chroma_mae".split())
            out.writerows(fusion(args.files[0]))
