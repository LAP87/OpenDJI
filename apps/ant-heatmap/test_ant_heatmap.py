#!/usr/bin/env python3
"""Host tests for ant_heatmap.py (no device required)."""
from __future__ import annotations

import contextlib
import io
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ant_heatmap as ah  # noqa: E402

FIX = Path(__file__).resolve().parent / "fixtures"


def read(name: str) -> str:
    return (FIX / name).read_text(encoding="utf-8")


class ParseTests(unittest.TestCase):
    def test_status(self):
        s = ah.parse_status(read("status-n3.txt"))
        self.assertEqual(s["route"], "host16")
        self.assertEqual(s["ant_mode"], "div")
        self.assertEqual(s["ant_mask"], "0x000c")
        self.assertEqual(s["ant_role"], "div")

    def test_ant_scan(self):
        scan = ah.parse_ant_scan("0x0004:640;0x0008:567")
        self.assertEqual(scan, {0x04: 640, 0x08: 567})

    def test_survey(self):
        target, rows = ah.parse_survey_csv(read("survey-n3.csv"))
        self.assertEqual(target, "n3")
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[0]["mask"], 0x04)
        self.assertEqual(rows[-1]["kind"], "pair")
        self.assertEqual(rows[-1]["corr"], 449)

    def test_infer_target(self):
        s = ah.parse_status(read("status-n3.txt"))
        target, rows = ah.parse_survey_csv(read("survey-n3.csv"))
        self.assertEqual(ah.infer_target(s, target, rows), "n3")
        s3 = ah.parse_status(read("status-g3.txt"))
        target3, rows3 = ah.parse_survey_csv(read("survey-g3.csv"))
        self.assertEqual(ah.infer_target(s3, target3, rows3), "g3")
        self.assertEqual(ah.infer_target({}, None, [{"mask": 0x01}]), "g3")
        self.assertEqual(ah.infer_target({"ant_scan": "0x0004:1;0x0008:2"}, None, []), "n3")


class ModelTests(unittest.TestCase):
    def test_n3_chains_and_pairs(self):
        report = ah.build_report(read("status-n3.txt"), read("survey-n3.csv"))
        self.assertEqual(report["target"], "n3")
        chains = {c["mask"]: c for c in report["chains"]}
        self.assertTrue(chains[0x04]["available"])
        self.assertTrue(chains[0x08]["available"])
        self.assertFalse(chains[0x01]["available"])
        self.assertFalse(chains[0x02]["available"])
        self.assertEqual(chains[0x04]["rms"], 29)
        self.assertEqual(len(report["pairs"]), 1)
        self.assertEqual(report["pairs"][0]["mask"], 0x0C)
        self.assertEqual(report["best_chain"]["mask"], 0x08)
        self.assertEqual(report["best_pair"]["mask"], 0x0C)

    def test_g3_chains_and_pairs(self):
        report = ah.build_report(read("status-g3.txt"), read("survey-g3.csv"))
        self.assertEqual(report["target"], "g3")
        self.assertEqual(len([c for c in report["chains"] if c["available"]]), 4)
        self.assertEqual(len(report["pairs"]), 6)
        masks = {p["mask"] for p in report["pairs"]}
        self.assertEqual(masks, {0x03, 0x05, 0x06, 0x09, 0x0A, 0x0C})
        best = report["best_pair"]
        self.assertEqual(best["mask"], 0x0C)
        self.assertEqual(best["verdict"], "coherent, strong")

    def test_verdicts(self):
        self.assertEqual(ah.pair_verdict({"rms0": 20, "rms1": 20, "corr": 0}), "noise")
        self.assertEqual(ah.pair_verdict({"rms0": 600, "rms1": 500, "corr": 800}),
                         "coherent, strong")
        self.assertEqual(ah.pair_verdict({"rms0": 600, "rms1": 500, "corr": -800}),
                         "anti-phase")
        self.assertEqual(ah.pair_verdict({"rms0": 200, "rms1": 100, "corr": 200}),
                         "partial")
        self.assertEqual(ah.pair_verdict({"missing": True}), "no data")


class RenderTests(unittest.TestCase):
    def test_render_n3(self):
        report = ah.build_report(read("status-n3.txt"), read("survey-n3.csv"))
        text = ah.render_text(report, color=False)
        self.assertIn("ODJI antenna heatmap", text)
        self.assertIn("target=n3", text)
        self.assertIn("ANT2", text)
        self.assertIn("0x0004", text)
        self.assertIn("0x000c", text)
        self.assertIn("BEST", text)
        self.assertNotIn("\x1b[", text)

    def test_render_g3(self):
        report = ah.build_report(read("status-g3.txt"), read("survey-g3.csv"))
        text = ah.render_text(report, color=False)
        self.assertIn("RX0", text)
        self.assertIn("RX1", text)
        self.assertIn("0x0003", text)
        self.assertIn("0x000a", text)
        self.assertIn("coherent, strong", text)

    def test_missing_survey(self):
        report = ah.build_report(read("status-n3.txt"), "")
        text = ah.render_text(report, color=False)
        self.assertIn("no survey data", text)

    def test_json(self):
        report = ah.build_report(read("status-g3.txt"), read("survey-g3.csv"))
        encoded = json.dumps(report, sort_keys=True)
        self.assertIn('"target": "g3"', encoded)
        self.assertEqual(json.loads(encoded)["target"], "g3")


class CliTests(unittest.TestCase):
    def test_once(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = ah.main([
                "--status-file", str(FIX / "status-n3.txt"),
                "--survey-file", str(FIX / "survey-n3.csv"),
                "--once", "--no-color",
            ])
        self.assertEqual(rc, 0)
        self.assertIn("ODJI antenna heatmap", buf.getvalue())

    def test_json(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = ah.main([
                "--status-file", str(FIX / "status-g3.txt"),
                "--survey-file", str(FIX / "survey-g3.csv"),
                "--json",
            ])
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(buf.getvalue())["target"], "g3")

    def test_missing_file(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = ah.main([
                "--status-file", "/nonexistent/status",
                "--survey-file", "/nonexistent/survey",
                "--once",
            ])
        self.assertEqual(rc, 2)
        self.assertIn("cannot read", err.getvalue())


if __name__ == "__main__":
    unittest.main()
