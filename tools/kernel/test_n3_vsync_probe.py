"""Host tests for the N3 0900 passive VOP VSync/TE/config kprobe module."""

from __future__ import annotations

import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import build_kernel_module as bkm  # noqa: E402
import kernel_exports as ke  # noqa: E402

SOURCE = HERE / "n3_vsync_probe.c"
SYMVERS = HERE / "n3_vsync_probe_symvers.txt"
EXPECTED_VERMAGIC = (
    "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64"
)
EXPECTED_EXPORTS = {
    "__stack_chk_fail": "EXPORT_SYMBOL",
    "__stack_chk_guard": "EXPORT_SYMBOL",
    "_raw_spin_lock_irqsave": "EXPORT_SYMBOL",
    "_raw_spin_unlock_irqrestore": "EXPORT_SYMBOL",
    "ktime_get_mono_fast_ns": "EXPORT_SYMBOL_GPL",
    "printk": "EXPORT_SYMBOL",
    "proc_create": "EXPORT_SYMBOL",
    "proc_remove": "EXPORT_SYMBOL",
    "register_kprobe": "EXPORT_SYMBOL_GPL",
    "seq_lseek": "EXPORT_SYMBOL",
    "seq_printf": "EXPORT_SYMBOL",
    "seq_read": "EXPORT_SYMBOL",
    "single_open": "EXPORT_SYMBOL",
    "single_release": "EXPORT_SYMBOL",
    "unregister_kprobe": "EXPORT_SYMBOL_GPL",
}
EXPECTED_SYMBOLS = {
    "lcdc_vop_irq_vsync_process": ("0xffffffc010456c54", "EXPORT_SYMBOL"),
    "lcdc_vop_irq_te_in_process": ("0xffffffc010451b80", "EXPORT_SYMBOL"),
    "lcdc_vop_irq_config_process": ("0xffffffc01045b6bc", "EXPORT_SYMBOL"),
}

_SAFE_ROOT = (
    Path(os.environ["OPENDJI_SAFE_ROOT"])
    if os.environ.get("OPENDJI_SAFE_ROOT")
    else None
)
_ARCHIVE_ROOT = (
    Path(os.environ["OPENDJI_ARCHIVE_ARTIFACTS"])
    if os.environ.get("OPENDJI_ARCHIVE_ARTIFACTS")
    else None
)
N3_0900_IMAGE = (
    _SAFE_ROOT / "zv300/gap_run/plaintext/p3/production_kernel_Image.bin"
    if _SAFE_ROOT
    else Path("/nonexistent/production_kernel_Image.bin")
)
N3_0900_KHEADERS = (
    _ARCHIVE_ROOT / "zv300-0900/root/lib/modules/kheaders.ko"
    if _ARCHIVE_ROOT
    else Path("/nonexistent/kheaders.ko")
)


class VsyncSourcePolicyTests(unittest.TestCase):
    def setUp(self):
        self.source = SOURCE.read_text()
        self.code = re.sub(r"/\*.*?\*/", "", self.source, flags=re.S)
        self.code = re.sub(r"//[^\n]*", "", self.code)

    def test_passive_vop_irq_kprobes(self):
        for symbol in EXPECTED_SYMBOLS:
            self.assertIn(f'.symbol_name = "{symbol}"', self.code)
        self.assertIn("N3_VSYNC_EXPECTED_VSYNC  0xffffffc010456c54UL", self.code)
        self.assertIn("N3_VSYNC_EXPECTED_TE_IN  0xffffffc010451b80UL", self.code)
        self.assertIn("N3_VSYNC_EXPECTED_CONFIG 0xffffffc01045b6bcUL", self.code)
        self.assertIn("register_kprobe(&n3_vsync_slots[i].kp)", self.code)
        self.assertIn("unregister_kprobe(&n3_vsync_slots[i].kp)", self.code)
        self.assertIn("ktime_get_mono_fast_ns()", self.code)
        self.assertNotIn("dji_display_", self.code)

    def test_preempt_rt_safe_bounded_ring(self):
        self.assertIn("DEFINE_RAW_SPINLOCK(n3_vsync_lock)", self.code)
        self.assertIn("raw_spin_lock_irqsave", self.code)
        self.assertIn("raw_spin_unlock_irqrestore", self.code)
        self.assertNotRegex(self.code, r"(?<![A-Za-z0-9_])(spin_lock\w*|rt_spin_\w*)\s*\(")
        self.assertIn("#define N3_VSYNC_RING_SIZE 256U", self.code)
        self.assertIn('proc_create("n3_vsync_probe", 0444', self.code)
        self.assertIn("proc_remove(n3_vsync_proc)", self.code)
        self.assertIn("raw_spin_unlock_irqrestore(&n3_vsync_lock, flags);\n\treturn 0;",
                      self.code)

    def test_no_writes_or_mutating_calls(self):
        forbidden = re.compile(
            r"(?<![A-Za-z0-9_])("
            r"(?:__raw_)?write[bwlq](?:_relaxed)?|iowrite\w*|memcpy_toio|memset_io"
            r"|ioremap\w*|iounmap|filp_open|kernel_write|kernel_read"
            r"|kexec\w*|reboot\w*|call_usermodehelper\w*"
            r"|mmcblk0boot[01]?|rpmb"
            r")"
            r"(?![A-Za-z0-9_])"
        )
        self.assertEqual(sorted({m.group(1) for m in forbidden.finditer(self.code)}), [])
        self.assertIn('MODULE_LICENSE("GPL v2")', self.code)


class VsyncSymversTests(unittest.TestCase):
    def test_symvers_policy(self):
        self.assertEqual(bkm.parse_symvers(SYMVERS), EXPECTED_EXPORTS)


@unittest.skipUnless(
    N3_0900_IMAGE.is_file() and N3_0900_KHEADERS.is_file(),
    "N3 0900 image/kheaders artifacts not present",
)
class VsyncRealArtifactsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-vsync-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def test_export_table_matches_baseline_addresses(self):
        report = ke.parse_image(N3_0900_IMAGE, "n3-0900")
        exports = report.export_map()
        for symbol, (address, export_type) in EXPECTED_SYMBOLS.items():
            entry = exports.get(symbol)
            self.assertIsNotNone(entry, symbol)
            self.assertEqual(hex(entry.value), address, symbol)
            expected_license = (ke.LICENSE_GPL_ONLY if export_type == "EXPORT_SYMBOL_GPL"
                                else ke.LICENSE_NON_GPL)
            self.assertEqual(entry.license, expected_license, symbol)
        for symbol, export_type in EXPECTED_EXPORTS.items():
            entry = exports.get(symbol)
            self.assertIsNotNone(entry, symbol)
            expected_license = (ke.LICENSE_GPL_ONLY if export_type == "EXPORT_SYMBOL_GPL"
                                else ke.LICENSE_NON_GPL)
            self.assertEqual(entry.license, expected_license, symbol)

    @unittest.skipUnless(
        shutil.which("clang") and shutil.which("ld.lld")
        and (shutil.which("llvm-readelf") or shutil.which("readelf")),
        "clang, ld.lld and readelf/llvm-readelf are required",
    )
    def test_real_kheaders_build(self):
        out = self.root / "n3_vsync_probe.ko"
        args = [
            "--kheaders", str(N3_0900_KHEADERS),
            "--source", str(SOURCE),
            "--module-name", "n3_vsync_probe",
            "--symvers", str(SYMVERS),
            "--out", str(out),
            "--work-dir", str(self.root / "work"),
        ]
        report = bkm.build_and_verify(bkm.build_arg_parser().parse_args(args))
        self.assertEqual(report["built_modinfo"]["license"], "GPL v2")
        self.assertEqual(report["built_modinfo"]["name"], "n3_vsync_probe")
        self.assertEqual(report["expected_vermagic"], EXPECTED_VERMAGIC)
        self.assertEqual(set(report["undefined_symbols"]), set(EXPECTED_EXPORTS))
        elf = bkm.ELFFile(out)
        self.assertNotIn("__versions", elf.sections_by_name)
        self.assertNotIn(".module_sig", elf.sections_by_name)


if __name__ == "__main__":
    unittest.main()
