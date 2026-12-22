"""Host contract checks for the Phase 5 SDR receive-only/pool/daemon boundaries."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
if str(ROOT / "sdr") not in sys.path:
    sys.path.insert(0, str(ROOT / "sdr"))

import s2_ap_bringup as bringup  # noqa: E402


class SdrSourceContractTests(unittest.TestCase):
    def test_daemon_is_still_synchronous(self):
        source = (ROOT / "sdr/s2_sdr_daemon.c").read_text(encoding="utf-8")
        self.assertIn("USBDEVFS_BULK", source)
        self.assertIn("bulk_xfer", source)
        # Phase 5.1 baseline: daemon has no depth-N async path yet.
        for token in ("USBDEVFS_SUBMITURB", "USBDEVFS_REAPURBNDELAY", "usb_bulk_stream"):
            self.assertNotIn(token, source)

    def test_pool_widen_defaults_and_bounds(self):
        hook = (ROOT / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        self.assertIn("#define ODJI_USB_POOL_WIDEN 0", hook)
        self.assertIn("#define ODJI_USB_POOL_NODE 16384u", hook)
        self.assertIn("#define ODJI_POOL_MAGIC      0x0d1b0001u", hook)
        self.assertIn(
            "if (size < 0x1000u || size > ODJI_USB_POOL_NODE || (size & 0x1ffu)) return 6;",
            hook,
        )

    def test_receive_only_guards_stay_default(self):
        hook = (ROOT / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        self.assertIn("#ifdef ODJI_TX_ENABLE", hook)
        self.assertIn("0x52080000u", hook)
        self.assertIn("0x520a0000u", hook)
        self.assertIn("0x50013150u", hook)
        self.assertIn("0x50013160u", hook)
        build = (ROOT / "sdr/build.sh").read_text(encoding="utf-8")
        # TX image is opt-in; the default build path must not set -DODJI_TX_ENABLE
        # outside the guarded ODJI_TX_ENABLE block.
        self.assertIn('if [ -n "${ODJI_TX_ENABLE:-}" ]', build)
        self.assertIn("s2_ap_hook_pool.bin", build)

    def test_n3_size_mismatch_gate(self):
        self.assertEqual(bringup.EXPECTED_AP_SIZES["e3t_zv300"], 298688)
        args = bringup.parse_args(["--allow-size-mismatch"])
        self.assertTrue(args.allow_size_mismatch)
        # Live N3 2026-12-22 za530_lite ap.img is 330,848 B, requiring the override.
        ok, msg = bringup.evaluate_modem_preflight(
            product="e3t_zv300",
            variant=None,
            pigeon_type="wa520",
            ap_size=330848,
            ap_md5="00" * 16,
            l1c_size=547616,
            l1c_md5="11" * 16,
        )
        self.assertFalse(ok)
        self.assertIn("--allow-size-mismatch", msg)

    def test_bench_async_lives_only_in_ctl(self):
        ctl = (ROOT / "sdr/s2_usb3_ctl.c").read_text(encoding="utf-8")
        self.assertIn("bench-async", ctl)
        self.assertIn("USBDEVFS_SUBMITURB", ctl)
        self.assertIn("CMD_USB_POOL", ctl)
        self.assertIn("0x0d1b0001u", ctl)
        self.assertIn("streamraw", ctl)


if __name__ == "__main__":
    unittest.main()
