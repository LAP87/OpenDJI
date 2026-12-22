"""Host-side tests for n3_selinux. No device or cross toolchain needed. The label
test is skipped when e2fsprogs is not installed."""
import hashlib
import os
import shutil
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
        stubs = {
            "dmslice_is_installed": lambda serial=None: True,
            "dmslice_install": lambda build, serial=None: None,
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

    def read_as(self, sha, label):
        patcher = mock.patch.object(n3, "vendor_slice_read", lambda vs: (sha, label))
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_restore_leaves_foreign_data(self):
        self.read_as("f" * 64, "")
        with mock.patch.object(n3.vp, "shell"):
            with self.assertRaises(SystemExit):
                n3.cmd_restore(self.args)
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
