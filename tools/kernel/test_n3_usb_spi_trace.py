"""Host tests for the N3 0900 passive USB/SPI/GPIO/VSync kprobe module."""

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

SOURCE = HERE / "n3_usb_spi_trace.c"
SYMVERS = HERE / "n3_usb_spi_trace_symvers.txt"
EXPECTED_VERMAGIC = (
    "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64"
)
EXPECTED_EXPORTS = {
    "_raw_spin_lock_irqsave": "EXPORT_SYMBOL",
    "_raw_spin_unlock_irqrestore": "EXPORT_SYMBOL",
    "gpio_to_desc": "EXPORT_SYMBOL_GPL",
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
EXPECTED_TARGETS = {
    "usb_submit_urb": ("0xffffffc010624bfc", "EXPORT_SYMBOL_GPL"),
    "usb_hcd_giveback_urb": ("0xffffffc0106220b0", "EXPORT_SYMBOL_GPL"),
    "spislave_sync_xfer": ("0xffffffc0105f9ea0", "EXPORT_SYMBOL_GPL"),
    "gpiod_set_value_cansleep": ("0xffffffc01040e480", "EXPORT_SYMBOL_GPL"),
    "gpiod_set_value": ("0xffffffc01040e620", "EXPORT_SYMBOL_GPL"),
    "gpiod_set_raw_value_cansleep": ("0xffffffc01040e6e0", "EXPORT_SYMBOL_GPL"),
    "gpiod_set_raw_value": ("0xffffffc01040ecfc", "EXPORT_SYMBOL_GPL"),
    "dji_display_wait_vsync": ("0xffffffc0104417f8", "EXPORT_SYMBOL"),
}
EXPECTED_NONEXPORTED_TARGETS = {
    "dw_slave_irq": "0xffffffc0105fada0",
}
OPTIONAL_TARGETS = (
    "dma_rx_done_irq_rear",
    "spislave_nrf52810_irq",
    "spislave_nrf52810_write",
    "spislave_nrf52810_read",
    "spislave_nrf52810_ioctl",
)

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


class UsbSpiTraceSourcePolicyTests(unittest.TestCase):
    def setUp(self):
        self.source = SOURCE.read_text()
        self.code = re.sub(r"/\*.*?\*/", "", self.source, flags=re.S)
        self.code = re.sub(r"//[^\n]*", "", self.code)
        # Strings are only probe target names/proc output, not calls.
        self.no_strings = re.sub(r'"(?:\\.|[^"\\])*"', '""', self.code)

    def test_required_and_optional_probe_targets(self):
        for symbol, (address, _) in EXPECTED_TARGETS.items():
            self.assertIn(f'.symbol_name = "{symbol}"', self.code)
            self.assertIn(f"{address}UL", self.code)
        for symbol, address in EXPECTED_NONEXPORTED_TARGETS.items():
            self.assertIn(f'.symbol_name = "{symbol}"', self.code)
            self.assertIn(f"{address}UL", self.code)
        for symbol in OPTIONAL_TARGETS:
            self.assertIn(f'.symbol_name = "{symbol}"', self.code)
        self.assertIn(".required = 0", self.code)
        self.assertIn("register_kprobe(&slot->kp)", self.code)
        self.assertIn("unregister_kprobe(&n3_slots[i].kp)", self.code)
        self.assertIn("n3_unregister_all();", self.code)
        self.assertIn("gpio_to_desc(n3_gpio_pins[i])", self.code)
        self.assertIn("{ 0, 96, 99 }", self.code)

    def test_passive_no_target_calls(self):
        # After removing strings/comments, target functions must never be called.
        forbidden_calls = re.compile(
            r"(?<![A-Za-z0-9_])("
            r"usb_submit_urb|usb_hcd_giveback_urb|usb_alloc_urb|usb_kill_urb"
            r"|usb_free_urb|usb_register_driver|usb_alloc_streams"
            r"|spi_async|spi_async_locked|spi_sync|spi_sync_locked"
            r"|spislave_sync_xfer|spislave_transfer_msg|spislave_map_xfer"
            r"|spislave_nrf52810_\w+"
            r"|gpiod_set_value\w*|gpiod_get_value\w*|gpiod_set_raw_value\w*"
            r"|gpiod_direction_output\w*|gpio_set_value\w*"
            r"|dji_display_wait_vsync|dji_display_\w+"
            r")\s*\("
        )
        self.assertEqual(sorted({m.group(1) for m in forbidden_calls.finditer(self.no_strings)}), [])
        self.assertIn("MODULE_LICENSE(\"GPL v2\")", self.code)

    def test_preempt_rt_safe_bounded_ring_and_proc(self):
        self.assertIn("DEFINE_RAW_SPINLOCK(n3_lock)", self.code)
        self.assertIn("raw_spin_lock_irqsave", self.code)
        self.assertIn("raw_spin_unlock_irqrestore", self.code)
        self.assertNotRegex(self.no_strings, r"(?<![A-Za-z0-9_])(spin_lock\w*|rt_spin_\w*)\s*\(")
        self.assertIn("#define N3_TRACE_RING_SIZE 256U", self.code)
        self.assertIn("n3_head = (n3_head + 1U) & (N3_TRACE_RING_SIZE - 1U);", self.code)
        self.assertIn('proc_create("n3_usb_spi_trace", 0444, NULL, &n3_trace_fops)', self.code)
        self.assertIn("proc_remove(n3_proc)", self.code)
        self.assertIn("status = urb->unlinked ? urb->unlinked : raw_status;", self.code)
        self.assertIn("N3_USB_VID 0x2ca3", self.code)
        self.assertIn("N3_USB_PID 0x1020", self.code)

    def test_no_writes_or_mutating_calls(self):
        forbidden = re.compile(
            r"(?<![A-Za-z0-9_])("
            r"(?:__raw_)?write[bwlq](?:_relaxed)?|iowrite\w*|memcpy_toio|memset_io"
            r"|ioremap\w*|iounmap|filp_open|kernel_write|kernel_read"
            r"|kexec\w*|reboot\w*|call_usermodehelper\w*|kernel_read"
            r"|mmcblk0boot[01]?|rpmb|debugfs_create\w*|device_attr\w*"
            r"|request_gpio\w*|gpio_request\w*|gpio_export|gpio_direction\w*"
            r")"
            r"(?![A-Za-z0-9_])"
        )
        self.assertEqual(sorted({m.group(1) for m in forbidden.finditer(self.no_strings)}), [])
        self.assertNotRegex(self.source, r"\.procname|seq_printf\([^\n]*%p")
        self.assertIn("read_only=1", self.source)


class UsbSpiTraceSymversTests(unittest.TestCase):
    def test_symvers_policy(self):
        self.assertEqual(bkm.parse_symvers(SYMVERS), EXPECTED_EXPORTS)


@unittest.skipUnless(
    N3_0900_IMAGE.is_file() and N3_0900_KHEADERS.is_file(),
    "N3 0900 image/kheaders artifacts not present",
)
class UsbSpiTraceRealArtifactsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-usb-spi-trace-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def test_export_table_matches_baseline_addresses(self):
        report = ke.parse_image(N3_0900_IMAGE, "n3-0900")
        exports = report.export_map()
        for symbol, export_type in EXPECTED_EXPORTS.items():
            entry = exports.get(symbol)
            self.assertIsNotNone(entry, symbol)
            expected_license = (ke.LICENSE_GPL_ONLY if export_type == "EXPORT_SYMBOL_GPL"
                                else ke.LICENSE_NON_GPL)
            self.assertEqual(entry.license, expected_license, symbol)
        for symbol, (address, export_type) in EXPECTED_TARGETS.items():
            entry = exports.get(symbol)
            self.assertIsNotNone(entry, symbol)
            self.assertEqual(hex(entry.value), address, symbol)
            expected_license = (ke.LICENSE_GPL_ONLY if export_type == "EXPORT_SYMBOL_GPL"
                                else ke.LICENSE_NON_GPL)
            self.assertEqual(entry.license, expected_license, symbol)

    @unittest.skipUnless(
        shutil.which("clang") and shutil.which("ld.lld")
        and (shutil.which("llvm-readelf") or shutil.which("readelf")),
        "clang, ld.lld and readelf/llvm-readelf are required",
    )
    def test_real_kheaders_build(self):
        out = self.root / "n3_usb_spi_trace.ko"
        args = [
            "--kheaders", str(N3_0900_KHEADERS),
            "--source", str(SOURCE),
            "--module-name", "n3_usb_spi_trace",
            "--symvers", str(SYMVERS),
            "--out", str(out),
            "--work-dir", str(self.root / "work"),
        ]
        report = bkm.build_and_verify(bkm.build_arg_parser().parse_args(args))
        self.assertEqual(report["built_modinfo"]["license"], "GPL v2")
        self.assertEqual(report["built_modinfo"]["name"], "n3_usb_spi_trace")
        self.assertEqual(report["expected_vermagic"], EXPECTED_VERMAGIC)
        self.assertEqual(set(report["undefined_symbols"]), set(EXPECTED_EXPORTS))
        elf = bkm.ELFFile(out)
        self.assertNotIn("__versions", elf.sections_by_name)
        self.assertNotIn(".module_sig", elf.sections_by_name)


if __name__ == "__main__":
    unittest.main()
