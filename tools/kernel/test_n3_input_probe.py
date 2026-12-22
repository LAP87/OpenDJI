"""Host tests for the N3 0900 read-only input_handler observer module."""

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

SOURCE = HERE / "n3_input_probe.c"
SYMVERS = HERE / "n3_input_probe_symvers.txt"
EXPECTED_VERMAGIC = (
    "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64"
)
EXPECTED_EXPORTS = {
    "_raw_spin_lock_irqsave": "EXPORT_SYMBOL",
    "_raw_spin_unlock_irqrestore": "EXPORT_SYMBOL",
    "input_close_device": "EXPORT_SYMBOL",
    "input_open_device": "EXPORT_SYMBOL",
    "input_register_handle": "EXPORT_SYMBOL",
    "input_register_handler": "EXPORT_SYMBOL",
    "input_unregister_handle": "EXPORT_SYMBOL",
    "input_unregister_handler": "EXPORT_SYMBOL",
    "kfree": "EXPORT_SYMBOL",
    "kmalloc_caches": "EXPORT_SYMBOL",
    "kmem_cache_alloc": "EXPORT_SYMBOL",
    "ktime_get_mono_fast_ns": "EXPORT_SYMBOL_GPL",
    "printk": "EXPORT_SYMBOL",
    "proc_create": "EXPORT_SYMBOL",
    "proc_remove": "EXPORT_SYMBOL",
    "seq_lseek": "EXPORT_SYMBOL",
    "seq_printf": "EXPORT_SYMBOL",
    "seq_read": "EXPORT_SYMBOL",
    "single_open": "EXPORT_SYMBOL",
    "single_release": "EXPORT_SYMBOL",
    "strcmp": "EXPORT_SYMBOL",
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


class InputProbeSourcePolicyTests(unittest.TestCase):
    def setUp(self):
        self.source = SOURCE.read_text()
        self.code = re.sub(r"/\*.*?\*/", "", self.source, flags=re.S)
        self.code = re.sub(r"//[^\n]*", "", self.code)

    def test_passive_observer_never_consumes_or_injects(self):
        self.assertNotIn(".filter", self.code)
        self.assertNotIn("input_grab_device", self.code)
        self.assertNotIn("input_inject_event", self.code)
        self.assertNotIn("input_event(", self.code)
        self.assertNotIn("uinput", self.code)
        self.assertNotIn("EVIOCGRAB", self.code)
        self.assertIn(".event = n3_input_event_cb", self.code)
        self.assertIn("if (type != EV_KEY)", self.code)
        self.assertIn('strcmp(dev->name, "gpio_keys")', self.code)
        self.assertIn('strcmp(dev->name, "omc_keys")', self.code)
        # input_attach_handler walks handler->id_table unconditionally.
        self.assertIn("static const struct input_device_id n3_input_ids[]", self.code)
        self.assertIn("INPUT_DEVICE_ID_MATCH_EVBIT", self.code)
        self.assertIn(".id_table = n3_input_ids", self.code)

    def test_handle_lifecycle_balanced(self):
        self.assertIn("input_register_handler(&n3_input_handler)", self.code)
        self.assertIn("input_unregister_handler(&n3_input_handler)", self.code)
        self.assertIn("input_register_handle(handle)", self.code)
        self.assertIn("input_unregister_handle(handle)", self.code)
        self.assertIn("input_open_device(handle)", self.code)
        self.assertIn("input_close_device(handle)", self.code)
        self.assertIn("kfree(handle)", self.code)
        self.assertIn("kzalloc(sizeof(*handle), GFP_KERNEL)", self.code)
        self.assertNotIn("mutex_lock", self.code)

    def test_preempt_rt_safe_bounded_ring(self):
        self.assertIn("DEFINE_RAW_SPINLOCK(n3_input_lock)", self.code)
        self.assertIn("raw_spin_lock_irqsave", self.code)
        self.assertIn("raw_spin_unlock_irqrestore", self.code)
        self.assertNotRegex(self.code, r"(?<![A-Za-z0-9_])(spin_lock\w*|rt_spin_\w*)\s*\(")
        self.assertIn("#define N3_INPUT_RING_SIZE 256U", self.code)
        self.assertIn('proc_create("n3_input_probe", 0444', self.code)
        self.assertIn("proc_remove(n3_input_proc)", self.code)

    def test_no_writes(self):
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


class InputProbeSymversTests(unittest.TestCase):
    def test_symvers_policy(self):
        self.assertEqual(bkm.parse_symvers(SYMVERS), EXPECTED_EXPORTS)


@unittest.skipUnless(
    N3_0900_IMAGE.is_file() and N3_0900_KHEADERS.is_file(),
    "N3 0900 image/kheaders artifacts not present",
)
class InputProbeRealArtifactsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-input-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def test_export_table_matches_policy(self):
        report = ke.parse_image(N3_0900_IMAGE, "n3-0900")
        exports = report.export_map()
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
        out = self.root / "n3_input_probe.ko"
        args = [
            "--kheaders", str(N3_0900_KHEADERS),
            "--source", str(SOURCE),
            "--module-name", "n3_input_probe",
            "--symvers", str(SYMVERS),
            "--out", str(out),
            "--work-dir", str(self.root / "work"),
        ]
        report = bkm.build_and_verify(bkm.build_arg_parser().parse_args(args))
        self.assertEqual(report["built_modinfo"]["license"], "GPL v2")
        self.assertEqual(report["built_modinfo"]["name"], "n3_input_probe")
        self.assertEqual(report["expected_vermagic"], EXPECTED_VERMAGIC)
        self.assertEqual(set(report["undefined_symbols"]), set(EXPECTED_EXPORTS))
        elf = bkm.ELFFile(out)
        self.assertNotIn("__versions", elf.sections_by_name)
        self.assertNotIn(".module_sig", elf.sections_by_name)


if __name__ == "__main__":
    unittest.main()
