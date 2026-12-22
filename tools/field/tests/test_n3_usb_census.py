"""Host tests for the read-only N3 USB/OTG census tool (no hardware)."""
from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT / "field") not in sys.path:
    sys.path.insert(0, str(ROOT / "field"))

import n3_usb_census as census  # noqa: E402


class SourcePolicyTests(unittest.TestCase):
    def test_checks_are_unique_and_named(self):
        names = [name for name, _ in census.READ_ONLY_CHECKS]
        self.assertEqual(len(names), len(set(names)))
        self.assertIn("typec0", names)
        self.assertIn("usb_driver_bindings", names)
        self.assertIn("dt_usb", names)

    def test_every_shell_check_is_read_only(self):
        forbidden = (
            "write", "setprop", "mount", "umount", "insmod", "rmmod",
            "modprobe", "reboot", "kexec", "dd ", "tee ", "touch ", "mkdir ",
            "rmdir ", "chmod ", "chown ", "kill ", "sysctl", "reboot",
            "start ", "stop ", "/sys/kernel/debug", "dmesg", "/dev/mem",
            "/dev/block",
        )
        for name, command in census.READ_ONLY_CHECKS:
            with self.subTest(name=name):
                self.assertNotIn(">", command, "no output redirection in device checks")
                self.assertNotIn("<", command, "no input redirection in device checks")
                for token in forbidden:
                    self.assertNotIn(token, command.lower())
                # Every file operation must be a read query, not an attribute write.
                self.assertNotRegex(command, r"(?m)(^|[;&|]\s*)(cp|mv|rm|ln|sed|awk)\b")

    def test_no_mutating_sysfs_attributes_are_written(self):
        combined = "\n".join(command for _, command in census.READ_ONLY_CHECKS)
        self.assertNotRegex(combined, r"(?i)>\s*/sys/")
        for attr in ("vbus_state", "reset_state", "cclogic_irq_state", "otg_state"):
            # The census only cats these attributes.
            self.assertIn(attr, combined)
            self.assertNotRegex(combined, rf"echo[^\n]*{attr}")


class ParserTests(unittest.TestCase):
    def setUp(self):
        self.raw = {
            "identity": {"rc": 0, "stdout": (
                "id=uid=0(root) context=u:r:su:s0\n"
                "boot_id=1f995947-test\n"
                "kernel=Linux localhost 5.4.123-rt59-test aarch64\n"
                "crash_counter=0\nwipe_counter=0\nslot_switched=unrd_get_length failed\n"
            ), "stderr": ""},
            "props": {"rc": 0, "stdout": (
                "ro.product.device=e3t_zv300\n"
                "ro.build.version.incremental=29024\n"
                "ro.boot.selinux=enforcing\n"
                "sys.usb.config=rndis,mass_storage,bulk,acm,adb\n"
            ), "stderr": ""},
            "typec_nodes": {"rc": 0, "stdout": "typec_usb_0\n", "stderr": ""},
            "typec0": {"rc": 0, "stdout": (
                "otg_state=3\notg_state_str=peripheral\nattach_state=as_ufp\n"
                "vbus_state=1\ncclogic_irq_state=0\nreset_state=0\n"
                "waiting_for_supplier=0\n"
            ), "stderr": ""},
            "udc": {"rc": 0, "stdout": (
                "f9100000.usb\tstate=configured\tfunction=g1\tspeed=high-speed\t"
                "max=super-speed\tselfpowered=1\totg=0\tperipheral=0\n"
            ), "stderr": ""},
            "platform_drivers": {"rc": 0, "stdout": (
                "f9100000.usb=dwc3\nf9000000.usb=dwc3\n"
                "f910c000.typecotg=typec-dji-otg\nxhci-hcd.0.auto=xhci-hcd\n"
            ), "stderr": ""},
            "usb_drivers": {"rc": 0, "stdout": "cdc_acm\ncdc_ether\nrndis_host\nuvcvideo\n", "stderr": ""},
            "usb_driver_bindings": {"rc": 0, "stdout": (
                "cdc_acm:\ncdc_ether:\nrndis_host:\nuvcvideo:module,\n"
                "usbfs:2-1:1.4,2-1:1.7,module,\n"
            ), "stderr": ""},
            "modules_present": {"rc": 0, "stdout": "uvcvideo=present\nusbcore=present\n", "stderr": ""},
            "usb_devices": {"rc": 0, "stdout": (
                "2-1\tid=2ca3:1020\tproduct=C5\tspeed=5000\tdriver=usb\n"
                "usb1\tid=1d6b:0002\tproduct=xHCI Host Controller\tspeed=480\tdriver=usb\n"
            ), "stderr": ""},
            "video4linux": {"rc": 0, "stdout": (
                "video1\tname=vdev<rin>\tdev=81:0\n"
                "video2\tname=vdev<bout0>\tdev=81:1\n"
            ), "stderr": ""},
            "dev_nodes": {"rc": 0, "stdout": "crw------- 1 root root 10, 223 1970-01-01 01:00 /dev/uinput\n", "stderr": ""},
            "net": {"rc": 0, "stdout": "lo\tdriver=.\nrndis0\tdriver=\n", "stderr": ""},
            "regulators": {"rc": 0, "stdout": (
                "regulator.1\tname=apsd-vdd\tstate=enabled\tmicrovolts=3300000\n"
                "regulator.7\tname=vbus5v0_typec\tstate=disabled\tmicrovolts=5000000\n"
            ), "stderr": ""},
            "power_supply": {"rc": 0, "stdout": "", "stderr": ""},
            "extcon": {"rc": 0, "stdout": "", "stderr": ""},
            "markers": {"rc": 0, "stdout": (
                "/data/usb_debug=present\n/data/sysmode/ac103_disable_shutdown=present\n"
                "/data/dji/perma_off=absent\n"
            ), "stderr": ""},
            "dt_usb": {"rc": 0, "stdout": (
                "usb@f9100000\tstatus=okay\tdr_mode=otg\tcompatible=synopsys,dwc3 \n"
                "usb@f9000000\tstatus=okay\tdr_mode=host\tcompatible=synopsys,dwc3 \n"
                "typecotg@f910c000\tstatus=okay\tdr_mode=\tcompatible=dji,typec-otg \n"
            ), "stderr": ""},
        }

    def test_parses_live_shape(self):
        parsed = census.parse_outputs(self.raw)
        self.assertEqual(parsed["schema"], 1)
        self.assertTrue(parsed["read_only"])
        self.assertEqual(parsed["identity"]["boot_id"], "1f995947-test")
        self.assertEqual(parsed["typec_usb_0"]["otg_state"], 3)
        self.assertEqual(parsed["typec_usb_0"]["otg_state_str"], "peripheral")
        self.assertEqual(parsed["typec_usb_0"]["vbus_state"], 1)
        self.assertEqual(parsed["udc"]["f9100000.usb"]["state"], "configured")
        self.assertEqual(parsed["platform_drivers"]["f910c000.typecotg"], "typec-dji-otg")
        self.assertEqual(parsed["usb_driver_bindings"]["uvcvideo"], [])
        self.assertEqual(parsed["usb_driver_bindings"]["usbfs"], ["2-1:1.4", "2-1:1.7"])
        self.assertEqual(parsed["usb_devices"][0]["id"], "2ca3:1020")
        self.assertEqual(parsed["video4linux"]["video1"]["name"], "vdev<rin>")
        self.assertEqual(parsed["net"], {"lo": "", "rndis0": ""})
        self.assertEqual(parsed["regulators"]["regulator.7"]["name"], "vbus5v0_typec")
        self.assertTrue(parsed["markers"]["/data/usb_debug"])
        self.assertFalse(parsed["markers"]["/data/dji/perma_off"])
        self.assertEqual(parsed["dt_usb"]["usb@f9100000"]["dr_mode"], "otg")
        self.assertEqual(parsed["dt_usb"]["usb@f9000000"]["dr_mode"], "host")
        self.assertEqual(parsed["check_errors"], {})

    def test_records_optional_check_errors_without_failing(self):
        raw = dict(self.raw)
        raw["dev_nodes"] = {"rc": 1, "stdout": "", "stderr": "permission denied"}
        parsed = census.parse_outputs(raw)
        self.assertEqual(parsed["check_errors"]["dev_nodes"]["rc"], 1)
        self.assertIn("permission denied", parsed["check_errors"]["dev_nodes"]["stderr"])

    def test_host_mode_bindings_shape(self):
        raw = dict(self.raw)
        raw["typec0"] = {"rc": 0, "stdout": (
            "otg_state=9\notg_state_str=host\nattach_state=as_dfp\nvbus_state=1\n"
        ), "stderr": ""}
        raw["usb_driver_bindings"] = {"rc": 0, "stdout": (
            "cdc_acm:3-1:1.0,3-1:1.1,\ncdc_ether:3-1:1.2,3-1:1.3,\n"
            "rndis_host:3-1:1.2,3-1:1.3,\nuvcvideo:\n"
        ), "stderr": ""}
        raw["net"] = {"rc": 0, "stdout": "lo\tdriver=.\nrndis0\tdriver=\nusb0\tdriver=\n", "stderr": ""}
        parsed = census.parse_outputs(raw)
        self.assertEqual(parsed["typec_usb_0"]["otg_state"], 9)
        self.assertEqual(parsed["usb_driver_bindings"]["cdc_acm"], ["3-1:1.0", "3-1:1.1"])
        self.assertEqual(parsed["usb_driver_bindings"]["cdc_ether"], ["3-1:1.2", "3-1:1.3"])
        self.assertEqual(parsed["usb_driver_bindings"]["rndis_host"], ["3-1:1.2", "3-1:1.3"])
        self.assertEqual(parsed["net"]["usb0"], "")


class CollectionTests(unittest.TestCase):
    def test_collect_runs_every_check_and_adds_metadata(self):
        seen = []

        def fake_runner(command: str):
            seen.append(command)
            if "boot_id" in command:
                return 0, "id=uid=0(root)\nboot_id=test\n", ""
            return 0, "", ""

        result = census.collect("adb", "serial1", runner=fake_runner)
        self.assertEqual(len(seen), len(census.READ_ONLY_CHECKS))
        self.assertEqual(result["adb"], "adb")
        self.assertEqual(result["serial"], "serial1")
        self.assertEqual(result["identity"]["boot_id"], "test")

    def test_collect_aborts_when_identity_fails(self):
        def fake_runner(_command: str):
            return 255, "", "adb: device not found"

        with self.assertRaises(RuntimeError) as ctx:
            census.collect("adb", None, runner=fake_runner)
        self.assertIn("device not found", str(ctx.exception))

    def test_selftest(self):
        self.assertEqual(census.selftest(), 0)


if __name__ == "__main__":
    unittest.main()
