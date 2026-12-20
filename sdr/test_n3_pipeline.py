"""Check moving charts, reference fusion and measured OPi5 deadlines."""
import csv
import os
from pathlib import Path
import unittest

from n3_budget import fusion
from n3_replay_summary import summarize

DATA = Path(__file__).resolve().parents[1] / "findings/sdr/n3-07"


class PipelineTest(unittest.TestCase):
    def test_motion(self):
        path = Path(os.environ.get("N3_MOTION_CSV", DATA/"motion.csv"))
        with path.open() as f:
            rows = list(csv.DictReader(f))
        self.assertEqual(len(rows), 54)
        for std in ("NTSC", "PAL"):
            for snr in ("25", "12", "8"):
                case = [r for r in rows if r["std"] == std and r["snr_db"] == snr]
                self.assertEqual([int(r["field"]) for r in case], list(range(1,10)))
                self.assertEqual({r["pan_px"] for r in case}, {"7", "43"})
                for r in case:
                    self.assertEqual(float(r["edge_mae"]), 0)
                    before, after = float(r["raw_psnr"]), float(r["protected_psnr"])
                    if snr == "25":
                        self.assertEqual(int(r["gate"]), 0)
                        self.assertEqual(after, before)
                    else:
                        self.assertGreater(after, before)

    def test_fusion_scores(self):
        for core in (2, 4):
            scores = []
            for method in ("cost", "simd"):
                cases = list(fusion(DATA/f"{core}-{method}.csv"))
                self.assertEqual(len(cases), 10)
                scores.append([(r[0],r[1],*r[-2:]) for r in cases])
            self.assertEqual(*scores)

    def test_paced(self):
        for name, late in (("clean",0), ("pair",5), ("quad",0), ("quad-noisy",22),
                           ("quad-little",1789), ("raw",0), ("protected",0)):
            path = DATA/f"{name}.csv"
            row = summarize(path)
            self.assertEqual(row[3], late)
            self.assertEqual(row[7], 1799)
            if name in ("clean", "quad"):
                self.assertEqual(summarize(path, require_deadlines=True), row)
            else:
                with self.assertRaises(ValueError):
                    summarize(path, require_deadlines=True)


if __name__ == "__main__":
    unittest.main()
