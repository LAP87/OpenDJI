"""Host-side tests for g3_storage_check.py (no device or artifacts needed)."""
from __future__ import annotations

import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import g3_storage_check as check  # noqa: E402


class TestG3StorageCheck(unittest.TestCase):
    def test_zeros_sha256_matches_hashlib(self):
        import hashlib

        self.assertEqual(
            check.zeros_sha256(4 << 20),
            hashlib.sha256(b"\0" * (4 << 20)).hexdigest(),
        )

    def test_rejects_non_ext4(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "empty.img")
            with open(p, "wb") as f:
                f.write(b"\0" * 2048)
            with self.assertRaises(ValueError):
                check.inspect_ext4(p)

    @unittest.skipUnless(shutil.which("mke2fs"), "mke2fs not installed")
    def test_ext4_geometry_and_truncation(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "vendor.img")
            size = 144 << 20
            with open(path, "wb") as f:
                os.ftruncate(f.fileno(), size)
            if os.system(
                f"mke2fs -q -F -t ext4 -b 4096 -I 256 -O ^has_journal "
                f"-L test {path} 36864 >/dev/null 2>&1"
            ) != 0:
                self.skipTest("mke2fs could not create test image")
            r = check.inspect_ext4(path)
            self.assertEqual(r["block_size"], 4096)
            self.assertEqual(r["block_count"], 36864)
            self.assertEqual(r["shortfall_bytes"], 0)
            self.assertTrue(r["slice"]["all_zero"])
            self.assertEqual(r["slice"]["nonzero_bytes"], 0)
            self.assertEqual(r["slice"]["read_bytes"], 4 << 20)
            self.assertEqual(r["slice"]["sectors"], 8192)
            self.assertEqual(r["slice"]["sector_start"], 124 * 2048)
            self.assertEqual(r["slice"]["bitmap_used_blocks"], 0)
            # A truncated tail (as in the G3 1400 OTA vendor.img) is reported.
            with open(path, "r+b") as f:
                f.truncate(size - 4096)
            r2 = check.inspect_ext4(path)
            self.assertEqual(r2["shortfall_bytes"], 4096)
            self.assertEqual(r2["slice"]["read_bytes"], 4 << 20)


if __name__ == "__main__":
    unittest.main()
