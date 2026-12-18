"""Summarize on-device status snapshots. Never infer unique fields from totals."""
import csv
import json
import math
import sys
from pathlib import Path

RADIO = "frames signal_db hsync st_fields st_published st_drops st_resync st_gap_overrun st_shed st_backlog_max_us st_synced st_req_err".split()
VIEW = "returns_total el_ms presented busy_skipped scale_avg_us present_max_us".split()
CONFIG = "freq_mhz bw_mhz antenna_policy quad_path standard".split()


def parse(text):
    if not text.endswith("\nEND\n"):
        raise ValueError("incomplete log")
    header, *samples = text[:-5].split("\n@ ")
    config = dict(line.split("=", 1) for line in header.splitlines())
    rows = []
    for sample in samples:
        stamp, body = sample.split("\n", 1)
        row = {"t": float(stamp)}
        if not math.isfinite(row["t"]):
            raise ValueError("invalid clock")
        for part, keys in zip(body.split("\n+viewer\n"), (RADIO, VIEW), strict=True):
            data = dict(line.split("=", 1) for line in part.splitlines())
            if keys is RADIO:
                if any(data[k] != "1" for k in ("link", "stream")) or data["tune_error"] != "0":
                    raise ValueError("unlocked session")
                for k in CONFIG:
                    if config.setdefault(k, data[k]) != data[k]:
                        raise ValueError("configuration changed")
            elif data["plane_active"] != "1" or int(data["el_ms"]) <= 0:
                raise ValueError("inactive viewer")
            row.update((k, int(data[k])) for k in keys)
        if rows and (rows[-1]["t"] >= row["t"] or
                     any(row[k] < rows[-1][k] for k in ("frames", "returns_total"))):
            raise ValueError("clock or counter reset")
        rows.append(row)
    if len(rows) < 2:
        raise ValueError("too few samples")
    return config, rows


def summarize(rows):
    # Independent publishers. A repeated snapshot must never add another second.
    def changes(key):
        updates = [r for p, r in zip(rows, rows[1:]) if r[key] != p[key]]
        times = [rows[0]["t"], *(r["t"] for r in updates), rows[-1]["t"]]
        if any(b - a > 1.6 for a, b in zip(times, times[1:])):
            raise ValueError("missing or stalled status interval")
        return updates
    radio, view = changes("frames"), changes("returns_total")
    if len(view) < 2 or len(radio) < 2:
        raise ValueError("stale counters")
    if sum(r["st_published"] for r in radio) != rows[-1]["frames"] - rows[0]["frames"]:
        raise ValueError("inconsistent publication totals")
    seconds = sum(r["el_ms"] for r in view) / 1000
    return dict(samples=len(rows), elapsed_s=round(rows[-1]["t"]-rows[0]["t"], 3),
                radio_updates=len(radio), view_updates=len(view), viewer_s=seconds,
                presented=sum(r["presented"] for r in view),
                viewer_fps=round(sum(r["presented"] for r in view)/seconds, 3),
                signal_range=[min(r["signal_db"] for r in radio), max(r["signal_db"] for r in radio)],
                max_backlog_us=max(r["st_backlog_max_us"] for r in radio),
                **{k: sum(r[k] for r in source) for source, keys in
                   [(radio, ("st_fields", "st_published", "st_shed", "st_drops", "st_resync",
                             "st_gap_overrun", "st_req_err")), (view, ("busy_skipped",))] for k in keys})


if __name__ == "__main__":
    config, rows = parse(Path(sys.argv[1]).read_text())
    print(json.dumps({**config, **summarize(rows)}, indent=2))
    if len(sys.argv) > 2:
        with open(sys.argv[2], "x", newline="") as out:
            writer = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
