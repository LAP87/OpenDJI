"""Both NTSC replay trace versions, without hardware or a timed run."""
import tempfile
import unittest
from pathlib import Path

from n3_replay_summary import summarize


class TraceTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.log = Path(tmp.name) / "replay.log"
        self.header = "field,edge_us,ready_us,color,rows"
        self.records = [f"{i},{i*16683},{i*16683+2000},1,240" for i in range(1, 1800)]

    def report(self, strict=False):
        self.log.write_text("\n".join(["preamble", self.header, *self.records]))
        return summarize(self.log, require_deadlines=strict)

    def test_legacy_has_unknown_repair_counts(self):
        self.assertEqual(self.report()[-4:], [240, "", "", ""])

    def test_rows(self):
        self.header += ",interpolated,held,blank"
        self.records = [line + ",0,0,0" for line in self.records]
        self.records[0] = "1,16683,18683,1,190,40,9,1"
        self.assertEqual(self.report()[-4:], [190, 40, 9, 1])
        self.records[0] = "1,16683,18683,1,240,40,9,1"
        with self.assertRaisesRegex(ValueError, "row counts"):
            self.report()

    def test_deadlines(self):
        with self.assertRaisesRegex(ValueError, "original color"):
            self.report(strict=True)
        self.header += ",interpolated,held,blank"
        self.records = [line + ",0,0,0" for line in self.records]
        self.records[0] = "1,16683,33366,1,240,0,0,0"
        self.assertEqual(self.report(strict=True)[3], 0)
        self.records[0] = "1,16683,18683,1,240,0,0,0"
        # One late publication can hide behind a perfect average rate.
        self.records[1] = "2,33366,50050,1,240,0,0,0"
        self.assertEqual(self.report()[2:4], [59.941, 1])
        with self.assertRaisesRegex(ValueError, "1 late"):
            self.report(strict=True)
        for row, error in [("2,33366,35000,1,239,1,0,0", "original color"),
                           ("2,33366,35000,0,240,0,0,0", "original color"),
                           ("2,33367,35000,1,240,0,0,0", "source cadence")]:
            self.records[1] = row
            with self.assertRaisesRegex(ValueError, error):
                self.report(strict=True)

    def test_duplicate(self):
        self.records[10] = self.records[9]
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.report()


if __name__ == "__main__":
    unittest.main()
