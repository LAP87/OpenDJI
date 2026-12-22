"""Host tests for the N3 0900 read-only SD-OS diagnostic probe.

Always-on tests check the source safety invariants and the committed baseline
header/symvers consistency. Real-artifact tests regenerate the baseline and
build the module against the stock N3 0900 kheaders.ko; they run only when
OPENDJI_SAFE_ROOT and OPENDJI_ARCHIVE_ARTIFACTS point at the local artifact
trees (the same opt-in variables as test_kernel_exports.py) and are skipped in
CI without vendor artifacts.
"""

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
import n3_probe_baseline as baseline  # noqa: E402

SOURCE = HERE / "n3_ro_probe.c"
HEADER = HERE / baseline.HEADER_NAME
SYMVERS = HERE / baseline.SYMVERS_NAME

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
N3_0900_FDT = (
    _SAFE_ROOT / "zv300/gap_run/plaintext/live_n3/fdt_sys.bin"
    if _SAFE_ROOT
    else Path("/nonexistent/fdt_sys.bin")
)


class SourcePolicyTests(unittest.TestCase):
    def setUp(self):
        self.source = SOURCE.read_text()

    def test_missing_or_too_small_header_guard(self):
        self.assertTrue(self.source.startswith("// SPDX-License-Identifier: GPL-2.0"))
        self.assertIn('#include "n3_probe_baseline.h"', self.source)

    def test_no_mmio_or_kernel_data_writes(self):
        # Scan code only; comments explain what the probe deliberately avoids.
        code = re.sub(r"/\*.*?\*/", "", self.source, flags=re.S)
        code = re.sub(r"//[^\n]*", "", code)
        forbidden = re.compile(
            r"(?<![A-Za-z0-9_])("
            r"(?:__raw_)?write[bwlq](?:_relaxed)?"
            r"|iowrite\w*"
            r"|memcpy_toio|memset_io"
            r"|request_mem_region|release_mem_region"
            r"|filp_open|kernel_write|kernel_read"
            r"|kexec\w*|reboot\w*|call_usermodehelper\w*"
            r"|mmcblk0boot[01]?|rpmb"
            r"|pm_runtime_get_sync|pm_runtime_resume|pm_runtime_put_sync"
            r"|clk_prepare_enable|clk_enable|clk_disable|clk_unprepare|clk_set_rate"
            r")"
            r"(?![A-Za-z0-9_])"
        )
        hits = sorted({m.group(1) for m in forbidden.finditer(code)})
        self.assertEqual(hits, [], f"forbidden kernel/MMIO operation tokens: {hits}")

    def test_read_only_helpers_present(self):
        self.assertIn("probe_kernel_read(", self.source)
        self.assertIn("iounmap(", self.source)
        self.assertIn("readl(", self.source)
        self.assertIn('MODULE_LICENSE("GPL v2")', self.source)
        self.assertEqual(self.source.count("ioremap("), 1)
        # ioremap( is a macro expanding to __ioremap; ensure it is used only
        # with the fixed probe table and paired iounmap in the same function.
        self.assertIn("base = ioremap(probe->phys, probe->size);", self.source)

    def test_kprobe_resolution_is_transient_and_balanced(self):
        self.assertIn("register_kprobe(&n3_anchor_probe)", self.source)
        self.assertIn("unregister_kprobe(&n3_anchor_probe)", self.source)
        self.assertLess(
            self.source.index("register_kprobe(&n3_anchor_probe)"),
            self.source.index("unregister_kprobe(&n3_anchor_probe)"),
        )
        self.assertIn(".pre_handler = n3_kprobe_noop_pre", self.source)
        self.assertNotIn("pre_handler = NULL", self.source)
        start = self.source.index("static int n3_kprobe_noop_pre")
        end = self.source.index("}", start)
        self.assertIn("return 0;", self.source[start:end])

    def test_mmio_reads_are_runtime_pm_guarded_before_ioremap(self):
        start = self.source.index("static void n3_probe_mmio(")
        end = self.source.index("static void n3_probe_bl_ops(", start)
        body = self.source[start:end]
        guard = body.index("pm_runtime_get_if_in_use(&pdev->dev)")
        map_call = body.index("base = ioremap(probe->phys, probe->size);")
        unmap = body.index("iounmap(base);")
        release = body.index("pm_runtime_put_noidle(&pdev->dev)")
        self.assertLess(guard, map_call)
        self.assertLess(map_call, unmap)
        self.assertLess(unmap, release)
        self.assertIn("SKIPPED_GATED", body)
        self.assertIn("SKIPPED_UNBOUND", body)
        self.assertIn("IS_ERR(base)", body)

    def test_one_shot_init_returns_canceled(self):
        init = self.source.index("static int __init n3_ro_probe_init")
        end = self.source.index("module_init(n3_ro_probe_init)", init)
        body = self.source[init:end]
        self.assertIn("return -ECANCELED;", body)
        self.assertIn("n3_probe_bl_ops();", body)
        self.assertIn("n3_probe_clocks();", body)
        self.assertIn("n3_probe_mmio(&n3_mmio_probes[i]);", body)


class CommittedBaselineTests(unittest.TestCase):
    def test_header_matches_witness_and_exports(self):
        text = HEADER.read_text()
        macros = dict(re.findall(r"^#define\s+(\w+)\s+(.+)$", text, re.M))
        self.assertEqual(macros["N3_PROBE_IMAGE_SHA256"],
                         f'"{baseline.EXPECTED_IMAGE_SHA256}"')
        self.assertEqual(macros["N3_PROBE_KHEADERS_SHA256"],
                         f'"{baseline.EXPECTED_KHEADERS_SHA256}"')
        self.assertEqual(macros["N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_OFFSET"], "0xc8U")
        self.assertEqual(macros["N3_PROBE_DJI_SAVE_TUNING"], "0xffffffc01082bc08UL")
        self.assertEqual(macros["N3_PROBE_SDHCI_DJI_OPS"], "0xffffffc010b41228UL")
        self.assertEqual(macros["N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_VALUE"],
                         macros["N3_PROBE_DJI_SAVE_TUNING"])
        self.assertEqual(macros["N3_PROBE_TEXT_START"], "0xffffffc010080000UL")
        self.assertEqual(macros["N3_PROBE_TEXT_END"], "0xffffffc010a30000UL")
        self.assertIn("N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_FIELD", macros)

    def test_symvers_matches_export_policy(self):
        parsed = bkm.parse_symvers(SYMVERS)
        self.assertEqual(set(parsed), set(baseline.MODULE_EXPORTS))
        for symbol, expected_license in baseline.MODULE_EXPORTS.items():
            exported = parsed[symbol]
            if expected_license == ke.LICENSE_GPL_ONLY:
                self.assertEqual(exported, "EXPORT_SYMBOL_GPL", symbol)
            else:
                self.assertEqual(exported, "EXPORT_SYMBOL", symbol)

    def test_render_is_deterministic(self):
        fake = {
            "image_sha256": "00" * 32,
            "kheaders_sha256": "11" * 32,
            "relative_base": 0xFFFFFFC010080000,
            "symbols": {name: f"0x{i + 1:016x}"
                        for i, name in enumerate(baseline.KALLSYMS_SYMBOLS)},
            "sdhci_dji_ops_save_tuning_value": "0xffffffffffffffff",
            "exports": [
                {"symbol": name, "export_type": "EXPORT_SYMBOL"}
                for name in sorted(baseline.MODULE_EXPORTS)
            ],
        }
        self.assertEqual(baseline.render_header(fake), baseline.render_header(fake))
        self.assertEqual(baseline.render_symvers(fake), baseline.render_symvers(fake))
        self.assertIn("N3_PROBE_IMAGE_SHA256 \"0000", baseline.render_header(fake))
        lines = baseline.render_symvers(fake).splitlines()
        self.assertEqual(len(lines), len(baseline.MODULE_EXPORTS) + 1)


@unittest.skipUnless(
    N3_0900_IMAGE.is_file() and N3_0900_KHEADERS.is_file() and N3_0900_FDT.is_file(),
    "N3 0900 image/kheaders/FDT artifacts not present",
)
class RealN3BaselineTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-n3-probe-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def test_regenerated_baseline_matches_committed_files(self):
        out = baseline.generate(N3_0900_IMAGE, N3_0900_KHEADERS, N3_0900_FDT)
        self.assertEqual(out["sdhci_dji_ops_save_tuning_offset"], 0xC8)
        self.assertEqual(out["sdhci_dji_ops_save_tuning_value"],
                         out["symbols"]["dji_save_tuning"])
        self.assertEqual(out["symbols"]["sdhci_dji_ops"], "0xffffffc010b41228")
        self.assertEqual(out["symbols"]["dji_save_tuning"], "0xffffffc01082bc08")
        header = self.root / baseline.HEADER_NAME
        symvers = self.root / baseline.SYMVERS_NAME
        baseline.write_outputs(out, header, symvers)
        self.assertEqual(header.read_text(), HEADER.read_text())
        self.assertEqual(symvers.read_text(), SYMVERS.read_text())

    def test_wrong_image_hash_is_rejected(self):
        wrong = self.root / "wrong.img"
        wrong.write_bytes(b"not the N3 kernel image")
        with self.assertRaises(baseline.BaselineError) as ctx:
            baseline.generate(wrong, N3_0900_KHEADERS)
        self.assertIn("image SHA-256 mismatch", str(ctx.exception))

    @unittest.skipUnless(
        shutil.which("clang") and shutil.which("ld.lld")
        and (shutil.which("llvm-readelf") or shutil.which("readelf")),
        "clang, ld.lld and readelf/llvm-readelf are required",
    )
    def test_real_kheaders_module_build_and_elf_policy(self):
        out = self.root / "n3_ro_probe.ko"
        args = [
            "--kheaders", str(N3_0900_KHEADERS),
            "--source", str(SOURCE),
            "--module-name", "n3_ro_probe",
            "--symvers", str(SYMVERS),
            "--out", str(out),
            "--work-dir", str(self.root / "work"),
        ]
        report = bkm.build_and_verify(bkm.build_arg_parser().parse_args(args))
        self.assertEqual(Path(report["output"]), out)
        self.assertEqual(report["built_modinfo"]["license"], "GPL v2")
        self.assertEqual(report["built_modinfo"]["name"], "n3_ro_probe")
        self.assertEqual(report["expected_vermagic"], baseline.EXPECTED_VERMAGIC)
        self.assertEqual(set(report["undefined_symbols"]),
                         set(baseline.MODULE_EXPORTS))
        elf = bkm.ELFFile(out)
        self.assertNotIn("__versions", elf.sections_by_name)
        self.assertNotIn(".module_sig", elf.sections_by_name)
        self.assertIn(".altinstructions", elf.sections_by_name)
        names = {s.name for s in elf.symbols if s.shndx == 0 and s.name}
        self.assertEqual(names, set(baseline.MODULE_EXPORTS))


if __name__ == "__main__":
    unittest.main()
