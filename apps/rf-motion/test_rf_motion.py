#!/usr/bin/env python3
"""Host tests for rf_motion.py (no device required)."""
from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import rf_motion as rm  # noqa: E402


def sample(t, sig, hs, scan):
    return {"t": t, "signal_db": sig, "hsync": hs, "cvbs": 1, "scan": scan}


class MetricsTests(unittest.TestCase):
    def test_stable_is_quiet(self):
        s = [sample(i, -67, 100, {0x04: 600, 0x08: 590}) for i in range(10)]
        m = rm.compute_metrics(s)
        self.assertLess(m["motion_score"], 0.05)

    def test_varying_is_active(self):
        s = []
        for i in range(10):
            sig = -67 if i % 2 == 0 else -82
            hs = 100 if i % 2 == 0 else 20
            scan = {0x04: 600 if i % 2 == 0 else 200, 0x08: 590 if i % 2 == 0 else 180}
            s.append(sample(i, sig, hs, scan))
        m = rm.compute_metrics(s)
        self.assertGreater(m["motion_score"], 0.3)
        self.assertGreater(m["rms_var"], 10)
        self.assertGreater(m["scan_delta"], 10)

    def test_single_sample(self):
        m = rm.compute_metrics([sample(0, -67, 100, {0x04: 600})])
        self.assertEqual(m["motion_score"], 0.0)
        self.assertEqual(m["samples"], 1)

    def test_sample_parse(self):
        s = rm.sample_from_status({
            "signal_db": "-67", "hsync": "100", "cvbs": "1",
            "ant_scan": "0x0004:640;0x0008:567",
        }, 1.0)
        self.assertEqual(s["signal_db"], -67)
        self.assertEqual(s["hsync"], 100)
        self.assertEqual(s["scan"][0x04], 640)


class RenderTests(unittest.TestCase):
    def test_bar(self):
        text = rm.render_text({"route": "host16", "ant_mode": "div",
                               "signal_db": "-67", "hsync": "100", "cvbs": "1"},
                              {"motion_score": 0.5, "rms_var": 1.0,
                               "hsync_var": 2.0, "scan_delta": 3.0, "samples": 10})
        self.assertIn("ODJI RF motion", text)
        self.assertIn("motion [", text)
        self.assertIn("0.50", text)

    def test_cli_json(self):
        status = "route=host16\nant_mode=div\nsignal_db=-67\nhsync=100\ncvbs=1\n" \
                 "ant_scan=0x0004:640;0x0008:567\n"
        f = tempfile.NamedTemporaryFile("w", delete=False, suffix=".txt")
        f.write(status)
        f.close()
        try:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = rm.main(["--status-file", f.name, "--once", "--json"])
            self.assertEqual(rc, 0)
            data = json.loads(buf.getvalue())
            self.assertEqual(data["status"]["route"], "host16")
            self.assertIn("motion_score", data["metrics"])
        finally:
            Path(f.name).unlink(missing_ok=True)

    def test_bad_window(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = rm.main(["--window", "1"])
        self.assertEqual(rc, 2)
        self.assertIn("window", err.getvalue())


if __name__ == "__main__":
    unittest.main()
