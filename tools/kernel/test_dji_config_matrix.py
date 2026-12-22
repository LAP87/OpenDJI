"""Offline tests for tools/kernel/dji_config_matrix.py (no artifacts needed)."""
from __future__ import annotations

import io
import lzma
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import dji_config_matrix as dcm  # noqa: E402


def make_kheaders(path: Path, autoconf: str) -> None:
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w") as tf:
        data = autoconf.encode()
        info = tarfile.TarInfo("./include/generated/autoconf.h")
        info.size = len(data)
        tf.addfile(info, io.BytesIO(data))
    compressed = lzma.compress(buf.getvalue())
    path.write_bytes(b"ELF" + compressed + b"trailing-bytes")


class TestDjiConfigMatrix(unittest.TestCase):
    def test_extract_parse_and_matrix(self):
        with tempfile.TemporaryDirectory() as tmp:
            a = Path(tmp) / "a.ko"
            b = Path(tmp) / "b.ko"
            make_kheaders(
                a,
                "#define CONFIG_DEVMEM_ADDR_LIMIT 1\n"
                "#define CONFIG_RT_MON 1\n"
                "#define CONFIG_LSM \"capability,selinux\"\n",
            )
            make_kheaders(
                b,
                "#define CONFIG_DJI_STRICT_MEM 1\n"
                "#define CONFIG_DEVMEM_ADDR_LIMIT 1\n",
            )
            matrix = dcm.build_matrix(
                [("N3", a), ("G3", b)],
                ("CONFIG_DEVMEM_ADDR_LIMIT", "CONFIG_RT_MON",
                 "CONFIG_DJI_STRICT_MEM", "CONFIG_LSM"),
            )
            self.assertEqual(matrix["N3"]["CONFIG_DEVMEM_ADDR_LIMIT"], "1")
            self.assertEqual(matrix["N3"]["CONFIG_RT_MON"], "1")
            self.assertEqual(matrix["N3"]["CONFIG_DJI_STRICT_MEM"], "absent")
            self.assertEqual(matrix["N3"]["CONFIG_LSM"], '"capability,selinux"')
            self.assertEqual(matrix["G3"]["CONFIG_DEVMEM_ADDR_LIMIT"], "1")
            self.assertEqual(matrix["G3"]["CONFIG_RT_MON"], "absent")
            tsv = dcm.format_matrix(
                matrix,
                ("CONFIG_DEVMEM_ADDR_LIMIT", "CONFIG_RT_MON"),
                "tsv",
            )
            self.assertIn("config\tN3\tG3", tsv)
            self.assertIn("CONFIG_RT_MON\t1\tabsent", tsv)
            md = dcm.format_matrix(
                matrix,
                ("CONFIG_DEVMEM_ADDR_LIMIT", "CONFIG_RT_MON"),
                "md",
            )
            self.assertTrue(md.startswith("| Config | N3 | G3 |"))

    def test_bad_archive(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "bad.ko"
            bad.write_bytes(b"not an xz stream")
            with self.assertRaises(dcm.ConfigArchiveError):
                dcm.extract_autoconf(bad)

    def test_kallsyms_export_status(self):
        text = "\n".join([
            "R 0xffffffc010e2ecc8 0xe2ecc8 __start___ksymtab",
            "R 0xffffffc010e30000 0xe30000 __stop___ksymtab",
            "R 0xffffffc010e30000 0xe30000 __start___ksymtab_gpl",
            "R 0xffffffc010e40000 0xe40000 __stop___ksymtab_gpl",
            "R 0xffffffc010e2f000 0xe2f000 __ksymtab_foo",
            "R 0xffffffc010e38000 0xe38000 __ksymtab_gpl_only",
            "T 0xffffffc010010000 0x10000 foo",
            "",
        ])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "syms.txt"
            path.write_text(text)
            syms = dcm.parse_kallsyms(path)
            bounds = dcm.export_bounds(syms)
            self.assertEqual(bounds["__start___ksymtab"], 0xFFFFFFC010E2ECC8)
            foo = dcm.export_status(syms, "foo")
            self.assertEqual(foo["class"], "non-GPL")
            self.assertEqual(foo["address"], 0xFFFFFFC010010000)
            gpl = dcm.export_status(syms, "gpl_only")
            self.assertEqual(gpl["class"], "GPL-only")
            self.assertFalse(dcm.export_status(syms, "nope")["exported"])


if __name__ == "__main__":
    unittest.main()
