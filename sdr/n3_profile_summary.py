"""Convert rotating N3 offline profile runs to CSV. Timers overlap."""
import csv
import statistics
import sys
from pathlib import Path

KEYS = "processing_us line_us pixel_us batch_us wait_us render_us blit_us publish_us".split()


def read_profiles(path):
    runs = {}
    for line in Path(path).read_text().splitlines():
        trial, exe, mode, *pairs = line.split()
        record = dict(p.split("=", 1) for p in pairs)
        if mode not in ("--bench-ap8", "--bench-ap8-luma"):
            raise ValueError(f"unknown replay {mode}")
        color = mode == "--bench-ap8"
        expected = dict(samples=15375360, fields=59, published=59, last_id=59,
                        lines=14400, colors=59 if color else 0)
        if any(int(record[k]) != value for k, value in expected.items()):
            raise ValueError(f"bad fixture output {trial} {exe} {mode}")
        key = (exe, "color" if color else "luma")
        group = runs.setdefault(key, {})
        if trial in group:
            raise ValueError(f"duplicate {trial} {exe} {mode}")
        group[trial] = [int(record[k]) for k in KEYS]
    if set(runs) != {(exe, mode) for exe in ("pscalar", "pneon", "pworker")
                     for mode in ("color", "luma")}:
        raise ValueError("incomplete set of variants")
    for key, group in runs.items():
        if set(group) != {"1", "2", "3"}:
            raise ValueError(f"expected three trials per variant {key}")
        yield (*key, *(statistics.median(c) for c in zip(*group.values())))


if __name__ == "__main__":
    rows = list(read_profiles(sys.argv[1]))
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["build", "mode", *KEYS])
    out.writerows(rows)
