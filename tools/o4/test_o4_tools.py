#!/usr/bin/env python3
"""Offline tests for tools/o4 (no pyusb, no device)."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import o4_common as c  # noqa: E402
import o4_recon  # noqa: E402
import o4_safe_restore as sr  # noqa: E402


class TestO4Common(unittest.TestCase):
    def test_payload_shape_and_bounds(self):
        p = c.build_blackbox_payload("foo")
        self.assertEqual(p, b"\x01\x02\x00\x03foo\x00")
        with self.assertRaises(ValueError):
            c.build_blackbox_payload("x" * 255)
        with self.assertRaises(ValueError):
            c.build_blackbox_payload("a\x00b")

    def test_injection_commands_fit_wire_limit(self):
        texts = [
            c.write_boot_adb_client_string(),
            c.verify_boot_adb_client_string(),
            c.run_boot_adb_client_string(),
        ]
        for text in texts:
            self.assertTrue(text.startswith("foo;"), text)
            self.assertLessEqual(len(text.encode()), 254, text)
            self.assertNotIn("\x00", text)
            self.assertLessEqual(len(c.build_blackbox_payload(text)), 259)

    def test_boot_adb_script_contents(self):
        text = c.write_boot_adb_client_string()
        for needle in (
            "service.adb.root 1",
            "sys.usb.config none",
            "sleep 2",
            "rndis,mass_storage,bulk,acm,adb",
            "/data/dji/boot-adb.sh",
        ):
            self.assertIn(needle, text)
        self.assertEqual(c.verify_boot_adb_client_string(),
                         "foo;test -s /data/dji/boot-adb.sh")
        self.assertEqual(c.run_boot_adb_client_string(),
                         "foo;sh /data/dji/boot-adb.sh")

    def test_reply_classification(self):
        self.assertTrue(c.handler_alive(b"\xe8"))
        self.assertTrue(c.handler_alive(b"\x00"))
        self.assertFalse(c.handler_alive(b"\xe0"))
        self.assertFalse(c.handler_alive(b"\xd6"))
        self.assertFalse(c.handler_alive(b""))
        self.assertIn("filtered", c.reply_tag(b"\xd6"))
        self.assertIn("no handler", c.reply_tag(b"\xe0"))
        self.assertEqual(c.reply_tag(b""), "silent")
        self.assertIn("unknown", c.reply_tag(b"\x99\xaa"))

    def test_known_targets_include_air_hosts(self):
        for target in (0x07, 0x1D, 0x1F, 0x28, 0x48, 0x68):
            self.assertIn(target, c.O4_KNOWN_TARGETS)
        self.assertEqual(c.O4_KNOWN_TARGETS[0x07], "network")
        self.assertEqual(c.O4_KNOWN_TARGETS[0x1D], "blackbox")


class TestO4Recon(unittest.TestCase):
    def test_parse_props(self):
        props = o4_recon._parse_props(
            "[ro.product.device]: [e3t_za530]\n"
            "[ro.build.fingerprint]: [Android/foo:9/bar]\n"
            "[ro.boot.serialno]: [SHOULD_NOT_BE_SELECTED]\n"
        )
        self.assertEqual(props["ro.product.device"], "e3t_za530")
        self.assertEqual(props["ro.build.fingerprint"], "Android/foo:9/bar")
        self.assertNotIn("ro.boot.serialno", o4_recon.PROP_KEYS)


class TestO4SafeRestore(unittest.TestCase):
    def test_o4_partition_profile(self):
        self.assertEqual(len(sr.GPT_NAMES), 23)
        self.assertEqual(len(set(sr.GPT_NAMES)), 23)
        for name in ("reserve", "media", "cache", "vendor_2", "system_2"):
            self.assertIn(name, sr.GPT_NAMES)
        for name in ("meta_raw", "upgrade"):
            self.assertNotIn(name, sr.GPT_NAMES)
        self.assertEqual(sr.ALL_PARTS[:2], ["boot0", "boot1"])
        self.assertIn("panic", sr.REHEARSE_SAFE)
        self.assertEqual(sr.PROFILE, "o4-za530")

    def test_device_and_build_guards(self):
        self.assertTrue(sr.o4_profile_ok("e3t_za530"))
        self.assertTrue(sr.o4_profile_ok("e3t_za530_pro"))
        self.assertFalse(sr.o4_profile_ok("e3t_zv902"))
        man = {"device": "e3t_za530", "incremental": "29696"}
        self.assertEqual(sr.device_guard_errors(man, "e3t_za530", "29696"), [])
        errs = sr.device_guard_errors(man, "e3t_za530_pro", "29696")
        self.assertTrue(any("G10" in e for e in errs))
        errs = sr.device_guard_errors(man, "e3t_zv902", "29696")
        self.assertTrue(any("G10" in e for e in errs))
        errs = sr.device_guard_errors(man, "e3t_za530", "32056")
        self.assertTrue(any("G11" in e for e in errs))
        self.assertEqual(sr.device_guard_errors(
            man, "e3t_za530_pro", "32056",
            allow_different_device=True, allow_build_mismatch=True), [])

    def test_selftest(self):
        self.assertEqual(sr.cmd_selftest(None), 0)


if __name__ == "__main__":
    unittest.main()
