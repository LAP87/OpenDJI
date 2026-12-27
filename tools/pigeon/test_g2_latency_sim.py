#!/usr/bin/env python3
"""Host-only regression for the G2 display latency timing model."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import g2_latency_sim as sim


class TestG2LatencySim(unittest.TestCase):
    def test_self_test(self) -> None:
        self.assertEqual(sim.self_test(), 0)

    def test_strips8_nominal_under_25ms(self) -> None:
        r = sim.simulate("strips", 8, sim.Params())
        self.assertLessEqual(r["worst_field_max_ms"], 25.0)
        self.assertEqual(r["rows_over_25ms_worst_field"], 0)
        full = sim.simulate("full", 0, sim.Params())
        self.assertGreater(full["worst_field_max_ms"], r["worst_field_max_ms"] + 5.0)

    def test_worst_case_grows_with_pipeline_delay(self) -> None:
        base = sim.simulate("strips", 8, sim.Params(pipeline_us=1500.0))
        slow = sim.simulate("strips", 8, sim.Params(pipeline_us=4500.0))
        self.assertGreater(slow["worst_field_max_ms"], base["worst_field_max_ms"] + 2.0)

    def test_pal_geometry(self) -> None:
        p = sim.Params(standard="pal")
        line_us, field_lines, first_active, active = sim.field_geometry(p)
        self.assertAlmostEqual(line_us, 64.0, places=3)
        self.assertEqual(field_lines, 312.5)
        self.assertEqual(first_active, 24.0)
        self.assertEqual(active, 288)
        r = sim.simulate("strips", 8, p)
        self.assertGreater(r["worst_field_max_ms"], 0.0)

    def test_panel_60hz_observed_period(self) -> None:
        p60 = sim.Params(panel_period_us=16685.0)
        r = sim.simulate("strips", 8, p60)
        self.assertGreater(r["worst_field_max_ms"], 16.0)
        # Strips still beat full-frame on the slower panel.
        full = sim.simulate("full", 0, p60)
        self.assertGreater(full["worst_field_max_ms"], r["worst_field_max_ms"])


if __name__ == "__main__":
    unittest.main()
