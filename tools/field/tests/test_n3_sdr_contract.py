"""Host contract checks for the Phase 5 SDR TX/RX, pool and daemon boundaries."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
if str(ROOT / "sdr") not in sys.path:
    sys.path.insert(0, str(ROOT / "sdr"))

import s2_ap_bringup as bringup  # noqa: E402


class SdrSourceContractTests(unittest.TestCase):
    def test_daemon_async_is_opt_in_adapter(self):
        source = (ROOT / "sdr/s2_sdr_daemon.c").read_text(encoding="utf-8")
        adapter = (ROOT / "sdr/usb_async.c").read_text(encoding="utf-8")
        self.assertIn("USBDEVFS_BULK", source)
        self.assertIn("bulk_xfer", source)
        self.assertIn("#include \"usb_async.h\"", source)
        self.assertIn("usb_async_config_init(&g_usb_async_cfg)", source)
        self.assertIn("streq(argv[i], \"--usb-async\")", source)
        self.assertIn("g_usb_async_cfg.enabled && usb_async_cmd_supported(cmd, rsp->len)", source)
        self.assertIn("bulk_read_exact(fd, (u8 *)payload, rsp->len, tmo)", source)
        self.assertIn("s2_sdr_daemon: usb_async enabled chunk=", source)
        self.assertIn("usb_async=1\\n", source)
        self.assertIn("usb_async_reset()", source)
        self.assertIn("usb_async_poisoned()", source)
        self.assertIn("ua_poisoned", adapter)
        self.assertIn("usb_async_reset", adapter)
        self.assertIn("usb_async_poisoned", adapter)
        # usbfs URB ioctls/cookies live in the adapter, never in the daemon directly.
        for token in ("USBDEVFS_SUBMITURB", "USBDEVFS_REAPURBNDELAY", "usb_bulk_stream"):
            self.assertNotIn(token, source)
        for token in ("UA_USBDEVFS_SUBMITURB", "UA_USBDEVFS_REAPURBNDELAY",
                      "UA_USBDEVFS_DISCARDURB", "usb_bulk_stream"):
            self.assertIn(token, adapter)
        # Adapter/daemon must not touch block devices or kernel internals.
        for forbidden in ("mmcblk0boot", "rpmb", "kernel_write",
                          "ioremap", "call_usermodehelper"):
            self.assertNotIn(forbidden, source)
            self.assertNotIn(forbidden, adapter)

    def test_pool_widen_defaults_and_bounds(self):
        hook = (ROOT / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        self.assertIn("#define ODJI_USB_POOL_WIDEN 0", hook)
        self.assertIn("#define ODJI_USB_POOL_NODE 16384u", hook)
        self.assertIn("#define ODJI_POOL_MAGIC      0x0d1b0001u", hook)
        self.assertIn(
            "if (size < 0x1000u || size > ODJI_USB_POOL_NODE || (size & 0x1ffu)) return 6;",
            hook,
        )

    def test_tx_rx_write_guard_stays_stable(self):
        hook = (ROOT / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        guard = (ROOT / "sdr/s2_write_guard.h").read_text(encoding="utf-8")
        self.assertNotIn("ODJI_TX_ENABLE", hook)
        # TX and RX are both built in: TXDFE is not blocked by the write guard.
        self.assertIn('"s2_write_guard.h"', hook)
        self.assertIn("odji_is_write_forbidden(addr)", hook)
        self.assertIn("odji_is_write_forbidden(a)", hook)
        self.assertNotIn("static int is_write_forbidden", hook)
        # The pure guard header has no target conditionals or MMIO.
        self.assertNotIn("#if defined", guard)
        self.assertNotIn("TARGET_G3", guard)
        self.assertNotIn("REG32", guard)
        self.assertNotIn("0x52080000u", guard.split("static inline int odji_is_write_forbidden", 1)[1])
        self.assertNotIn("0x520a0000u", guard.split("static inline int odji_is_write_forbidden", 1)[1])
        # CP/TX core release stays guarded in every build.
        self.assertIn("0x50013150u", guard)
        self.assertIn("0x50013160u", guard)
        body = guard.split("static inline int odji_is_write_forbidden", 1)[1].split("\n}", 1)[0]
        self.assertIn("ODJI_CP_TX_RELEASE_FIRST", body)
        self.assertIn("ODJI_CP_TX_RELEASE_END", body)
        build = (ROOT / "sdr/build.sh").read_text(encoding="utf-8")
        self.assertNotIn("ODJI_TX_ENABLE", build)
        self.assertNotIn("s2_ap_hook_tx.bin", build)
        self.assertIn("s2_ap_hook_pool.bin", build)
        # All three default hook targets compile the same guarded source.
        for macro, bin_name in (("", "s2_ap_hook.bin"),
                                ("-DTARGET_G3_1400", "s2_ap_hook_g3.bin"),
                                ("-DTARGET_G3_WM1695", "s2_ap_hook_g3_wm1695.bin")):
            self.assertIn(bin_name, build)
            self.assertIn("s2_ap_hook.c", build)
            if macro:
                self.assertIn(macro, build)
        # No live TX trigger/descriptor command has been added to the hook.
        self.assertNotIn("CMD_TX", hook)
        self.assertNotIn("0x52081000u", hook)
        self.assertIn("test_tx_guard.c", build)

    def test_capture_diag_wiring_is_observability_only(self):
        source = (ROOT / "sdr/s2_sdr_daemon.c").read_text(encoding="utf-8")
        helper = (ROOT / "sdr/capture_diag.h").read_text(encoding="utf-8")
        contract = (ROOT / "sdr/build.sh").read_text(encoding="utf-8")
        self.assertIn('#include "capture_diag.h"', source)
        self.assertIn("static struct odji_capture_counts g_capture_counts;", source)
        self.assertIn(
            "odji_capture_account(&g_capture_counts, cmd, a1, rsp->len);\n"
            "    return 0;",
            source,
        )
        for key in ("captures_ok", "captures_short", "captures_empty"):
            self.assertIn(f'"{key}="', source)
        self.assertIn("odji_capture_classify", helper)
        self.assertIn("ODJI_CAPTURE_CMD_IQ_CAPTURE 5u", helper)
        self.assertIn("0x00078000u", helper)
        self.assertIn("test_capture_diag.c", contract)
        workflow = (ROOT / ".github/workflows/test.yml").read_text(encoding="utf-8")
        self.assertIn("test_capture_diag.c", workflow)
        self.assertIn("test_tx_guard.c", workflow)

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

    def test_bench_async_and_daemon_adapter_sources(self):
        ctl = (ROOT / "sdr/s2_usb3_ctl.c").read_text(encoding="utf-8")
        build = (ROOT / "sdr/build.sh").read_text(encoding="utf-8")
        self.assertIn("bench-async", ctl)
        self.assertIn("USBDEVFS_SUBMITURB", ctl)
        self.assertIn("CMD_USB_POOL", ctl)
        self.assertIn("0x0d1b0001u", ctl)
        self.assertIn("streamraw", ctl)
        self.assertIn("usb_bulk.c usb_async.c", build)
        self.assertIn("test_usb_async.c", build)

    def test_n3_dcache_daemon_route(self):
        source = (ROOT / "sdr/s2_sdr_daemon.c").read_text(encoding="utf-8")
        self.assertIn("static u32             g_m7c_flag = 0x02000000u;", source)
        self.assertIn("static u32             g_m7c_flag = 0;", source)
        self.assertIn("u32 cache = g_m7c_flag;", source)
        self.assertIn("rsp->status == 0xe0000005u", source)
        self.assertIn('"m7_dcache="', source)
        self.assertIn('"m7_dcache_fallbacks="', source)
        self.assertIn("g_m7c_fallbacks++;", source)


if __name__ == "__main__":
    unittest.main()
