"""Regression cases for the host-only --n3-iq8 comparator."""
import random
import subprocess
import sys


def compare(raw):
    output = subprocess.check_output([sys.argv[1], "--n3-iq8"], input=raw)
    return list(map(int, output.split(b",")))


def main():
    rng = random.Random(7)
    # Include a block seam and a short final block. Only lanes 2/3 are live.
    upper = [bytes(rng.randrange(1, 100) for _ in range(4)) for i in range(4012)]
    assert compare(b"".join(bytes(4) + pair for pair in upper)) == [4012, 2, 0, 0, 0]
    # A stronger low lane changes the choice and the phase stream.
    low = [bytes([100, 1, 0, 0]) if i % 2 else bytes([1, 100, 0, 0]) for i in range(4012)]
    rows = b"".join(a + bytes(v // 4 for v in b) for a, b in zip(low, upper))
    result = compare(rows)
    assert result[3] == 2 and result[4] > 0
    assert compare(bytes(64)) == [8, 1, 1, 0, 0]
    for invalid in (b"", rows[:-1], bytes(8)):
        assert subprocess.run([sys.argv[1], "--n3-iq8"], input=invalid).returncode == 2


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: test_n3_iq8.py PATH_TO_TEST_FM_CVBS")
    main()
