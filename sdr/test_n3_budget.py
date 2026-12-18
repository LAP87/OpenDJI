"""Regression checks for the static chart, packed fusion and archived deadlines."""
import os
from pathlib import Path
import tempfile
import unittest

from n3_budget import fusion, margins, quality

DATA = Path(__file__).resolve().parents[1] / "findings/sdr"
RUN = Path(os.environ.get("N3_BENCH_RESULTS", DATA/"n3-06"))


class BudgetTest(unittest.TestCase):
    def test_deadlines(self):
        self.assertEqual(margins(DATA/"n3-03de/replay-1.csv"),
                         ("replay-1", 8132, -113117, -138343, 736, 743, 748, 754))

    def test_chart(self):
        chart = {(std, db, mode): values for std, db, mode, *values in quality(RUN/"quality.csv")}
        self.assertEqual(len(chart), 30)
        for std in ("NTSC", "PAL"):
            self.assertEqual(chart[std, "25", "protected"], chart[std, "25", "raw"])
            for db in ("8", "12"):
                base = chart[std, db, "raw"]
                filtered = chart[std, db, "protected"]
                self.assertGreater(filtered[0], base[0])
                self.assertLess(filtered[1], base[1])
                self.assertEqual(filtered[2], 0)
                self.assertLess(filtered[3], base[3])
                self.assertGreater(chart[std, db, "smooth"][2], 0)

    def test_fusion(self):
        runs = {(scenario, count): v for scenario, count, *v in fusion(RUN/"fusion.csv")}
        self.assertEqual(len(runs), 10)
        for case in ("balanced", "delayed3", "clip2", "fade2", "two_silent"):
            pair, quad = runs[case, "2"], runs[case, "4"]
            for row in (pair, quad):
                self.assertGreater(row[0], 0)
                self.assertGreater(row[1], 0)
            if case == "two_silent":
                self.assertEqual(pair[3:], quad[3:])
            else:
                self.assertGreater(quad[3], pair[3])
        self.assertLess(runs["delayed3", "4"][4], runs["delayed3", "2"][4])

    def test_corrupt_trials(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"bad.csv"
            rows = (RUN/"fusion.csv").read_text().splitlines()
            for bad in (rows[:-1], rows + rows[1:2]):
                path.write_text("\n".join(bad))
                with self.assertRaises(ValueError):
                    list(fusion(path))


if __name__ == "__main__":
    unittest.main()
