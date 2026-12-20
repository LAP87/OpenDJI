"""Analyze the optional sdr-view trace. Repush return is not optical scanout."""
import csv
import json
import sys


def analyze(lines):
    reader = csv.reader(lines)
    if next(reader, []) != "epoch,field,canvas_us,returned_us,rc".split(","):
        raise ValueError("unexpected field trace header")
    prev = None
    epochs = seen = skipped = duplicates = failed = stale = max_age = max_gap = 0
    for row in reader:
        epoch, field, canvas, returned, rc = map(int, row)
        if not epoch or any(not 0 <= t < 2**32 for t in (epoch, field, canvas, returned)):
            raise ValueError("invalid event")
        age = (returned - canvas) % 2**32
        if age >= 2**31:
            raise ValueError("invalid timestamp order")
        if prev is None or prev[0] != epoch:
            epochs += 1
        else:
            delta = (field - prev[1]) % 2**32
            gap = (returned - prev[2]) % 2**32
            if max(delta, gap) >= 2**31:
                raise ValueError("counter reset without epoch change")
            duplicates += delta == 0
            skipped += max(delta - 1, 0)
            max_gap = max(max_gap, gap)
        prev = epoch, field, returned
        seen += 1
        failed += rc != 0
        stale += age > 16683
        max_age = max(max_age, age)
    if not seen:
        raise ValueError("empty trace")
    return dict(epochs=epochs, attempts=seen, distinct_ids=seen-duplicates,
                skipped_ids=skipped, repeated_ids=duplicates, failed=failed,
                max_age_us=max_age, max_gap_us=max_gap, older_than_ntsc_period=stale)


if __name__ == "__main__":
    with open(sys.argv[1]) as f:
        print(json.dumps(analyze(f), indent=2))
