#!/usr/bin/env python3
"""Offline unit tests for sdr/s2_ap_bringup.py variant staging and preflight checks."""

from __future__ import annotations

import base64
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import s2_ap_bringup as bringup


class S2ApBringupTests(unittest.TestCase):
    def test_build_stages_default_preserves_stages(self) -> None:
        stages = bringup.build_stages(None)
        self.assertEqual(stages, bringup.STAGES)
        self.assertEqual(len(stages), 12)

    def test_build_stages_variant_redirects_only_seven_modem_files(self) -> None:
        stages = bringup.build_stages("za530_pro")
        stage_map = dict(stages)

        expected_redirected = {
            "modem-sparrow-scp": "/vendor/modem_firmware/sparrow2/za530_pro/scp.img",
            "modem-sparrow-pwr": "/vendor/modem_firmware/sparrow2/za530_pro/pwr.bin",
            "modem-sparrow-ipc": "/vendor/modem_firmware/sparrow2/za530_pro/ipc.bin",
            "modem-sparrow-dsp": "/vendor/modem_firmware/sparrow2/za530_pro/dsp.img",
            "modem-sparrow-l1c": "/vendor/modem_firmware/sparrow2/za530_pro/l1c.img",
            "modem-sparrow-cp": "/vendor/modem_firmware/sparrow2/za530_pro/cp.img",
            "modem-sparrow-ap": "/vendor/modem_firmware/sparrow2/za530_pro/ap.img",
        }
        for part, path in expected_redirected.items():
            self.assertEqual(stage_map[part], path)

        expected_unchanged = {
            "modem-pub_key": "/vendor/modem_firmware/sparrow2/bootarea.img",
            "modem-sparrow-info": "/cali/sdr/nvram/share_info.bin",
            "modem-sparrow-amt": "/cali/sdr/nvram/amt.bin",
            "modem-sparrow-cpnvram": "/cali/sdr/nvram/cp_nvram.bin",
            "modem-sparrow-rfnvram": "/cali/sdr/nvram/rf_nvram.bin",
        }
        for part, path in expected_unchanged.items():
            self.assertEqual(stage_map[part], path)

        self.assertEqual(
            bringup.stage_path(stages, "modem-sparrow-dsp"),
            "/vendor/modem_firmware/sparrow2/za530_pro/dsp.img",
        )

    def test_validate_variant_name_rejects_traversal_and_junk(self) -> None:
        self.assertEqual(bringup.validate_variant_name("za530_pro"), "za530_pro")
        for bad in ("../za530_pro", "za530_pro/foo", "foo;id", ""):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    bringup.validate_variant_name(bad)
                with self.assertRaises(ValueError):
                    bringup.build_stages(bad)

    def test_parse_image_meta(self) -> None:
        out = "SIZE=309600\nMD5=c97174e7fe564434347fdd6760cac6c2  /vendor/modem_firmware/sparrow2/ap.img\n"
        self.assertEqual(
            bringup.parse_image_meta(out),
            (309600, "c97174e7fe564434347fdd6760cac6c2"),
        )
        spaced = "SIZE=  317344 \nMD5=A55DB1CCF6DA3F57EC245CC937342BC3  /vendor/modem_firmware/sparrow2/ap.img\n"
        self.assertEqual(
            bringup.parse_image_meta(spaced),
            (317344, "a55db1ccf6da3f57ec245cc937342bc3"),
        )
        self.assertEqual(bringup.parse_image_meta(""), (None, None))
        self.assertEqual(bringup.parse_image_meta("missing\n"), (None, None))

    def test_evaluate_modem_preflight_passes_matching_profiles(self) -> None:
        ok_g3, msg_g3 = bringup.evaluate_modem_preflight(
            product="e3t_zv902",
            variant=None,
            pigeon_type="za530_pro",
            ap_size=317344,
            ap_md5="dad12b884cd51a94b948b953020ba3fe",
            l1c_size=644736,
            l1c_md5="00f2f8500898421f0cd0f6998d53c40a",
        )
        self.assertTrue(ok_g3)
        self.assertIn("pigeon_current_type=za530_pro", msg_g3)
        self.assertIn("317344B", msg_g3)

        ok_n3, msg_n3 = bringup.evaluate_modem_preflight(
            product="e3t_zv300",
            variant=None,
            pigeon_type="wa520",
            ap_size=298688,
            ap_md5="0123456789abcdef0123456789abcdef",
            l1c_size=547616,
            l1c_md5="fedcba9876543210fedcba9876543210",
        )
        self.assertTrue(ok_n3)
        self.assertIn("298688B", msg_n3)

    def test_evaluate_modem_preflight_mismatch_with_and_without_hint(self) -> None:
        ok, msg = bringup.evaluate_modem_preflight(
            product="e3t_zv902",
            variant=None,
            pigeon_type="wm1695",
            ap_size=309600,
            ap_md5="c97174e7fe564434347fdd6760cac6c2",
            l1c_size=597856,
            l1c_md5="cf525b11593688fd3c2aa5c5393dd1c0",
            za530_pro_ap_size=317344,
        )
        self.assertFalse(ok)
        self.assertIn("309600B", msg)
        self.assertIn("317344B", msg)
        self.assertIn("--variant za530_pro", msg)

        ok_no_hint, msg_no_hint = bringup.evaluate_modem_preflight(
            product="e3t_zv902",
            variant=None,
            pigeon_type="wm1695",
            ap_size=309600,
            ap_md5="c97174e7fe564434347fdd6760cac6c2",
            l1c_size=597856,
            l1c_md5="cf525b11593688fd3c2aa5c5393dd1c0",
            za530_pro_ap_size=None,
        )
        self.assertFalse(ok_no_hint)
        self.assertNotIn("--variant za530_pro", msg_no_hint)

    def test_evaluate_modem_preflight_force_mismatch(self) -> None:
        ok, msg = bringup.evaluate_modem_preflight(
            product="e3t_zv902",
            variant=None,
            pigeon_type="wm1695",
            ap_size=309600,
            ap_md5="c97174e7fe564434347fdd6760cac6c2",
            l1c_size=597856,
            l1c_md5="cf525b11593688fd3c2aa5c5393dd1c0",
            za530_pro_ap_size=317344,
            force_mismatch=True,
        )
        self.assertTrue(ok)
        self.assertTrue(msg.startswith("WARNING (forced): "))

    def test_parse_args_flags(self) -> None:
        args_default = bringup.parse_args([])
        self.assertEqual(args_default.stage_dir, "/data/local/tmp")

        args = bringup.parse_args(
            [
                "--variant",
                "za530_pro",
                "--stage-dir",
                "/data/local/odji",
                "--dry-run",
                "--allow-size-mismatch",
                "--product",
                "e3t_zv902",
            ]
        )
        self.assertEqual(args.variant, "za530_pro")
        self.assertEqual(args.stage_dir, "/data/local/odji")
        self.assertTrue(args.dry_run)
        self.assertTrue(args.allow_size_mismatch)
        self.assertEqual(args.product, "e3t_zv902")

    def test_validate_stage_dir_and_build_stage_paths(self) -> None:
        self.assertEqual(bringup.validate_stage_dir("/data/local/tmp"), "/data/local/tmp")
        self.assertEqual(bringup.validate_stage_dir("/data/local/odji/"), "/data/local/odji")
        self.assertEqual(
            bringup.build_stage_paths("/data/local/odji/"),
            {
                "dir": "/data/local/odji",
                "die_probe": "/data/local/odji/die_probe",
                "hook_bin": "/data/local/odji/s2_ap_hook.bin",
                "usb3_ctl": "/data/local/odji/s2_usb3_ctl",
            },
        )
        for bad in ("/", "relative/path", "/data/../etc", "/data/local/odji;id", ""):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    bringup.validate_stage_dir(bad)

    def test_push_via_shell_b64_streams_exact_bytes(self) -> None:
        payload = b"\x7fELF\x00\x01\x02hello-sparrow2\xff"
        with tempfile.NamedTemporaryFile(delete=False) as tf:
            tf.write(payload)
            local = Path(tf.name)
        try:
            with mock.patch("subprocess.run") as run_mock:
                bringup.push_via_shell_b64("4", local, "/data/local/odji/s2_ap_hook.bin")
            run_mock.assert_called_once()
            cmd = run_mock.call_args.args[0]
            self.assertEqual(cmd[:4], ["adb", "-t", "4", "shell"])
            self.assertEqual(
                cmd[4],
                "mkdir -p /data/local/odji && base64 -d > /data/local/odji/s2_ap_hook.bin",
            )
            sent_input = run_mock.call_args.kwargs["input"]
            self.assertEqual(base64.b64decode(sent_input), payload)
            self.assertTrue(run_mock.call_args.kwargs["check"])
        finally:
            local.unlink(missing_ok=True)

    def test_n3_1000_profile_metadata_and_selection(self) -> None:
        prof = bringup.PROFILES["e3t_zv300_1000"]
        self.assertEqual(prof["hook_bin"], bringup.ROOT / "s2_ap_hook_n3_1000.bin")
        self.assertEqual(prof["omc_check_addr"], 0x89C)
        self.assertEqual(prof["omc_slot"], 0x8A0)
        self.assertEqual(prof["expected_omc"], "00022d91")
        self.assertEqual(prof["expected_ap_size"], 317344)
        self.assertEqual(prof["expected_l1c_size"], 647072)
        self.assertEqual(prof["expected_ap_md5"], "9c06b4b14ab9c16457282adfa83f15cf")
        self.assertEqual(prof["expected_l1c_md5"], "ceb95f5db98fdb40628295b1e0ab5659")
        self.assertEqual(prof["l1c_band4_check"], 0x71047430)

        patches = dict(prof["l1c_band4_patches"])
        self.assertEqual(len(patches), 8)
        for addr in patches:
            self.assertEqual(addr % 4, 0)
        self.assertEqual(patches[0x71047430], 0x0ADF08EC)
        self.assertEqual(patches[0x71047434], 0x00537924)
        self.assertEqual(patches[0x710497A0], 0x000008EC)
        self.assertEqual(patches[0x710497B0], 0x01F40000)
        self.assertEqual(patches[0x710497B4], 0x02270000)

        # N3 1000 is selected by its immutable radio image sizes.
        self.assertIs(
            bringup.select_profile("e3t_zv300", ap_size=317344, l1c_size=647072),
            prof,
        )
        self.assertIs(bringup.select_profile("e3t_zv300"), bringup.PROFILES["e3t_zv300"])
        self.assertIs(
            bringup.select_profile("e3t_zv300", ap_size=298688, l1c_size=547616),
            bringup.PROFILES["e3t_zv300"],
        )

        ok, msg = bringup.evaluate_modem_preflight(
            product="e3t_zv300",
            variant=None,
            pigeon_type="za530_lite",
            ap_size=317344,
            ap_md5=prof["expected_ap_md5"],
            l1c_size=647072,
            l1c_md5=prof["expected_l1c_md5"],
            expected_ap_size=prof["expected_ap_size"],
        )
        self.assertTrue(ok)
        self.assertIn("317344B", msg)
        ok_bad, _ = bringup.evaluate_modem_preflight(
            product="e3t_zv300",
            variant=None,
            pigeon_type="za530_lite",
            ap_size=298688,
            ap_md5="0123456789abcdef0123456789abcdef",
            l1c_size=547616,
            l1c_md5="fedcba9876543210fedcba9876543210",
            expected_ap_size=prof["expected_ap_size"],
        )
        self.assertFalse(ok_bad)

    def test_n3_1300_profile_metadata_and_selection(self) -> None:
        prof = bringup.PROFILES["e3t_zv300_1300"]
        self.assertEqual(prof["hook_bin"], bringup.ROOT / "s2_ap_hook_n3_1000.bin")
        self.assertEqual(prof["omc_check_addr"], 0x89C)
        self.assertEqual(prof["omc_slot"], 0x8A0)
        self.assertEqual(prof["expected_omc"], "00022d91")
        self.assertEqual(prof["expected_ap_size"], 317344)
        self.assertEqual(prof["expected_l1c_size"], 647072)
        self.assertEqual(prof["expected_ap_md5"], "fd48d1548bf3c4db636fd6114f100e86")
        self.assertEqual(prof["expected_l1c_md5"], "1d3c9e2b2aaa2ddb7c53164fa2484ab8")
        self.assertEqual(prof["l1c_band4_check"], 0x71047430)
        self.assertEqual(dict(prof["l1c_band4_patches"]),
                         dict(bringup.PROFILES["e3t_zv300_1000"]["l1c_band4_patches"]))

        self.assertIs(
            bringup.select_profile(
                "e3t_zv300", ap_size=317344, l1c_size=647072,
                ap_md5=prof["expected_ap_md5"], l1c_md5=prof["expected_l1c_md5"],
            ),
            prof,
        )
        self.assertIs(
            bringup.select_profile(
                "e3t_zv300", ap_size=317344, l1c_size=647072,
                ap_md5=bringup.PROFILES["e3t_zv300_1000"]["expected_ap_md5"],
                l1c_md5=bringup.PROFILES["e3t_zv300_1000"]["expected_l1c_md5"],
            ),
            bringup.PROFILES["e3t_zv300_1000"],
        )
        # Missing md5 metadata keeps the historical size-based fallback.
        self.assertIs(
            bringup.select_profile("e3t_zv300", ap_size=317344, l1c_size=647072),
            bringup.PROFILES["e3t_zv300_1000"],
        )

    def test_push_device_file_routing_and_fallback(self) -> None:
        local = Path("/tmp/dummy.bin")
        with mock.patch.object(bringup, "push_via_shell_b64") as b64_mock, mock.patch(
            "subprocess.run"
        ) as run_mock:
            bringup.push_device_file("4", local, "/data/local/odji/s2_usb3_ctl")
            run_mock.assert_not_called()
            b64_mock.assert_called_once_with("4", local, "/data/local/odji/s2_usb3_ctl")

        with mock.patch.object(bringup, "push_via_shell_b64") as b64_mock, mock.patch(
            "subprocess.run", side_effect=subprocess.CalledProcessError(1, "adb")
        ) as run_mock:
            bringup.push_device_file("4", local, "/data/local/tmp/s2_usb3_ctl")
            run_mock.assert_called_once_with(
                ["adb", "-t", "4", "push", str(local), "/data/local/tmp/s2_usb3_ctl"],
                check=True,
            )
            b64_mock.assert_called_once_with("4", local, "/data/local/tmp/s2_usb3_ctl")

        with mock.patch.object(bringup, "push_via_shell_b64") as b64_mock, mock.patch(
            "subprocess.run"
        ) as run_mock:
            bringup.push_device_file("4", local, "/data/local/tmp/s2_usb3_ctl")
            run_mock.assert_called_once()
            b64_mock.assert_not_called()


if __name__ == "__main__":
    unittest.main()
