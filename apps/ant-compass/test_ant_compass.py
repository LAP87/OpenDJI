#!/usr/bin/env python3
"""Host tests for ant_compass.py (no device required)."""
from __future__ import annotations

import array
import contextlib
import io
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ant_compass as ac  # noqa: E402
import odji_app_common as odji  # noqa: E402


def make_iq(n=4096, mode="inphase"):
    iq = array.array("h")
    for k in range(n):
        ang = 2.0 * math.pi * (k % 64) / 64.0
        i0 = int(1000 * math.cos(ang))
        q0 = int(1000 * math.sin(ang))
        if mode == "inphase":
            i1, q1 = i0, q0
        elif mode == "anti":
            i1, q1 = -i0, -q0
        elif mode == "quad":
            i1 = int(1000 * math.cos(ang + math.pi / 2))
            q1 = int(1000 * math.sin(ang + math.pi / 2))
        else:
            # deterministic pseudo-noise, independent of lane 0
            i1 = ((k * 37) % 2001) - 1000
            q1 = ((k * 91) % 2001) - 1000
        iq.extend((i0, q0, i1, q1))
    return iq


def write_iq(iq) -> Path:
    f = tempfile.NamedTemporaryFile(delete=False, suffix=".iq")
    f.close()
    p = Path(f.name)
    with p.open("wb") as fh:
        iq.tofile(fh)
    return p


class StatsTests(unittest.TestCase):
    def test_in_phase(self):
        st = odji.pair_stats(make_iq(mode="inphase"))
        self.assertAlmostEqual(st["phase_deg"], 0.0, delta=1.0)
        self.assertGreater(st["coherence"], 0.95)
        self.assertGreater(st["rms0"], 500)

    def test_anti_phase(self):
        st = odji.pair_stats(make_iq(mode="anti"))
        self.assertGreater(abs(st["phase_deg"]), 170.0)
        self.assertGreater(st["coherence"], 0.95)

    def test_quadrature(self):
        st = odji.pair_stats(make_iq(mode="quad"))
        self.assertAlmostEqual(st["phase_deg"], 90.0, delta=2.0)
        self.assertGreater(st["coherence"], 0.95)

    def test_low_coherence(self):
        st = odji.pair_stats(make_iq(mode="noise"))
        self.assertLess(st["coherence"], 0.3)


class BearingTests(unittest.TestCase):
    def test_half_wavelength(self):
        # 90 deg phase, d = lambda/2 -> asin(0.5) = 30 deg
        self.assertAlmostEqual(
            odji.bearing_deg(math.pi / 2, 5866.0, 25.8), 30.0, delta=1.0)

    def test_clamp(self):
        self.assertAlmostEqual(odji.bearing_deg(10.0, 5866.0, 25.8), 90.0, delta=1e-6)
        self.assertAlmostEqual(odji.bearing_deg(-10.0, 5866.0, 25.8), -90.0, delta=1e-6)

    def test_direction_labels(self):
        self.assertEqual(ac.direction_label(0), "N")
        self.assertEqual(ac.direction_label(45), "NE")
        self.assertEqual(ac.direction_label(90), "E")
        self.assertEqual(ac.direction_label(-90), "W")
        self.assertEqual(ac.direction_label(180), "S")


class RenderTests(unittest.TestCase):
    def test_compass_rose(self):
        text = ac.render_compass(15.0, 0.9)
        for token in ("N", "E", "S", "W", "*"):
            self.assertIn(token, text)
        self.assertIn("NE", text)
        self.assertIn("high", text)

    def test_report(self):
        st = odji.pair_stats(make_iq(mode="quad"))
        report = ac.build_report(st, 0x0C, 5866.0, 25.8, False)
        self.assertEqual(report["mask"], "0x000c")
        self.assertAlmostEqual(report["bearing_deg"], 30.0, delta=1.0)
        self.assertEqual(report["direction"], "NE")
        self.assertIn("phase_deg", report)

    def test_cli_capture_file(self):
        p = write_iq(make_iq(mode="quad"))
        try:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = ac.main(["--capture", str(p), "--json"])
            self.assertEqual(rc, 0)
            data = json.loads(buf.getvalue())
            self.assertAlmostEqual(data["bearing_deg"], 30.0, delta=1.0)
        finally:
            p.unlink(missing_ok=True)

    def test_cli_bad_baseline(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = ac.main(["--baseline-mm", "0"])
        self.assertEqual(rc, 2)
        self.assertIn("baseline", err.getvalue())


if __name__ == "__main__":
    unittest.main()
