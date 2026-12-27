"""Host-side tests for n3_selinux. No device or cross toolchain needed. The label
test is skipped when e2fsprogs is not installed."""
import contextlib
import hashlib
import io
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import n3_selinux as n3  # noqa: E402

LABEL = "u:object_r:system_file:s0"


def shell_result(stdout="", stderr="", returncode=0):
    return types.SimpleNamespace(stdout=stdout, stderr=stderr, returncode=returncode)


def maybe_raise(value):
    if isinstance(value, BaseException):
        raise value
    return value


class FakeSocket:
    """Minimal socket double for the TCP dji_services shell."""

    def __init__(self, steps=()):
        self.steps = list(steps)
        self.sent = []
        self.shutdowns = []
        self.timeouts = []
        self.closed = False

    def sendall(self, data):
        self.sent.append(data)

    def shutdown(self, how):
        self.shutdowns.append(how)

    def settimeout(self, timeout):
        self.timeouts.append(timeout)

    def recv(self, bufsize):
        if not self.steps:
            return b""
        step = self.steps.pop(0)
        if isinstance(step, BaseException):
            raise step
        return step

    def close(self):
        self.closed = True


class VendorPushRceLength(unittest.TestCase):
    def test_payload_boundary_counts_encoded_bytes(self):
        # full = "foo;" + command: 250 + 4 = 254 bytes is accepted; 251 is rejected.
        payload = n3.vp._rce_payload("x" * 250)
        self.assertEqual(payload[0:4], bytes([0x01, 0x02, 0x00, 254]))
        self.assertEqual(len(payload), 4 + 254 + 1)
        for command in ("x" * 251, "\u00e9" * 126):
            with self.assertRaises(ValueError):
                n3.vp._rce_payload(command)

    def test_oversized_rce_command_is_rejected_before_usb_access(self):
        rc, out, err = n3.vp.rce_cmd("x" * 260)
        self.assertEqual(rc, 2)
        self.assertEqual(out, "")
        self.assertIn("too long", err)

    def test_multibyte_rce_command_is_rejected_before_usb_access(self):
        rc, out, err = n3.vp.rce_cmd("\u00e9" * 126)
        self.assertEqual(rc, 2)
        self.assertEqual(out, "")
        self.assertIn("too long", err)


class Geometry(unittest.TestCase):
    def test_offset_and_size_to_sectors(self):
        g = n3.vendor_slice_geometry(4 << 20, 16)
        self.assertEqual(g["start"], 16 * (1 << 20) // 512)
        self.assertEqual(g["sectors"], (4 << 20) // 512)
        self.assertEqual(g["blocks4k"], (4 << 20) // 4096)

    def test_default_slice_stays_inside_block_group_0(self):
        # Group 0 of the 4 KiB-block vendor ext4 ends at 128 MiB.
        g = n3.vendor_slice_geometry(4 << 20)
        self.assertLessEqual((g["start"] + g["sectors"]) * 512, 128 << 20)


class SliceRead(unittest.TestCase):
    def test_parse_sha_and_label(self):
        out = "ab12  -\nn3_selinux\0\0\0\0\0\0"
        self.assertEqual(n3.parse_slice_read(out), ("ab12", "n3_selinux"))

    def test_parse_empty_slice(self):
        out = "cd34  -\n" + "\0" * 16
        self.assertEqual(n3.parse_slice_read(out), ("cd34", ""))


class SliceDecisions(unittest.TestCase):
    """enable and restore must only write over zeros or our own image."""

    def setUp(self):
        self.writes = []
        self.args = types.SimpleNamespace(serial=None, build="", yes=True)
        self.vs = n3.vendor_slice_geometry(n3.VENDOR_SLICE_BYTES)
        self.vs["slot"] = "/dev/block/slot"
        self.install = mock.Mock()
        stubs = {
            "dmslice_is_installed": lambda serial=None: True,
            "dmslice_install": self.install,
            "vendor_slice_locate": lambda serial=None: self.vs,
            "vendor_slice_write": lambda src, vs: self.writes.append(src),
            "vendor_slice_sha256": lambda vs: n3.zeros_sha256(vs["size"]),
            "services_shell_run": lambda cmd, idle=15.0: "",
            "services_mode": lambda: "Enforcing",
            "mount_vendor_rw": lambda serial=None: None,
        }
        for name, fn in stubs.items():
            patcher = mock.patch.object(n3, name, fn)
            patcher.start()
            self.addCleanup(patcher.stop)
        patcher = mock.patch.object(n3, "verify_build_vermagic")
        patcher.start()
        self.addCleanup(patcher.stop)

    def read_as(self, sha, label):
        patcher = mock.patch.object(n3, "vendor_slice_read", lambda vs: (sha, label))
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_restore_leaves_foreign_data(self):
        self.read_as("f" * 64, "")
        with mock.patch.object(n3, "dmslice_is_installed", side_effect=[True, False]), \
                mock.patch.object(n3.vp, "shell"):
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("unknown data", str(cm.exception))
        self.assertEqual(self.writes, [])

    def test_restore_zeroes_our_image(self):
        self.read_as("a" * 64, n3.IMAGE_LABEL)
        with mock.patch.object(n3, "dmslice_is_installed", side_effect=[True, False]), \
                mock.patch.object(n3.vp, "shell"):
            n3.cmd_restore(self.args)
        self.assertEqual(self.writes, ["/dev/zero"])

    def test_restore_skips_write_on_empty_slice(self):
        self.read_as(n3.zeros_sha256(n3.VENDOR_SLICE_BYTES), "")
        with mock.patch.object(n3, "dmslice_is_installed", side_effect=[True, False]), \
                mock.patch.object(n3.vp, "shell"):
            n3.cmd_restore(self.args)
        self.assertEqual(self.writes, [])

    def test_enable_refuses_foreign_data(self):
        self.read_as("f" * 64, "")
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "n3_selinux.img"), "wb") as f:
                f.write(b"\0" * n3.VENDOR_SLICE_BYTES)
            self.args.build = d
            with mock.patch.object(n3.vp, "adb"), mock.patch.object(n3.vp, "shell"):
                with self.assertRaises(SystemExit):
                    n3.cmd_enable(self.args)
        self.assertEqual(self.writes, [])

    def test_enable_writes_empty_slice_and_loads_permissive(self):
        image = b"A" * n3.VENDOR_SLICE_BYTES
        with tempfile.TemporaryDirectory() as d:
            img = os.path.join(d, "n3_selinux.img")
            with open(img, "wb") as f:
                f.write(image)
            image_sha = n3.file_sha256(img)
            self.read_as(n3.zeros_sha256(n3.VENDOR_SLICE_BYTES), "")
            self.args.build = d
            with mock.patch.object(n3, "vendor_slice_sha256", lambda vs: image_sha), \
                    mock.patch.object(n3, "module_load", return_value="Permissive") as load, \
                    mock.patch.object(n3.vp, "adb") as adb, \
                    mock.patch.object(n3.vp, "shell") as sh, \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                n3.cmd_enable(self.args)
        self.assertEqual(self.writes, [n3.IMAGE_STAGE])
        adb.assert_called_once_with("push", img, n3.IMAGE_STAGE, serial=None, timeout=120)
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)
        load.assert_called_once_with(self.vs, "n3_selinux_permissive.ko")
        self.assertIn("SELinux: Permissive", out.getvalue())

    def test_enable_already_permissive_does_not_write(self):
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "n3_selinux.img"), "wb") as f:
                f.write(b"\0" * n3.VENDOR_SLICE_BYTES)
            self.args.build = d
            with mock.patch.object(n3, "services_mode", return_value="Permissive"), \
                    mock.patch.object(n3, "dmslice_install") as install, \
                    mock.patch.object(n3, "module_load") as load, \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                n3.cmd_enable(self.args)
        self.assertIn("already Permissive", out.getvalue())
        install.assert_not_called()
        load.assert_not_called()
        self.assertEqual(self.writes, [])

    def _absent_build_with_dmslice(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        with open(os.path.join(d.name, "n3_selinux_dmslice"), "wb") as f:
            f.write(b"dmslice")
        self.args.build = d.name
        return d.name

    def test_restore_absent_dmslice_installs_temp_helper_zeroes_and_removes(self):
        self.read_as("a" * 64, n3.IMAGE_LABEL)
        build = self._absent_build_with_dmslice()
        with mock.patch.object(n3, "vendor_slice_locate", return_value=self.vs) as locate, \
                mock.patch.object(n3, "dmslice_is_installed",
                                  side_effect=[False, False]) as installed, \
                mock.patch.object(n3, "mount_vendor_rw") as rw, \
                mock.patch.object(n3, "services_shell_run") as shell_run, \
                mock.patch.object(n3.vp, "shell") as sh, \
                contextlib.redirect_stdout(io.StringIO()) as out:
            n3.cmd_restore(self.args)
        self.assertEqual(self.writes, ["/dev/zero"])
        locate.assert_called_once_with(None)
        self.install.assert_called_once_with(build, None)
        self.assertEqual(installed.call_count, 2)
        rw.assert_called_once_with(None)
        shell_run.assert_called_once_with(f"rm -f {n3.DMSLICE}")
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)
        self.assertIn("dmslice is not installed", out.getvalue())

    def test_restore_absent_dmslice_removes_temp_helper_on_foreign_data(self):
        self.read_as("f" * 64, "")
        build = self._absent_build_with_dmslice()
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[False, False]), \
                mock.patch.object(n3, "mount_vendor_rw") as rw, \
                mock.patch.object(n3, "services_shell_run") as shell_run, \
                mock.patch.object(n3.vp, "shell") as sh:
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("unknown data", str(cm.exception))
        self.assertEqual(self.writes, [])
        self.install.assert_called_once_with(build, None)
        rw.assert_called_once_with(None)
        shell_run.assert_called_once_with(f"rm -f {n3.DMSLICE}")
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)

    def test_restore_absent_dmslice_skips_write_on_empty_slice(self):
        self.read_as(n3.zeros_sha256(n3.VENDOR_SLICE_BYTES), "")
        self._absent_build_with_dmslice()
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[False, False]), \
                mock.patch.object(n3, "mount_vendor_rw") as rw, \
                mock.patch.object(n3, "services_shell_run") as shell_run, \
                mock.patch.object(n3.vp, "shell") as sh, \
                contextlib.redirect_stdout(io.StringIO()) as out:
            n3.cmd_restore(self.args)
        self.assertEqual(self.writes, [])
        self.install.assert_called_once_with(self.args.build, None)
        rw.assert_called_once_with(None)
        shell_run.assert_called_once_with(f"rm -f {n3.DMSLICE}")
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)
        self.assertIn("dmslice is not installed", out.getvalue())

    def test_restore_absent_dmslice_cleans_up_if_temp_install_raises(self):
        self._absent_build_with_dmslice()
        self.install.side_effect = SystemExit("push failed")
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[False, False]), \
                mock.patch.object(n3, "mount_vendor_rw") as rw, \
                mock.patch.object(n3, "services_shell_run") as shell_run, \
                mock.patch.object(n3.vp, "shell") as sh:
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("push failed", str(cm.exception))
        rw.assert_called_once_with(None)
        shell_run.assert_called_once_with(f"rm -f {n3.DMSLICE}")
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)

    def test_restore_absent_dmslice_cleanup_verifies_deletion(self):
        self.read_as(n3.zeros_sha256(n3.VENDOR_SLICE_BYTES), "")
        self._absent_build_with_dmslice()
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[False, True]), \
                mock.patch.object(n3, "mount_vendor_rw"), \
                mock.patch.object(n3.vp, "shell"):
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("could not delete", str(cm.exception))

    def test_restore_cleanup_does_not_mask_slice_error(self):
        self.read_as("f" * 64, "")
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[True, False]), \
                mock.patch.object(n3, "mount_vendor_rw"), \
                mock.patch.object(n3, "services_shell_run",
                                  side_effect=OSError("rm failed")), \
                mock.patch.object(n3.vp, "shell"), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("unknown data", str(cm.exception))
        self.assertIn("cleanup failed", err.getvalue())
        self.assertIn("rm failed", err.getvalue())

    def test_restore_cleanup_failure_reported_when_slice_succeeds(self):
        self.read_as(n3.zeros_sha256(n3.VENDOR_SLICE_BYTES), "")
        with mock.patch.object(n3, "dmslice_is_installed",
                               side_effect=[True, False]), \
                mock.patch.object(n3, "mount_vendor_rw"), \
                mock.patch.object(n3, "services_shell_run",
                                  side_effect=OSError("rm failed")), \
                mock.patch.object(n3.vp, "shell"):
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("restore cleanup failed", str(cm.exception))
        self.assertIn("rm failed", str(cm.exception))

    def test_restore_absent_dmslice_missing_helper_cleans_stage_and_fails(self):
        with tempfile.TemporaryDirectory() as d:
            self.args.build = d
            with mock.patch.object(n3, "dmslice_is_installed", return_value=False), \
                    mock.patch.object(n3, "mount_vendor_rw") as rw, \
                    mock.patch.object(n3.vp, "shell") as sh:
                with self.assertRaises(SystemExit) as cm:
                    n3.cmd_restore(self.args)
        self.assertIn("n3_selinux_dmslice", str(cm.exception))
        self.assertIn("--build", str(cm.exception))
        self.install.assert_not_called()
        self.assertEqual(self.writes, [])
        rw.assert_not_called()
        sh.assert_called_once_with("rm", "-f", n3.IMAGE_STAGE, serial=None, check=False)

    def test_restore_fails_if_dmslice_cannot_be_deleted(self):
        self.read_as("a" * 64, n3.IMAGE_LABEL)
        with mock.patch.object(n3, "dmslice_is_installed", side_effect=[True, True]), \
                mock.patch.object(n3.vp, "shell"):
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_restore(self.args)
        self.assertIn("could not delete", str(cm.exception))
        self.assertEqual(self.writes, ["/dev/zero"])


class VendorSlot(unittest.TestCase):
    V = "/dev/block/mmcblk0p16"
    V2 = "/dev/block/mmcblk0p17"

    def _call(self, mount_result, vendor_result, vendor2_result):
        def fake(*args, serial=None, check=True, timeout=60):
            if args == ("cat", "/proc/mounts"):
                return maybe_raise(mount_result)
            if args == ("readlink", "/dev/block/by-name/vendor"):
                return maybe_raise(vendor_result)
            if args == ("readlink", "/dev/block/by-name/vendor_2"):
                return maybe_raise(vendor2_result)
            raise AssertionError(f"unexpected vp.shell call: {args!r}")
        with mock.patch.object(n3.vp, "shell", side_effect=fake):
            return n3.vendor_slot_inactive(serial="SER")

    @staticmethod
    def _mounts(*lines):
        return shell_result(stdout="\n".join(lines) + "\n")

    def test_active_vendor_returns_vendor_2(self):
        mount = self._mounts(f"{self.V} /vendor ext4 ro,seclabel 0 0",
                             "/dev/block/mmcblk0p1 /data ext4 rw 0 0")
        self.assertEqual(
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n")),
            self.V2)

    def test_active_vendor_2_returns_vendor(self):
        mount = self._mounts(f"{self.V2} /vendor ext4 ro,seclabel 0 0")
        self.assertEqual(
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n")),
            self.V)

    def test_denied_proc_mounts_fails_closed(self):
        mount = shell_result(returncode=1,
                             stderr="cat: /proc/mounts: Permission denied\n")
        with self.assertRaises(SystemExit) as cm:
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n"))
        self.assertIn("cannot read /proc/mounts", str(cm.exception))
        self.assertIn("Permission denied", str(cm.exception))

    def test_proc_mounts_stderr_with_zero_rc_fails_closed(self):
        mount = shell_result(stdout=f"{self.V} /vendor ext4 ro 0 0\n",
                             stderr="denied\n", returncode=0)
        with self.assertRaises(SystemExit) as cm:
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n"))
        self.assertIn("cannot read /proc/mounts", str(cm.exception))

    def test_empty_proc_mounts_fails_closed(self):
        with self.assertRaises(SystemExit) as cm:
            self._call(shell_result(stdout="\n"), shell_result(self.V + "\n"),
                       shell_result(self.V2 + "\n"))
        self.assertIn("empty mount table", str(cm.exception))

    def test_shell_exception_reading_mounts_fails_closed(self):
        with self.assertRaises(SystemExit) as cm:
            self._call(OSError("adb gone"), shell_result(self.V + "\n"),
                       shell_result(self.V2 + "\n"))
        self.assertIn("cannot read /proc/mounts", str(cm.exception))
        self.assertIn("adb gone", str(cm.exception))

    def test_duplicate_slot_targets_rejected(self):
        mount = self._mounts(f"{self.V} /vendor ext4 ro 0 0")
        with self.assertRaises(SystemExit) as cm:
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V + "\n"))
        self.assertIn("same device", str(cm.exception))

    def test_missing_slot_targets_rejected(self):
        mount = self._mounts(f"{self.V} /vendor ext4 ro 0 0")
        cases = [
            (shell_result(returncode=1, stderr="readlink: No such file or directory\n"),
             shell_result(self.V2 + "\n"), "by-name/vendor:"),
            (shell_result(self.V + "\n"),
             shell_result(returncode=1, stderr="readlink: No such file or directory\n"),
             "by-name/vendor_2:"),
            (shell_result(self.V + "\n"), shell_result(stdout="\n"), "vendor_2"),
            (shell_result(self.V + "\n"),
             shell_result(stderr="readlink: Permission denied\n"), "Permission denied"),
        ]
        for vendor, vendor2, expected in cases:
            with self.subTest(expected=expected):
                with self.assertRaises(SystemExit) as cm:
                    self._call(mount, vendor, vendor2)
                self.assertIn("cannot resolve", str(cm.exception))
                self.assertIn(expected, str(cm.exception))

    def test_relative_or_spaced_slot_target_rejected(self):
        mount = self._mounts(f"{self.V} /vendor ext4 ro 0 0")
        for bad in ("dev/block/mmcblk0p16\n", "/dev/block/mmcblk0 p16\n"):
            with self.subTest(bad=bad):
                with self.assertRaises(SystemExit) as cm:
                    self._call(mount, shell_result(self.V + "\n"),
                               shell_result(bad))
                self.assertIn("invalid target", str(cm.exception))

    def test_missing_vendor_mount_rejected(self):
        mount = self._mounts("/dev/block/mmcblk0p1 /data ext4 rw 0 0")
        with self.assertRaises(SystemExit) as cm:
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n"))
        self.assertIn("no /vendor mount", str(cm.exception))

    def test_duplicate_vendor_mounts_rejected_as_ambiguous(self):
        mount = self._mounts(f"{self.V} /vendor ext4 ro 0 0",
                             f"{self.V2} /vendor ext4 ro 0 0")
        with self.assertRaises(SystemExit) as cm:
            self._call(mount, shell_result(self.V + "\n"), shell_result(self.V2 + "\n"))
        self.assertIn("ambiguous /vendor mounts", str(cm.exception))

    def test_alias_or_unknown_vendor_source_rejected(self):
        for source in ("/dev/block/by-name/vendor", "/dev/block/mmcblk0p99"):
            with self.subTest(source=source):
                mount = self._mounts(f"{source} /vendor ext4 ro 0 0")
                with self.assertRaises(SystemExit) as cm:
                    self._call(mount, shell_result(self.V + "\n"),
                               shell_result(self.V2 + "\n"))
                self.assertIn("does not exactly match", str(cm.exception))


class DmslicePresence(unittest.TestCase):
    def test_executable_regular_file_is_installed(self):
        with mock.patch.object(n3.vp, "shell",
                               return_value=shell_result()) as sh:
            self.assertTrue(n3.dmslice_is_installed(serial="SER"))
        sh.assert_called_once_with("test", "-f", n3.DMSLICE, "-a", "-x", n3.DMSLICE,
                                   serial="SER", check=False)

    def test_nonzero_returncode_is_absent(self):
        with mock.patch.object(n3.vp, "shell",
                               return_value=shell_result(returncode=1)):
            self.assertFalse(n3.dmslice_is_installed())

    def test_denied_error_output_is_absent(self):
        cases = [
            shell_result(returncode=1, stderr="Permission denied\n"),
            shell_result(returncode=0, stderr="test: Permission denied\n"),
            shell_result(returncode=0, stdout="Permission denied\n"),
            None,
        ]
        for result in cases:
            with self.subTest(result=result):
                with mock.patch.object(n3.vp, "shell", return_value=result):
                    self.assertFalse(n3.dmslice_is_installed())

    def test_shell_exception_is_absent(self):
        with mock.patch.object(n3.vp, "shell", side_effect=OSError("adb gone")):
            self.assertFalse(n3.dmslice_is_installed())

    def test_substring_output_is_not_enough(self):
        result = shell_result(stdout="n3_selinux_dmslice\n", returncode=1)
        with mock.patch.object(n3.vp, "shell", return_value=result) as sh:
            self.assertFalse(n3.dmslice_is_installed())
        self.assertEqual(sh.call_args.args[0], "test")
        self.assertNotEqual(sh.call_args.args[0], "ls")


class RemoteShell(unittest.TestCase):
    def test_run_merges_stderr_via_exec_redirect(self):
        sock = FakeSocket(steps=[b"uid=0(root)\n", b"error: denied\n"])
        with mock.patch.object(n3.socket, "create_connection",
                               return_value=sock) as cc:
            out = n3.services_shell_run("getenforce", idle=2.5)
        self.assertEqual(out, "uid=0(root)\nerror: denied\n")
        self.assertEqual(
            sock.sent,
            [b"exec 2>&1\ngetenforce\nprintf '__ODJI_DONE__\\n'\n"])
        # No half-close: busybox nc can drop the reply before the shell runs.
        self.assertEqual(sock.shutdowns, [])
        self.assertEqual(sock.timeouts, [2.5])
        self.assertTrue(sock.closed)
        cc.assert_called_once_with((n3.SHELL_HOST, n3.SHELL_PORT), timeout=5)

    def test_run_strips_done_marker_and_stops_reading(self):
        sock = FakeSocket(steps=[b"uid=0(root)\nerror: denied\n",
                                 b"__ODJI_DONE__\n"])
        with mock.patch.object(n3.socket, "create_connection",
                               return_value=sock):
            out = n3.services_shell_run("getenforce", idle=2.5)
        self.assertEqual(out, "uid=0(root)\nerror: denied\n")
        self.assertEqual(sock.shutdowns, [])

    def test_run_timeout_returns_partial_output_and_closes(self):
        sock = FakeSocket(steps=[b"partial", socket.timeout("idle timeout")])
        with mock.patch.object(n3.socket, "create_connection", return_value=sock):
            out = n3.services_shell_run("cat /proc/mounts")
        self.assertEqual(out, "partial")
        self.assertTrue(sock.closed)

    def test_run_closes_socket_on_recv_error(self):
        sock = FakeSocket(steps=[OSError("connection reset")])
        with mock.patch.object(n3.socket, "create_connection", return_value=sock):
            with self.assertRaises(OSError):
                n3.services_shell_run("id")
        self.assertTrue(sock.closed)

    def test_stop_kills_listener_and_exits_handling_shell(self):
        with mock.patch.object(n3, "services_shell_run", return_value="") as run, \
                mock.patch.object(n3.vp, "rce_cmd") as rce:
            n3.services_shell_stop(serial="SER")
        self.assertEqual(run.call_count, 1)
        cmd = run.call_args.args[0]
        self.assertIn("pkill -9 -f 'nc -ll -p 4444'", cmd)
        self.assertTrue(cmd.rstrip().endswith("; exit"))
        self.assertEqual(run.call_args.kwargs, {"idle": 3})
        rce.assert_not_called()

    def test_stop_falls_back_to_rce_on_tcp_failure(self):
        with mock.patch.object(n3, "services_shell_run",
                               side_effect=ConnectionRefusedError("closed")) as run, \
                mock.patch.object(n3.vp, "rce_cmd") as rce:
            n3.services_shell_stop(serial="SER")
        self.assertEqual(run.call_count, 1)
        cmd = run.call_args.args[0]
        rce.assert_called_once_with(cmd, serial="SER", timeout=10)
        self.assertIn("pkill -9 -f", cmd)

    def test_stop_falls_back_to_rce_when_pkill_missing(self):
        with mock.patch.object(n3, "services_shell_run",
                               return_value="sh: pkill: not found\n") as run, \
                mock.patch.object(n3.vp, "rce_cmd") as rce:
            n3.services_shell_stop(serial="SER")
        cmd = run.call_args.args[0]
        rce.assert_called_once_with(cmd, serial="SER", timeout=10)

    def test_start_uses_busybox_nc_without_unsupported_bind_option(self):
        with mock.patch.object(n3.vp, "rce_cmd") as rce, \
                mock.patch.object(n3, "services_shell_run",
                                  return_value="uid=0(root) gid=0\n") as run, \
                contextlib.redirect_stderr(io.StringIO()) as err:
            n3.services_shell_start(serial="SER", allow_lan=True)
        start_cmd = rce.call_args.args[0]
        self.assertIn("busybox nc -ll -p 4444 -e /system/bin/sh", start_cmd)
        self.assertNotIn(" -s ", start_cmd)
        self.assertEqual(rce.call_args.kwargs, {"serial": "SER", "timeout": 10})
        self.assertEqual(run.call_args.args[0], "id")
        self.assertEqual(run.call_args.kwargs, {"idle": 1.5})
        # Opting in prints the all-interfaces exposure warning.
        self.assertIn("WARNING", err.getvalue())
        self.assertIn("ALL interfaces", err.getvalue())

    def test_start_refused_without_allow_lan_before_any_device_io(self):
        with mock.patch.object(n3.vp, "rce_cmd") as rce, \
                mock.patch.object(n3, "services_shell_run") as run:
            with self.assertRaises(SystemExit) as cm:
                n3.services_shell_start(serial="SER")
        self.assertIn("--allow-lan", str(cm.exception))
        self.assertIn("ALL interfaces", str(cm.exception))
        rce.assert_not_called()
        run.assert_not_called()

    def test_start_retries_then_fails_cleanly(self):
        with mock.patch.object(n3.vp, "rce_cmd",
                               side_effect=RuntimeError("rce down")) as rce, \
                mock.patch.object(n3, "services_shell_run",
                                  side_effect=OSError("refused")) as run, \
                mock.patch.object(n3.time, "sleep") as sleep, \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                n3.services_shell_start(allow_lan=True)
        self.assertEqual(rce.call_count, 3)
        self.assertEqual(run.call_count, 30)
        self.assertEqual(sleep.call_count, 30)
        self.assertIn("no dji_services shell", str(cm.exception))


class MountVendorRO(unittest.TestCase):
    def _call(self, remount_result, cat_result=None, mount_result=None):
        calls = []

        def fake(*args, serial=None, check=True, timeout=60):
            calls.append(args)
            if args == ("mount", "-o", "remount,ro", "/vendor"):
                return maybe_raise(remount_result)
            if args == ("cat", "/proc/mounts"):
                if cat_result is None:
                    return shell_result(returncode=1,
                                        stderr="cat: /proc/mounts: Permission denied\n")
                return maybe_raise(cat_result)
            if args == ("mount",):
                if mount_result is None:
                    return shell_result(returncode=1, stderr="mount: denied\n")
                return maybe_raise(mount_result)
            raise AssertionError(f"unexpected vp.shell call: {args!r}")

        err = io.StringIO()
        with mock.patch.object(n3.vp, "shell", side_effect=fake), \
                contextlib.redirect_stderr(err):
            n3.mount_vendor_ro(serial="SER")
        return err.getvalue(), calls

    def test_read_only_remount_is_silent(self):
        mount = shell_result(
            stdout="/dev/block/mmcblk0p16 /vendor ext4 ro,seclabel,relatime 0 0\n")
        err, calls = self._call(shell_result(), cat_result=mount)
        self.assertEqual(err, "")
        self.assertIn(("mount", "-o", "remount,ro", "/vendor"), calls)
        self.assertIn(("cat", "/proc/mounts"), calls)

    def test_rw_options_warn_even_with_zero_remount_rc(self):
        mount = shell_result(
            stdout="/dev/block/mmcblk0p16 /vendor ext4 rw,seclabel 0 0\n")
        err, _ = self._call(shell_result(), cat_result=mount)
        self.assertIn("still mounted read-write", err)
        self.assertIn("rw,seclabel", err)

    def test_remount_failure_warns(self):
        mount = shell_result(
            stdout="/dev/block/mmcblk0p16 /vendor ext4 ro,seclabel 0 0\n")
        remount = shell_result(returncode=1,
                               stderr="mount: /vendor: Permission denied\n")
        err, _ = self._call(remount, cat_result=mount)
        self.assertIn("remounting /vendor read-only failed", err)
        self.assertIn("Permission denied", err)

    def test_mount_command_fallback_read_only_is_silent(self):
        mount = shell_result(
            stdout="/dev/block/mmcblk0p16 on /vendor type ext4 (ro,seclabel,relatime)\n")
        err, calls = self._call(shell_result(), cat_result=None, mount_result=mount)
        self.assertEqual(err, "")
        self.assertIn(("mount",), calls)

    def test_mount_command_fallback_rw_warns(self):
        mount = shell_result(
            stdout="/dev/block/mmcblk0p16 on /vendor type ext4 (rw,seclabel)\n")
        err, _ = self._call(shell_result(), cat_result=None, mount_result=mount)
        self.assertIn("still mounted read-write", err)

    def test_unreadable_mount_info_warns(self):
        err, _ = self._call(shell_result())
        self.assertIn("cannot verify /vendor is read-only", err)
        self.assertIn("/proc/mounts", err)

    def test_shell_errors_warn_without_crashing(self):
        err, _ = self._call(OSError("adb gone"), cat_result=OSError("cat failed"),
                            mount_result=OSError("mount failed"))
        self.assertIn("remounting /vendor read-only failed", err)
        self.assertIn("adb gone", err)
        self.assertIn("cannot verify /vendor is read-only", err)


class Disable(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.img = os.path.join(self.tmp.name, "n3_selinux.img")
        with open(self.img, "wb") as f:
            f.write(b"host-built-image" * 32)
        self.sha = n3.file_sha256(self.img)
        self.args = types.SimpleNamespace(serial="SER", build=self.tmp.name, yes=True)
        self.vs = n3.vendor_slice_geometry(n3.VENDOR_SLICE_BYTES)
        self.vs["slot"] = "/dev/block/slot"
        self.mocks = {}
        for name, value in {
            "vendor_slice_locate": mock.Mock(return_value=self.vs),
            "dmslice_is_installed": mock.Mock(return_value=True),
            "vendor_slice_read": mock.Mock(return_value=(self.sha, n3.IMAGE_LABEL)),
            "module_load": mock.Mock(return_value="Enforcing"),
            "verify_build_vermagic": mock.Mock(),
        }.items():
            patcher = mock.patch.object(n3, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
            self.mocks[name] = value

    def test_matching_label_and_sha_loads_enforcing_module(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            n3.cmd_disable(self.args)
        self.mocks["module_load"].assert_called_once_with(
            self.vs, "n3_selinux_enforcing.ko")
        self.assertIn("SELinux: Enforcing", out.getvalue())

    def test_sha_mismatch_fails_before_load(self):
        self.mocks["vendor_slice_read"].return_value = ("0" * 64, n3.IMAGE_LABEL)
        with self.assertRaises(SystemExit) as cm:
            n3.cmd_disable(self.args)
        self.assertIn("does not match host-built", str(cm.exception))
        self.assertIn(self.img, str(cm.exception))
        self.mocks["module_load"].assert_not_called()

    def test_label_mismatch_fails_before_load(self):
        self.mocks["vendor_slice_read"].return_value = (self.sha, "")
        with self.assertRaises(SystemExit) as cm:
            n3.cmd_disable(self.args)
        self.assertIn("image not found in the vendor slice", str(cm.exception))
        self.mocks["module_load"].assert_not_called()

    def test_missing_host_image_fails_clearly(self):
        with tempfile.TemporaryDirectory() as d:
            self.args.build = d
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_disable(self.args)
        self.assertIn("missing", str(cm.exception))
        self.assertIn("n3_selinux_build.sh", str(cm.exception))
        self.mocks["module_load"].assert_not_called()

    def test_dmslice_missing_fails_before_load(self):
        self.mocks["dmslice_is_installed"].return_value = False
        with self.assertRaises(SystemExit) as cm:
            n3.cmd_disable(self.args)
        self.assertIn("dmslice not installed, run enable first", str(cm.exception))
        self.mocks["module_load"].assert_not_called()

    def test_mode_not_enforcing_fails(self):
        self.mocks["module_load"].return_value = "Permissive"
        with contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                n3.cmd_disable(self.args)
        self.assertIn("switch to enforcing did not take", str(cm.exception))


class MainCleanup(unittest.TestCase):
    def test_cleanup_steps_run_even_if_one_fails(self):
        profile = n3.tp.PROFILES["n3-0900"]
        with mock.patch.object(sys, "argv", ["n3_selinux.py", "status", "--allow-lan"]), \
                mock.patch.object(n3, "check_target", return_value=profile) as check, \
                mock.patch.object(n3, "services_shell_start") as start, \
                mock.patch.object(n3, "cmd_status", side_effect=RuntimeError("boom")), \
                mock.patch.object(n3, "vendor_slice_unmap",
                                  side_effect=RuntimeError("unmap failed")) as unmap, \
                mock.patch.object(n3, "mount_vendor_ro") as mount_ro, \
                mock.patch.object(n3, "services_shell_stop") as stop:
            with self.assertRaises(RuntimeError):
                n3.main()
        check.assert_called_once_with(None, None)
        start.assert_called_once_with(None, transport="rce", allow_lan=True)
        unmap.assert_called_once_with()
        mount_ro.assert_called_once_with(None)
        stop.assert_called_once_with(None, transport="rce")

    def test_main_refuses_listener_without_allow_lan(self):
        profile = n3.tp.PROFILES["n3-0900"]
        with mock.patch.object(sys, "argv", ["n3_selinux.py", "status"]), \
                mock.patch.object(n3, "check_target", return_value=profile), \
                mock.patch.object(n3, "services_shell_start") as start, \
                mock.patch.object(n3, "cmd_status") as status, \
                mock.patch.object(n3, "vendor_slice_unmap") as unmap, \
                mock.patch.object(n3, "mount_vendor_ro") as mount_ro, \
                mock.patch.object(n3, "services_shell_stop") as stop:
            with self.assertRaises(SystemExit) as cm:
                n3.main()
        self.assertIn("--allow-lan", str(cm.exception))
        self.assertIn("ALL interfaces", str(cm.exception))
        # Refusal happens before any listener or cleanup step touches the device.
        start.assert_not_called()
        status.assert_not_called()
        unmap.assert_not_called()
        mount_ro.assert_not_called()
        stop.assert_not_called()

    def test_main_passes_sys_perf_transport_for_n3_1000(self):
        profile = n3.tp.PROFILES["n3-1000"]
        with mock.patch.object(sys, "argv", ["n3_selinux.py", "status", "--allow-lan"]), \
                mock.patch.object(n3, "check_target", return_value=profile) as check, \
                mock.patch.object(n3, "services_shell_start") as start, \
                mock.patch.object(n3, "cmd_status"), \
                mock.patch.object(n3, "vendor_slice_unmap"), \
                mock.patch.object(n3, "mount_vendor_ro"), \
                mock.patch.object(n3, "services_shell_stop") as stop:
            n3.main()
        check.assert_called_once_with(None, None)
        start.assert_called_once_with(None, transport="sys_perf", allow_lan=True)
        stop.assert_called_once_with(None, transport="sys_perf")

    def test_main_verifies_artifacts_before_starting_transport(self):
        profile = n3.tp.PROFILES["n3-0900"]
        with mock.patch.object(sys, "argv", ["n3_selinux.py", "enable", "--yes"]), \
                mock.patch.object(n3, "check_target", return_value=profile), \
                mock.patch.object(n3, "image_path") as img, \
                mock.patch.object(n3, "verify_build_vermagic",
                                  side_effect=SystemExit("bad vermagic")) as verify, \
                mock.patch.object(n3, "services_shell_start") as start:
            with self.assertRaises(SystemExit) as cm:
                n3.main()
        self.assertIn("bad vermagic", str(cm.exception))
        img.assert_called_once_with(os.path.join(os.path.dirname(os.path.abspath(n3.__file__)), "build"))
        verify.assert_called_once()
        start.assert_not_called()


class TargetCheck(unittest.TestCase):
    def setUp(self):
        self._saved = (n3.ACTIVE_PROFILE, n3._ACTIVE_SHELL_HOST,
                       n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD)
        n3.ACTIVE_PROFILE = None
        n3._ACTIVE_SHELL_HOST = n3._ACTIVE_SHELL_PORT = n3._ADB_FORWARD = None

    def tearDown(self):
        (n3.ACTIVE_PROFILE, n3._ACTIVE_SHELL_HOST,
         n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD) = self._saved

    def props(self, device, firmware, build):
        return [
            shell_result(device + "\n"),
            shell_result(firmware + "\n"),
            shell_result(build + "\n"),
        ]

    def test_profiles_cover_expected_builds_and_transports(self):
        self.assertEqual(set(n3.tp.PROFILES),
                         {"n3-0900", "n3-1000", "n3-1100", "n3-1300",
                          "g3-1400", "g3-1600"})
        self.assertEqual(n3.tp.PROFILES["n3-0900"].transport, "rce")
        for name in ("n3-1000", "n3-1100", "n3-1300", "g3-1400", "g3-1600"):
            self.assertEqual(n3.tp.PROFILES[name].transport, "sys_perf")
        self.assertTrue(n3.tp.PROFILES["n3-1000"].live_selinux_tool)
        self.assertTrue(n3.tp.PROFILES["n3-1100"].live_selinux_tool)
        self.assertTrue(n3.tp.PROFILES["n3-1300"].live_selinux_tool)
        self.assertTrue(n3.tp.PROFILES["g3-1400"].live_selinux_tool)
        self.assertTrue(n3.tp.PROFILES["g3-1600"].live_selinux_tool)
        for name, profile in n3.tp.PROFILES.items():
            self.assertEqual(profile.name, name)
            self.assertIn("-ab" + profile.build + " ", profile.vermagic)

    def test_auto_selects_n3_1000_and_records_active_profile(self):
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.10.00", "32056")) as sh:
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "n3-1000")
        self.assertIs(n3.ACTIVE_PROFILE, profile)
        self.assertEqual(sh.call_count, 3)

    def test_explicit_target_rejects_different_build(self):
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.09.00", "29024")):
            with self.assertRaises(SystemExit) as cm:
                n3.check_target("SER", target="n3-1000")
        self.assertIn("unsupported target for n3-1000", str(cm.exception))
        self.assertIsNone(n3.ACTIVE_PROFILE)

    def test_auto_selects_n3_1000_with_stale_runtime_version(self):
        err = io.StringIO()
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.09.00", "32056")), \
                contextlib.redirect_stderr(err):
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "n3-1000")
        self.assertIn("dji.prop.external_version='01.00.09.00'", err.getvalue())

    def test_explicit_target_accepts_n3_1000_with_stale_runtime_version(self):
        err = io.StringIO()
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.09.00", "32056")), \
                contextlib.redirect_stderr(err):
            profile = n3.check_target("SER", target="n3-1000")
        self.assertEqual(profile.name, "n3-1000")
        self.assertIn("warning:", err.getvalue())

    def test_explicit_target_rejects_wrong_device_with_same_build(self):
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv902", "01.00.10.00", "32056")):
            with self.assertRaises(SystemExit) as cm:
                n3.check_target("SER", target="n3-1000")
        self.assertIn("unsupported target for n3-1000", str(cm.exception))

    def test_absent_runtime_version_still_selects_by_build(self):
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "", "32056")), \
                contextlib.redirect_stderr(io.StringIO()):
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "n3-1000")

    def test_auto_selects_n3_0900(self):
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.09.00", "29024")):
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "n3-0900")

    def test_non_live_profile_is_rejected(self):
        from dataclasses import replace
        profiles = dict(n3.tp.PROFILES)
        profiles["g3-1400"] = replace(profiles["g3-1400"], live_selinux_tool=False)
        with mock.patch.object(n3.tp, "PROFILES", profiles), \
                mock.patch.object(n3.vp, "shell",
                                  side_effect=self.props("e3t_zv902", "01.00.14.00", "32055")):
            with self.assertRaises(SystemExit) as cm:
                n3.check_target("SER")
        self.assertIn("not enabled for live SELinux commands", str(cm.exception))
        self.assertIsNone(n3.ACTIVE_PROFILE)

    def test_auto_selects_g3_1400_with_absent_runtime_version(self):
        err = io.StringIO()
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv902", "", "32055")), \
                contextlib.redirect_stderr(err):
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "g3-1400")
        self.assertIs(n3.ACTIVE_PROFILE, profile)
        self.assertIn("dji.prop.external_version=''", err.getvalue())

    def test_auto_selects_g3_1600_with_absent_runtime_version(self):
        err = io.StringIO()
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv902", "", "38460")), \
                contextlib.redirect_stderr(err):
            profile = n3.check_target("SER")
        self.assertEqual(profile.name, "g3-1600")
        self.assertIs(n3.ACTIVE_PROFILE, profile)
        self.assertIn("dji.prop.external_version=''", err.getvalue())

    def test_unknown_target_fails_closed(self):
        n3.ACTIVE_PROFILE = n3.tp.PROFILES["n3-0900"]
        with mock.patch.object(n3.vp, "shell",
                               side_effect=self.props("e3t_zv300", "01.00.11.00", "99999")):
            with self.assertRaises(SystemExit) as cm:
                n3.check_target("SER")
        self.assertIn("unsupported target", str(cm.exception))
        self.assertIsNone(n3.ACTIVE_PROFILE)

    def test_getprop_exception_fails_closed(self):
        with mock.patch.object(n3.vp, "shell", side_effect=OSError("adb gone")):
            with self.assertRaises(SystemExit) as cm:
                n3.check_target("SER")
        self.assertIn("cannot read target properties", str(cm.exception))
        self.assertIn("adb gone", str(cm.exception))


class SysPerfShellIntegration(unittest.TestCase):
    def setUp(self):
        self._saved = (n3.ACTIVE_PROFILE, n3._ACTIVE_SHELL_HOST,
                       n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD)
        n3.ACTIVE_PROFILE = None
        n3._ACTIVE_SHELL_HOST = n3._ACTIVE_SHELL_PORT = n3._ADB_FORWARD = None

    def tearDown(self):
        (n3.ACTIVE_PROFILE, n3._ACTIVE_SHELL_HOST,
         n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD) = self._saved

    def test_start_sys_perf_uses_transport_and_sets_active_endpoint(self):
        with mock.patch.object(n3.spt, "start_sys_perf_shell",
                               return_value=("127.0.0.1", 43210, 43210)) as start, \
                mock.patch.object(n3.vp, "rce_cmd") as rce:
            n3.services_shell_start("SER", transport="sys_perf", allow_lan=True)
        start.assert_called_once_with(serial="SER", allow_lan=True)
        rce.assert_not_called()
        self.assertEqual((n3._ACTIVE_SHELL_HOST, n3._ACTIVE_SHELL_PORT,
                          n3._ADB_FORWARD), ("127.0.0.1", 43210, 43210))

    def test_start_sys_perf_refused_without_allow_lan(self):
        with mock.patch.object(n3.spt, "start_sys_perf_shell") as start, \
                mock.patch.object(n3.vp, "rce_cmd") as rce:
            with self.assertRaises(SystemExit) as cm:
                n3.services_shell_start("SER", transport="sys_perf")
        self.assertIn("--allow-lan", str(cm.exception))
        start.assert_not_called()
        rce.assert_not_called()

    def test_start_rejects_unknown_transport(self):
        with self.assertRaises(SystemExit) as cm:
            n3.services_shell_start("SER", transport="bogus")
        self.assertIn("unknown dji_services transport", str(cm.exception))

    def test_shell_run_uses_active_forward_endpoint(self):
        n3._ACTIVE_SHELL_HOST, n3._ACTIVE_SHELL_PORT = "127.0.0.1", 43210
        sock = FakeSocket(steps=[b"uid=0(root)\n"])
        with mock.patch.object(n3.socket, "create_connection", return_value=sock) as cc:
            n3.services_shell_run("id")
        cc.assert_called_once_with(("127.0.0.1", 43210), timeout=5)

    def test_stop_sys_perf_does_not_use_rce_and_removes_forward(self):
        n3._ACTIVE_SHELL_HOST, n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD = (
            "127.0.0.1", 43210, 43210)
        with mock.patch.object(n3, "services_shell_run",
                               side_effect=OSError("closed")), \
                mock.patch.object(n3.vp, "rce_cmd") as rce, \
                mock.patch.object(n3.spt, "cleanup_sys_perf_shell") as clean, \
                contextlib.redirect_stderr(io.StringIO()) as err:
            n3.services_shell_stop("SER", transport="sys_perf")
        rce.assert_not_called()
        clean.assert_called_once_with(43210, serial="SER")
        self.assertIn("listener may remain", err.getvalue())
        self.assertIsNone(n3._ACTIVE_SHELL_HOST)
        self.assertIsNone(n3._ACTIVE_SHELL_PORT)
        self.assertIsNone(n3._ADB_FORWARD)

    def test_stop_sys_perf_warns_if_pkill_missing_without_rce(self):
        n3._ACTIVE_SHELL_HOST, n3._ACTIVE_SHELL_PORT, n3._ADB_FORWARD = (
            "127.0.0.1", 43210, 43210)
        with mock.patch.object(n3, "services_shell_run",
                               return_value="sh: pkill: not found\n"), \
                mock.patch.object(n3.vp, "rce_cmd") as rce, \
                mock.patch.object(n3.spt, "cleanup_sys_perf_shell") as clean, \
                contextlib.redirect_stderr(io.StringIO()) as err:
            n3.services_shell_stop("SER", transport="sys_perf")
        rce.assert_not_called()
        clean.assert_called_once_with(43210, serial="SER")
        self.assertIn("pkill failed", err.getvalue())


class CheckedShell(unittest.TestCase):
    def test_parses_exit_marker_and_strips_it(self):
        cases = [
            ("hello\n__ODJI_RC=0", (0, "hello\n")),
            ("no-newline__ODJI_RC=7\n", (7, "no-newline")),
            ("oops", (1, "oops")),
            ("__ODJI_RC=x\n", (1, "__ODJI_RC=x\n")),
        ]
        for out, expected in cases:
            with self.subTest(out=out):
                with mock.patch.object(n3, "services_shell_run",
                                       return_value=out) as run:
                    self.assertEqual(n3.services_shell_checked("true", idle=2), expected)
                run.assert_called_once_with(
                    f"(true); echo {n3.SHELL_RC_MARKER}$?", idle=2)


class DmsliceSysPerfInstall(unittest.TestCase):
    def setUp(self):
        self._saved_profile = n3.ACTIVE_PROFILE
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.addCleanup(setattr, n3, "ACTIVE_PROFILE", self._saved_profile)
        self.local = os.path.join(self.tmp.name, "n3_selinux_dmslice")
        with open(self.local, "wb") as f:
            f.write(b"dmslice")

    def run_with(self, *, remount=None, checked=(0, ""), device_md5="abc",
                 mount_info_error=False):
        shell_calls = []
        remount = remount if remount is not None else shell_result()

        def fake_shell(*args, serial=None, check=True, timeout=60):
            shell_calls.append(args)
            if args == ("mount", "-o", "remount,rw", "/vendor"):
                return remount
            if args == ("rm", "-f", n3.DMSLICE_STAGE):
                return shell_result()
            raise AssertionError(f"unexpected shell call: {args!r}")

        adb = mock.Mock()
        shell_checked = mock.Mock(return_value=checked)
        dev_md5 = mock.Mock(return_value=device_md5)
        shell_run = mock.Mock(return_value="")
        mount_ro = mock.Mock()
        if mount_info_error:
            mount_info = mock.Mock(side_effect=SystemExit("cannot read mount info"))
        else:
            mount_info = mock.Mock(return_value=[
                ("/dev/block/mmcblk0p16", "/vendor", "ext4", "rw,seclabel")])
        with mock.patch.object(n3.vp, "host_md5", return_value="abc"), \
                mock.patch.object(n3.vp, "adb", adb), \
                mock.patch.object(n3.vp, "shell", side_effect=fake_shell), \
                mock.patch.object(n3, "_read_mount_info", mount_info), \
                mock.patch.object(n3, "services_shell_checked", shell_checked), \
                mock.patch.object(n3.vp, "device_md5", dev_md5), \
                mock.patch.object(n3, "services_shell_run", shell_run), \
                mock.patch.object(n3, "mount_vendor_ro", mount_ro):
            exc = None
            try:
                n3.dmslice_install_sys_perf(self.local, serial="SER")
            except BaseException as e:  # noqa: BLE001
                exc = e
        return exc, adb, shell_checked, dev_md5, shell_run, mount_ro, shell_calls

    def test_success_installs_verifies_and_remounts_ro(self):
        exc, adb, shell_checked, dev_md5, shell_run, mount_ro, calls = self.run_with()
        self.assertIsNone(exc)
        adb.assert_called_once_with("push", self.local, n3.DMSLICE_STAGE,
                                    serial="SER", timeout=120)
        cmd = shell_checked.call_args.args[0]
        self.assertIn(f"cp {n3.DMSLICE_STAGE} /vendor/.n3_selinux_dmslice.tmp", cmd)
        self.assertIn(f"mv /vendor/.n3_selinux_dmslice.tmp {n3.DMSLICE}", cmd)
        self.assertIn(f"chmod 755 {n3.DMSLICE}", cmd)
        shell_checked.assert_called_once_with(cmd, idle=30)
        dev_md5.assert_called_once_with(n3.DMSLICE, serial="SER")
        self.assertIn(("mount", "-o", "remount,rw", "/vendor"), calls)
        self.assertIn(("rm", "-f", n3.DMSLICE_STAGE), calls)
        shell_run.assert_called_once_with("rm -f /vendor/.n3_selinux_dmslice.tmp")
        mount_ro.assert_called_once_with("SER")

    def test_remount_failure_stops_before_write_and_cleans_stage(self):
        exc, adb, shell_checked, _dev_md5, shell_run, mount_ro, calls = self.run_with(
            remount=shell_result(returncode=1, stderr="denied\n"))
        self.assertIsInstance(exc, SystemExit)
        self.assertIn("remount rw failed", str(exc))
        shell_checked.assert_not_called()
        self.assertIn(("rm", "-f", n3.DMSLICE_STAGE), calls)
        self.assertIn("n3_selinux_dmslice", shell_run.call_args.args[0])
        mount_ro.assert_called_once_with("SER")

    def test_remount_rc0_then_mountinfo_failure_still_remounts_ro(self):
        exc, _adb, shell_checked, _dev_md5, shell_run, mount_ro, _calls = self.run_with(
            mount_info_error=True)
        self.assertIsInstance(exc, SystemExit)
        self.assertIn("cannot read mount info", str(exc))
        shell_checked.assert_not_called()
        self.assertIn(n3.DMSLICE, shell_run.call_args.args[0])
        mount_ro.assert_called_once_with("SER")

    def test_write_failure_cleans_helper_and_remounts_ro(self):
        exc, _adb, _checked, dev_md5, shell_run, mount_ro, _calls = self.run_with(
            checked=(1, "chmod failed\n"))
        self.assertIsInstance(exc, SystemExit)
        self.assertIn("dji_services write failed", str(exc))
        dev_md5.assert_not_called()
        self.assertIn(n3.DMSLICE, shell_run.call_args.args[0])
        mount_ro.assert_called_once_with("SER")

    def test_md5_mismatch_removes_unverified_helper_and_remounts_ro(self):
        exc, _adb, _checked, _dev_md5, shell_run, mount_ro, _calls = self.run_with(
            device_md5="bad")
        self.assertIsInstance(exc, SystemExit)
        self.assertIn("md5 mismatch", str(exc))
        self.assertIn(n3.DMSLICE, shell_run.call_args.args[0])
        mount_ro.assert_called_once_with("SER")

    def test_missing_local_helper_fails_before_adb(self):
        os.unlink(self.local)
        with mock.patch.object(n3.vp, "adb") as adb:
            with self.assertRaises(SystemExit) as cm:
                n3.dmslice_install_sys_perf(self.local, serial="SER")
        self.assertIn("missing", str(cm.exception))
        adb.assert_not_called()

    def test_dmslice_install_selects_transport_by_active_profile(self):
        n3.ACTIVE_PROFILE = n3.tp.PROFILES["n3-1000"]
        with mock.patch.object(n3, "dmslice_is_installed", return_value=False), \
                mock.patch.object(n3, "dmslice_install_sys_perf") as sys_perf, \
                mock.patch.object(n3.vp, "push") as rce_push:
            n3.dmslice_install("/build", serial="SER")
        sys_perf.assert_called_once_with(os.path.join("/build", "n3_selinux_dmslice"),
                                         "SER")
        rce_push.assert_not_called()
        n3.ACTIVE_PROFILE = None
        with mock.patch.object(n3, "dmslice_is_installed", return_value=False), \
                mock.patch.object(n3, "dmslice_install_sys_perf") as sys_perf, \
                mock.patch.object(n3.vp, "push") as rce_push:
            n3.dmslice_install("/build", serial="SER")
        rce_push.assert_called_once_with(os.path.join("/build", "n3_selinux_dmslice"),
                                         n3.DMSLICE, serial="SER")
        sys_perf.assert_not_called()


class VermagicCheck(unittest.TestCase):
    def setUp(self):
        self._saved_profile = n3.ACTIVE_PROFILE
        self.addCleanup(setattr, n3, "ACTIVE_PROFILE", self._saved_profile)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def write_module(self, name, vermagic=None):
        path = os.path.join(self.tmp.name, name)
        payload = b"\x00license=MIT\x00name=n3_selinux_mod\x00"
        if vermagic is not None:
            payload += b"vermagic=" + vermagic.encode() + b"\x00"
        with open(path, "wb") as f:
            f.write(payload)
        return path

    def test_matching_vermagic_passes_for_both_modules(self):
        n3.ACTIVE_PROFILE = n3.tp.PROFILES["n3-1000"]
        for name in ("n3_selinux_permissive.ko", "n3_selinux_enforcing.ko"):
            self.write_module(name, n3.ACTIVE_PROFILE.vermagic)
        n3.verify_build_vermagic(self.tmp.name)
        self.assertEqual(
            n3.module_vermagic(os.path.join(self.tmp.name, "n3_selinux_permissive.ko")),
            n3.ACTIVE_PROFILE.vermagic,
        )

    def test_mismatched_vermagic_fails_before_load(self):
        n3.ACTIVE_PROFILE = n3.tp.PROFILES["n3-1000"]
        self.write_module("n3_selinux_permissive.ko",
                          n3.tp.PROFILES["n3-0900"].vermagic)
        self.write_module("n3_selinux_enforcing.ko", n3.ACTIVE_PROFILE.vermagic)
        with self.assertRaises(SystemExit) as cm:
            n3.verify_build_vermagic(self.tmp.name)
        self.assertIn("does not match target n3-1000", str(cm.exception))
        self.assertIn("--target n3-1000", str(cm.exception))

    def test_missing_module_or_vermagic_fails(self):
        n3.ACTIVE_PROFILE = n3.tp.PROFILES["n3-0900"]
        with self.assertRaises(SystemExit) as cm:
            n3.verify_build_vermagic(self.tmp.name)
        self.assertIn("missing", str(cm.exception))
        self.write_module("n3_selinux_permissive.ko", None)
        self.write_module("n3_selinux_enforcing.ko", n3.ACTIVE_PROFILE.vermagic)
        with self.assertRaises(SystemExit) as cm:
            n3.verify_build_vermagic(self.tmp.name)
        self.assertIn("missing vermagic", str(cm.exception))


class Hashing(unittest.TestCase):
    def test_zeros_sha_matches_file_of_zeros(self):
        size = 4 << 20
        with tempfile.NamedTemporaryFile() as f:
            f.write(b"\0" * size)
            f.flush()
            self.assertEqual(n3.zeros_sha256(size), n3.file_sha256(f.name))

    def test_zeros_sha_is_hashlib_zeros(self):
        self.assertEqual(n3.zeros_sha256(8192), hashlib.sha256(b"\0" * 8192).hexdigest())


@unittest.skipUnless(shutil.which("mke2fs") and shutil.which("debugfs"),
                     "e2fsprogs (mke2fs, debugfs) not installed")
class Ext4Label(unittest.TestCase):
    """The build relies on debugfs storing the SELinux label in the image."""

    def test_label_round_trip(self):
        with tempfile.TemporaryDirectory() as d:
            img = os.path.join(d, "img")
            def mkfs(features):
                return subprocess.run(
                    ["mke2fs", "-q", "-F", "-t", "ext4", "-b", "4096", "-O", features,
                     "-I", "256", img, "1024"], capture_output=True).returncode
            # Same fallback as the build: orphan_file needs e2fsprogs 1.47.
            if mkfs("^has_journal,^metadata_csum,^64bit,^orphan_file"):
                self.assertEqual(mkfs("^has_journal,^metadata_csum,^64bit"), 0)
            ctx = os.path.join(d, "ctx")
            with open(ctx, "wb") as f:
                f.write(LABEL.encode() + b"\0")
            subprocess.run(
                ["debugfs", "-w", "-R", f"ea_set -f {ctx} / security.selinux", img],
                check=True, capture_output=True)
            out = subprocess.run(
                ["debugfs", "-R", "ea_list /", img],
                check=True, capture_output=True, text=True).stdout
            self.assertIn("security.selinux", out)


if __name__ == "__main__":
    unittest.main()
