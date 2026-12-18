"""Offline regression tests. No transport or hardware required."""

import contextlib
import io
import os
import unittest
from unittest import mock

import s2_ap_bringup as app


class TrialTests(unittest.TestCase):
    def setUp(self):
        self.console = mock.Mock(spec=app.s2.LkConsole)
        self.write = mock.Mock()
        self.stock = [bytes.fromhex("11220a28"), bytes.fromhex("32283344")]
        self.post = [bytes.fromhex("1122ff28"), bytes.fromhex("ff283344")]
        self.request = "0x7302af1e:0xff,0x7302af24:0xff"

    def run_trial(self, reads):
        self.console.dump_chunk.side_effect = reads
        with contextlib.redirect_stdout(io.StringIO()):
            app.run_l1c2_trial(self.console, self.write)

    def test_default_and_exact_request(self):
        app.check_l1c2_request("", None, True)
        app.check_l1c2_request(self.request, "za530_pro", False)

    def test_reject_entire_request_before_transport(self):
        first, second = self.request.split(",")
        for value in (first, second, first + ",bad", first + "," + first,
                      self.request + ",", self.request + "\n", "invalid:invalid",
                      self.request.replace("0xff", "0x100"), second + "," + first):
            with self.subTest(value=value), mock.patch.dict(os.environ, {"ODJI_L1C2_PATCH": value}, clear=True), \
                    mock.patch.object(app.s2, "detect_goggles_transport") as detect, \
                    contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(app.main(["--variant", "za530_pro"]), 1)
                detect.assert_not_called()

    def test_no_variant_or_force_bypass(self):
        for variant, force in [(None, False), ("wm1695", False), ("za530_pro", True)]:
            with self.assertRaises(ValueError):
                app.check_l1c2_request(self.request, variant, force)

    def test_target_identity(self):
        good = ["e3t_zv902", app.G3_BUILD, (317344, "a55db1ccf6da3f57ec245cc937342bc3"),
                (644736, "085e410a3ebd1b493c2de12c7b1fc996")]
        app.check_l1c2_target(*good)
        for i, bad in [(0, "e3t_zv300"), (1, ""), (1, "other"), (2, (317344, None)),
                       (3, (644736, "0"*32)), (3, (0, good[3][1]))]:
            args = good.copy()
            args[i] = bad
            with self.assertRaises(ValueError):
                app.check_l1c2_target(*args)

    def test_stock_mismatch_never_writes(self):
        for index in (0, 1):
            for bad in (None, b"", b"bad", bytes(4), self.post[index]):
                reads = self.stock.copy()
                reads[index] = bad
                with self.assertRaises(RuntimeError):
                    self.run_trial(reads)
                self.write.assert_not_called()

    def test_readback_failure_stops_at_first_error(self):
        for i in (0, 1):
            for bad in (None, b"", self.stock[i], bytes([255])*4):
                self.write.reset_mock()
                with self.assertRaisesRegex(RuntimeError, "readback"):
                    self.run_trial(self.stock + self.post[:i] + [bad])
                self.assertEqual(self.write.call_count, i+1)

    def test_verified_pair(self):
        self.run_trial(self.stock + self.post)
        self.assertEqual(self.console.dump_chunk.call_args_list,
                         [mock.call(0x7302af1c, 4), mock.call(0x7302af24, 4)] * 2)
        self.assertEqual(self.write.call_args_list, [
            mock.call("mb 0x7302af1e 0xff", wait=0.05),
            mock.call("mb 0x7302af24 0xff", wait=0.05)])
