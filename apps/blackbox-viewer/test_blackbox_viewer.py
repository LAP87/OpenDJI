#!/usr/bin/env python3
"""Host tests for blackbox_viewer.py (no device required)."""
from __future__ import annotations

import array
import contextlib
import io
import json
import math
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import blackbox_viewer as bv  # noqa: E402


def make_iq(path: Path, amp: int = 1000, n: int = 512) -> None:
    iq = array.array("h")
    for k in range(n):
        ang = 2.0 * math.pi * (k % 64) / 64.0
        iq.extend((int(amp * math.cos(ang)), int(amp * math.sin(ang)),
                   int(amp * math.cos(ang)), int(amp * math.sin(ang))))
    with path.open("wb") as fh:
        iq.tofile(fh)


class RingTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_summarize(self):
        p = self.dir / "snap_a.iq"
        make_iq(p, amp=1000)
        row = bv.summarize(p)
        self.assertEqual(row["file"], "snap_a.iq")
        self.assertGreater(row["rms0"], 500)
        self.assertGreater(row["rms1"], 500)

    def test_prune_keeps_newest(self):
        for i in range(5):
            p = self.dir / f"snap_{i}.iq"
            make_iq(p, amp=100 + i)
            time.sleep(0.01)
        removed = bv.prune(self.dir, 2)
        self.assertEqual(len(removed), 3)
        remaining = [p.name for p in bv.snapshots(self.dir)]
        self.assertEqual(remaining, ["snap_3.iq", "snap_4.iq"])

    def test_list_and_render(self):
        make_iq(self.dir / "snap_a.iq")
        make_iq(self.dir / "snap_b.iq", amp=200)
        rows = bv.list_snapshots(self.dir)
        self.assertEqual(len(rows), 2)
        text = bv.render_list(self.dir, rows)
        self.assertIn("ODJI blackbox ring", text)
        self.assertIn("snap_a.iq", text)

    def test_cli_list_json(self):
        make_iq(self.dir / "snap_a.iq")
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = bv.main(["--dir", str(self.dir), "--list", "--json"])
        self.assertEqual(rc, 0)
        data = json.loads(buf.getvalue())
        self.assertEqual(len(data["snapshots"]), 1)
        self.assertEqual(data["snapshots"][0]["file"], "snap_a.iq")

    def test_bad_ring(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = bv.main(["--dir", str(self.dir), "--ring", "0"])
        self.assertEqual(rc, 2)
        self.assertIn("ring", err.getvalue())


if __name__ == "__main__":
    unittest.main()
