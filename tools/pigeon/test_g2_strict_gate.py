"""Host-only acceptance tests for saved G2 canvas and publisher measurements."""
from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "sdr"))
import g2_live_suite as suite


def capture():
    summary = dict(frames=1191, fps_x100=5950, fps_fid_x100=5950, fid_span=1190,
                   anomalies=0, disp_frames=0, gaps100=0,
                   epoch=25, epoch_changes=0, fid_rewinds=0,
                   corrupt_frames=0, disp_judged=1159, disp_reprime=0, disp_valid_min=6)
    start = dict(epoch="25", status_mono_ms="1000", published="99", gap_repair="1",
                 gap_suspend="0", gap_noroom="0", gap_len_held="2", gap_unavailable="3",
                 gap_stat="2,1,0,0,0,0,0,0,1,0")
    end = dict(start, status_mono_ms="21000", published="1289", gap_stat="6,5,0,0,0,0,0,0,1,0")
    video0 = [dict(epoch=25, push_ok=300 * i, pop=300 * i - 2, fail=0, hb=0,
                   field=300 * i, skip=0, samples=300,
                   mono_ms=5000 * i, wide=1, onpop=1, last_rc=0) for i in range(1, 5)]
    return dict(monitor_ms=20000, canvas=dict(summary=summary), status_before=start, video0=video0,
                status_at_stop_ms="20000", status_after=end)


def strip_capture(inplace=1):
    summary = dict(mode=1, frames=1191, fps_x100=5950, fps_fid_x100=5950, fid_span=1190,
                   anomalies=0, disp_frames=0, gaps100=0,
                   epoch=25, epoch_changes=0, fid_rewinds=0,
                   corrupt_frames=0, disp_judged=1159, disp_reprime=0, disp_valid_min=6,
                   strip_bands=8, strip_events=9520, strip_reads=9528, strip_retries=0,
                   strip_repairs=0, strip_missing=0, strip_incomplete=0)
    start = dict(epoch="25", status_mono_ms="1000", published="99", gap_repair="1",
                 gap_suspend="0", gap_noroom="0", gap_len_held="2", gap_unavailable="3",
                 gap_stat="2,1,0,0,0,0,0,0,1,0")
    end = dict(start, status_mono_ms="21000", published="1289", gap_stat="6,5,0,0,0,0,0,0,1,0")
    strip = [dict(epoch=25, fields_done=12 * i, fields_incomplete=0,
                  pushed=100 * i, fail=0, last_rc=0, field=12 * i,
                  mono_ms=200 * i, _inplace=inplace) for i in range(1, 106)]
    return dict(monitor_ms=20000, canvas=dict(summary=summary), status_before=start,
                video0=[], video0_strip=strip, status_at_stop_ms="20000", status_after=end)


class StrictGateTests(unittest.TestCase):
    def test_exact_threshold_and_clock_wrap(self):
        run = capture()
        self.assertTrue(suite.strict_gate_verdict(run)[0])
        run["status_before"]["status_mono_ms"] = str(2**32 - 1000)
        run["status_at_stop_ms"] = "18000"
        run["status_after"]["status_mono_ms"] = "19000"
        for row in run["video0"]:
            row["mono_ms"] -= 2000
        self.assertTrue(suite.strict_gate_verdict(run)[0])
        # A rounded 59.50/s is below threshold over 20,001 ms.
        run["status_rates"] = {"published_per_s": 59.50}
        run["status_after"]["status_mono_ms"] = "19001"
        self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_no_fresh_status_after_monitor(self):
        run = capture()
        run["status_at_stop_ms"] = run["status_after"]["status_mono_ms"]
        self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_canvas_evidence(self):
        for key, value in (("anomalies", 1), ("disp_frames", 1), ("corrupt_frames", 1), ("gaps100", 1),
                           ("epoch", 29), ("epoch_changes", 1), ("fid_rewinds", 1),
                           ("disp_reprime", 1), ("disp_valid_min", 5), ("disp_valid_min", 99),
                           ("disp_judged", 0), ("fps_fid_x100", 5949), ("fid_span", 1189),
                           ("frames", 1189)):
            with self.subTest(key=key, value=value):
                run = capture()
                s = run["canvas"]["summary"]
                s[key] = value
                self.assertFalse(suite.strict_gate_verdict(run)[0])
                del s[key]
                self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_repair_changes_invalid_and_missing_status(self):
        for key, value in (("gap_stat", "6,5,0,0,0,0,0,0,2,0"), ("gap_stat", "6,5,0,0,0,0,0,0,1,1"),
                           ("gap_stat", "0,0"), ("gap_stat", "x,0,0,0,0,0,0,0,1,0"),
                           ("gap_repair", "0"), ("gap_suspend", "1"), ("gap_noroom", "1"),
                           ("gap_len_held", "3"), ("gap_len_held", "1"), ("gap_unavailable", "4"),
                           ("epoch", "26"), ("status_mono_ms", "1000"), ("status_mono_ms", "900"),
                           ("status_mono_ms", "20999"), ("published", "1288"), ("published", None)):
            with self.subTest(key=key, value=value):
                run = capture()
                run["status_after"][key] = value
                self.assertFalse(suite.strict_gate_verdict(run)[0])
                del run["status_after"][key]
                self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_video0_requires_active_full_frame_pushes(self):
        for key, value in (("onpop", 0), ("wide", 0), ("pop", 1), ("last_rc", -1),
                           ("fail", 1), ("hb", 1), ("mono_ms", 30000), ("push_ok", 1192)):
            with self.subTest(key=key):
                run = capture()
                run["video0"][-1][key] = value
                self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = capture()
        run["video0"].insert(0, {"epoch": 1})
        self.assertTrue(suite.strict_gate_verdict(run)[0])
        run["video0"] = []
        self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_video0_window_integrity(self):
        run = capture()
        del run["video0"][1]  # lost the window reporting fail/hb
        self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = capture()
        run["video0"][1]["samples"] = 47  # scaler reset between two log lines
        self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = capture()
        run["video0"][-1]["field"] -= 1
        self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = capture()
        for row in run["video0"]:
            row["field"] = (row["field"] - 505) & 0xffffffff
        run["video0"][-1]["field"] += 2
        run["video0"][-1]["skip"] = 2
        self.assertTrue(suite.strict_gate_verdict(run)[0])

    def test_video0_log_parser(self):
        bench = suite.Bench("test", 5658, "ntsc")
        log = ("[g2-video0] pushed=1 epoch=1\n[g2-video0] strip pushed=2 mono_ms=3\n"
               "[g2-video0] pushed=300 push_ok=299 mono_ms=5000 epoch=25 wide=0 snap_us=1/2\n"
               "[g2-video0] strip inplace pushed=100 last_rc=0 field=12 epoch=25 "
               "mono_ms=4000 fields_done=11 fields_incomplete=0 fail=0\n")
        with patch.object(bench, "sh", return_value=log):
            self.assertEqual(bench.video0_samples(20), [
                dict(pushed=300, push_ok=299, mono_ms=5000, epoch=25, wide=0)])
            self.assertEqual(bench.video0_strip_samples(20), [
                dict(pushed=2, mono_ms=3, _inplace=0),
                dict(pushed=100, last_rc=0, field=12, epoch=25, mono_ms=4000,
                     fields_done=11, fields_incomplete=0, fail=0, _inplace=1)])

    def test_strip_gate_accepts_clean_strip_traffic(self):
        for inplace in (0, 1):
            with self.subTest(inplace=inplace):
                run = strip_capture(inplace)
                ok, why = suite.strict_gate_verdict(run)
                self.assertTrue(ok, why)
                self.assertIn("VIDEO0strips=60.000 fields/s", why)
        for key, value in (("mode", 2), ("strip_missing", 1), ("strip_incomplete", 1),
                           ("fid_span", 1189), ("frames", 1190), ("mode", "x")):
            with self.subTest(key=key, value=value):
                run = strip_capture()
                run["canvas"]["summary"][key] = value
                self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_strip_video0_requires_clean_field_progression(self):
        for key, value in (("fields_incomplete", 1), ("fail", 1), ("last_rc", -1),
                           ("fields_done", 1259), ("pushed", 100), ("field", 301),
                           ("epoch", 26), ("_inplace", 0)):
            with self.subTest(key=key):
                run = strip_capture()
                run["video0_strip"][-1][key] = value
                self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = strip_capture()
        run["video0_strip"] = []
        self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = strip_capture()
        del run["video0_strip"][10]
        self.assertFalse(suite.strict_gate_verdict(run)[0])
        run = strip_capture()
        run["video0_strip"] = [r for r in run["video0_strip"] if r["mono_ms"] < 10000]
        self.assertFalse(suite.strict_gate_verdict(run)[0])

    def test_legacy_and_offline(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(suite, "find_g2_transport") as adb:
            path = Path(tmp) / "run.json"
            run = capture()
            with contextlib.redirect_stdout(io.StringIO()):
                path.write_text(json.dumps(run))
                self.assertEqual(suite.main(["check-gate", str(path)]), 0)
                del run["status_before"]
                path.write_text(json.dumps(run))
                self.assertEqual(suite.main(["check-gate", str(path)]), 1)
            adb.assert_not_called()
        self.assertTrue(suite.gate_verdict({"anomalies": 0})[0])

    def test_live_capture_with_mock_bench(self):
        run = capture()
        bench = Mock()
        bench.status.side_effect = [run["status_before"], {"status_mono_ms": run["status_at_stop_ms"]},
                                    run["status_after"]]
        bench.canvas_mon.return_value = run["canvas"]
        bench.video0_samples.return_value = run["video0"]
        bench.video0_strip_samples.return_value = []
        bench.sender_log.return_value = ""
        with patch.object(suite.time, "sleep"), contextlib.redirect_stdout(io.StringIO()):
            result = suite.run_one_config(bench, "test", [], 20, strict=True)
        self.assertEqual(result["status_rates"]["published_per_s"], 59.5)
        self.assertTrue(suite.strict_gate_verdict(result)[0])


if __name__ == "__main__":
    unittest.main()
