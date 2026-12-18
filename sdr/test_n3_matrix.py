"""Exercise matrix reporting with locally generated traces."""
import tempfile
import unittest
from pathlib import Path

from n3_matrix import BUILDS, HEADER, matrix, metrics


class MatrixTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.header = "field,edge_us,ready_us,color,rows,interpolated,held,blank\n"
        self.rows = [(i, i*50050//3, i*50050//3+2000, 1, 240, 0, 0, 0)
                     for i in range(1, 1800)]
        self.reference = [r[:2] + r[3:] for r in self.rows]

    def write(self, name):
        path = self.root / name
        path.write_text(self.header + "".join(",".join(map(str, r))+"\n" for r in self.rows))
        return path

    def test_matrix(self):
        for signal in ("clean", "noisy"):
            for build in BUILDS:
                for trial in range(1, 4):
                    self.write(f"{signal}-{build}-{trial}.csv")
        results = list(matrix(self.root))
        self.assertEqual(len(results), 36)
        self.assertTrue(all(len(r) == len(HEADER) and r[-1] for r in results))
        (self.root / "noisy-q38-3.csv").unlink()
        with self.assertRaises(FileNotFoundError):
            list(matrix(self.root))

    def test_tail_and_quality(self):
        for i in range(20):
            r = self.rows[i]
            self.rows[i] = (*r[:2], r[1]+16684, *r[3:])
        report = metrics(self.write("slow.csv"), self.reference)
        self.assertEqual(report[1:6], (20, 2000, 2000, 16684, 16684))
        self.assertEqual(report[-2:], (True, False))
        self.rows[0] = (*self.rows[0][:4], 239, 0, 1, 0)
        report = metrics(self.write("repair.csv"), self.reference)
        self.assertEqual(report[-3:], (1, False, False))


if __name__ == "__main__":
    unittest.main()
