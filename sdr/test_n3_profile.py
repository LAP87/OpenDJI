"""Recompute the N3 bench tables from the local trace fixtures."""
import csv
from pathlib import Path
import tempfile
import unittest

from n3_profile_summary import KEYS, read_profiles
from n3_replay_summary import summarize

DATA = Path(__file__).resolve().parents[1] / "findings/sdr/n3-03de"


class ProfileTest(unittest.TestCase):
    def test_tables(self):
        with (DATA / "stages.csv").open() as f:
            expected = list(csv.reader(f))
        self.assertEqual(expected[0], ["build", "mode", *KEYS])
        self.assertEqual(expected[1:], [list(map(str, row)) for row in read_profiles(DATA / "profile.txt")])
        with (DATA / "cadence.csv").open() as f:
            for row in list(csv.reader(f))[1:]:
                self.assertEqual(row, list(map(str, summarize(DATA / (row[0] + ".csv")))))

    def test_invalid_profiles(self):
        lines = (DATA / "profile.txt").read_text().splitlines()
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "runs.txt"
            for bad in (lines[1:], lines + lines[:1],
                        [lines[0].replace("colors=59", "colors=0"), *lines[1:]]):
                log.write_text("\n".join(bad))
                with self.assertRaises(ValueError):
                    list(read_profiles(log))


if __name__ == "__main__":
    unittest.main()
