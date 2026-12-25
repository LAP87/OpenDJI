"""Offline tests for tools/root/vendor_push.py transport and stage fallback."""
from __future__ import annotations

import base64
import contextlib
import io
import os
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import vendor_push as vp  # noqa: E402


def result(stdout="", stderr="", returncode=0):
    return types.SimpleNamespace(stdout=stdout, stderr=stderr,
                                 returncode=returncode)


class TransportSelection(unittest.TestCase):
    def test_auto_prefers_rce_then_falls_back_to_sys_perf(self):
        with mock.patch.object(vp, "_rce_available",
                               return_value=(True, "ok")):
            self.assertEqual(vp.select_transport("auto", "SER"), "rce")
        with mock.patch.object(vp, "_rce_available",
                               return_value=(False, "19/31 closed")), \
                mock.patch.object(vp, "_sys_perf_ready",
                                  return_value=(True, "hooks")):
            self.assertEqual(vp.select_transport("auto", "SER"), "sys_perf")

    def test_auto_reports_both_transports_unavailable(self):
        with mock.patch.object(vp, "_rce_available",
                               return_value=(False, "19/31 closed")), \
                mock.patch.object(vp, "_sys_perf_ready",
                                  return_value=(False, "no hooks")):
            with self.assertRaises(SystemExit) as cm:
                vp.select_transport("auto")
        self.assertIn("19/31 closed", str(cm.exception))
        self.assertIn("no hooks", str(cm.exception))

    def test_explicit_transport_must_be_available(self):
        with mock.patch.object(vp, "_rce_available",
                               return_value=(False, "19/31 closed")):
            with self.assertRaises(SystemExit):
                vp.select_transport("rce")
        with mock.patch.object(vp, "_sys_perf_ready",
                               return_value=(False, "no hooks")):
            with self.assertRaises(SystemExit):
                vp.select_transport("sys_perf")
        with self.assertRaises(SystemExit):
            vp.select_transport("dcs")

    def test_rce_available_checks_payload_not_just_rc(self):
        with mock.patch.object(vp, "rce_cmd", return_value=(0, "\x00", "")):
            self.assertTrue(vp._rce_available()[0])
        with mock.patch.object(vp, "rce_cmd", return_value=(0, "\xe0", "")):
            ok, detail = vp._rce_available()
        self.assertFalse(ok)
        self.assertIn("closed/moved", detail)


class Probe(unittest.TestCase):
    def _probe(self, rce_ok, perf_ok, transport="auto", mount_line=None):
        mount_line = mount_line or (
            "/dev/block/mmcblk0p16 /vendor ext4 ro,seclabel 0 0")
        def fake_shell(*args, serial=None, check=False, timeout=60):
            text = " ".join(args)
            if text == "id":
                return result("uid=0(root)\n")
            if text.startswith("mount"):
                return result(mount_line + "\n")
            if text.startswith("getprop ro.build.version.incremental"):
                return result("38448\n")
            if text.startswith("ls /data/dji/perma_off"):
                return result("")
            if text.startswith("ls -Z /system/bin/dji_glasses"):
                return result("u:object_r:system_file:s0\n")
            return result("")
        buf = io.StringIO()
        with mock.patch.object(vp, "shell", side_effect=fake_shell), \
                mock.patch.object(vp, "_rce_available",
                                  return_value=(rce_ok, "rce-detail")), \
                mock.patch.object(vp, "_sys_perf_ready",
                                  return_value=(perf_ok, "perf-detail")):
            with contextlib.redirect_stdout(buf):
                ok = vp.probe(transport=transport)
        return ok, buf.getvalue()

    def test_probe_accepts_sys_perf_when_rce_closed(self):
        ok, out = self._probe(False, True)
        self.assertTrue(ok)
        self.assertIn("selected transport sys_perf", out)
        self.assertIn("build=38448", out)

    def test_probe_fails_when_no_transport_or_vendor_rw(self):
        ok, out = self._probe(False, False)
        self.assertFalse(ok)
        self.assertIn("no dji_services transport", out)
        ok, out = self._probe(True, True, transport="sys_perf")
        self.assertTrue(ok)
        ok, out = self._probe(
            True, True, mount_line="/dev/block/mmcblk0p16 /vendor ext4 rw,seclabel 0 0")
        self.assertFalse(ok)
        self.assertIn("currently rw", out)


class StageFallback(unittest.TestCase):
    def test_adb_push_file_falls_back_to_base64_shell(self):
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "x.bin"
            payload = b"vendor-stage\x00\xff"
            src.write_bytes(payload)
            calls = []
            def fake_adb(*args, serial=None, check=True, timeout=30):
                calls.append((args, serial))
                return result("", "adb: push denied", returncode=1)
            def fake_run(cmd, input=None, capture_output=True, text=True,
                         timeout=None):
                calls.append((cmd, input))
                return result(returncode=0)
            with mock.patch.object(vp, "adb", side_effect=fake_adb), \
                    mock.patch.object(vp.subprocess, "run", side_effect=fake_run):
                method = vp.adb_push_file(src, "/data/dji/.stage", serial="SER")
        self.assertEqual(method, "base64")
        self.assertEqual(calls[0][0][0], "push")
        shell_cmd = calls[1][0]
        self.assertEqual(shell_cmd[:3], ["adb", "-s", "SER"])
        self.assertEqual(shell_cmd[3], "shell")
        self.assertIn("mkdir -p /data/dji", shell_cmd[4])
        self.assertIn("base64 -d > /data/dji/.stage", shell_cmd[4])
        self.assertEqual(base64.b64decode(calls[1][1]), payload)


class PushFlow(unittest.TestCase):
    def test_push_via_sys_perf_remounts_ro_and_cleans_stage(self):
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "mod_sounds.so"
            src.write_bytes(b"fake-mod")
            md5 = vp.host_md5(src)
            state = {"rw": False}
            calls = []
            def fake_shell(*args, serial=None, check=False, timeout=60):
                text = " ".join(args)
                calls.append(text)
                if text.startswith("mount -o remount,rw /vendor"):
                    state["rw"] = True
                    return result()
                if text.startswith("mount -o remount,ro /vendor"):
                    state["rw"] = False
                    return result()
                if text == "mount":
                    opts = "rw" if state["rw"] else "ro"
                    return result(
                        f"/dev/block/mmcblk0p16 /vendor ext4 {opts},seclabel 0 0\n")
                if text.startswith("md5sum /vendor/mod_sounds.so"):
                    return result(f"{md5}  /vendor/mod_sounds.so\n")
                return result()
            def fake_services(script, transport, serial=None, timeout=60):
                calls.append(("services", transport, script))
                return 0, "", ""
            with mock.patch.object(vp, "_rce_available",
                                   return_value=(False, "19/31 closed")), \
                    mock.patch.object(vp, "_sys_perf_ready",
                                      return_value=(True, "hooks")), \
                    mock.patch.object(vp, "shell", side_effect=fake_shell), \
                    mock.patch.object(vp, "adb_push_file",
                                      return_value="base64"), \
                    mock.patch.object(vp, "_run_services_script",
                                      side_effect=fake_services):
                got = vp.push(src, "/vendor/mod_sounds.so")
        self.assertEqual(got, md5)
        services = [c for c in calls if isinstance(c, tuple)]
        self.assertEqual(services[0][1], "sys_perf")
        self.assertIn("cp /data/dji/.vendor_push_stage "
                      "/vendor/.mod_sounds.so.vendor_push_tmp", services[0][2])
        self.assertIn("mv /vendor/.mod_sounds.so.vendor_push_tmp "
                      "/vendor/mod_sounds.so", services[0][2])
        self.assertIn("chmod 755 /vendor/mod_sounds.so", services[0][2])
        self.assertIn("rm -f /data/dji/.vendor_push_stage", calls)
        self.assertIn("mount -o remount,ro /vendor", calls)
        self.assertFalse(state["rw"])

    def test_push_md5_mismatch_still_remounts_ro(self):
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "mod_sounds.so"
            src.write_bytes(b"fake-mod")
            state = {"rw": False}
            def fake_shell(*args, serial=None, check=False, timeout=60):
                text = " ".join(args)
                if text.startswith("mount -o remount,rw /vendor"):
                    state["rw"] = True
                    return result()
                if text.startswith("mount -o remount,ro /vendor"):
                    state["rw"] = False
                    return result()
                if text == "mount":
                    opts = "rw" if state["rw"] else "ro"
                    return result(
                        f"/dev/block/mmcblk0p16 /vendor ext4 {opts},seclabel 0 0\n")
                if text.startswith("md5sum /vendor/mod_sounds.so"):
                    return result("deadbeef  /vendor/mod_sounds.so\n")
                return result()
            with mock.patch.object(vp, "_rce_available",
                                   return_value=(True, "ok")), \
                    mock.patch.object(vp, "shell", side_effect=fake_shell), \
                    mock.patch.object(vp, "adb_push_file",
                                      return_value="push"), \
                    mock.patch.object(vp, "_run_services_script",
                                      return_value=(0, "", "")):
                with self.assertRaises(SystemExit) as cm:
                    vp.push(src, "/vendor/mod_sounds.so")
        self.assertIn("md5 mismatch", str(cm.exception))
        self.assertFalse(state["rw"])


if __name__ == "__main__":
    unittest.main()
