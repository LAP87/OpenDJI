"""Offline tests for tools/kernel/kernel_exports.py.

Run from the repository root:

    python3 -m unittest tools/kernel/test_kernel_exports.py -v

Synthetic fixtures cover both export entry layouts (abs64 and PREL32), the
kallsyms boundary path, the structural fallback path, kheaders extraction and
comparison/matrix output. Real-artifact tests run only when the local artifacts
exist on this host; otherwise they are skipped.
"""

from __future__ import annotations

import io
import lzma
import os
import struct
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kernel_exports as ke  # noqa: E402

BASE = ke.DEFAULT_ARM64_VA_BASE
TEST_RELEASE = "5.4.123-test-ab00001"

# Real-artifact tests are opt-in and read artifact roots from the environment
# so the suite stays portable and does not embed host-specific paths:
#   OPENDJI_SAFE_ROOT       root of the local .opendji-safe artifact tree
#   OPENDJI_ARCHIVE_ARTIFACTS  root of the local opendji-archive/artifacts tree
_SAFE_ROOT = Path(os.environ["OPENDJI_SAFE_ROOT"]) if os.environ.get("OPENDJI_SAFE_ROOT") else None
_ARCHIVE_ROOT = (
    Path(os.environ["OPENDJI_ARCHIVE_ARTIFACTS"])
    if os.environ.get("OPENDJI_ARCHIVE_ARTIFACTS")
    else None
)


def _artifact(root: Path | None, relative: str) -> Path:
    return (root / relative) if root is not None else Path("/nonexistent") / relative


N3_0900_IMAGE = _artifact(
    _SAFE_ROOT, "zv300/gap_run/plaintext/p3/production_kernel_Image.bin"
)
N3_0900_KHEADERS = _artifact(
    _ARCHIVE_ROOT, "zv300-0900/root/lib/modules/kheaders.ko"
)
N3_1000_KHEADERS = _artifact(
    _ARCHIVE_ROOT, "fw-1000/root/lib/modules/kheaders.ko"
)
G3_1400_KHEADERS = _artifact(
    _ARCHIVE_ROOT, "fw-1400zv902/root/lib/modules/kheaders.ko"
)
G3_1400_IMAGE_K2 = _artifact(
    _ARCHIVE_ROOT, "fw-1400zv902/root/bin/Image_k2"
)
G3_1600_KHEADERS = _artifact(
    _SAFE_ROOT, "g3-1600-full/system/lib/modules/kheaders.ko"
)
G3_1600_IMAGE_K2 = _artifact(
    _SAFE_ROOT, "g3-1600-full/full/system/bin/Image_k2"
)
G3_1600_LIVE_IMAGE = _artifact(
    _SAFE_ROOT, "g3-1600-live/extracted/kernel_dump_full.img"
)


def make_kernel_image(
    fmt: str = ke.FORMAT_ABS64,
    *,
    with_kallsyms: bool = True,
    gap: int = 0,
    entries: list[tuple[str, str, str, int]] | None = None,
    kallsyms_extra: list[tuple[str, str, int]] | None = None,
) -> bytes:
    """Build a small synthetic raw ARM64 Image fixture."""
    if entries is None:
        entries = [
            (ke.LICENSE_NON_GPL, "alpha_export", "", 0x800),
            (ke.LICENSE_NON_GPL, "beta_export", "VFS_internal_test", 0x804),
            (ke.LICENSE_NON_GPL, "shared_export", "", 0x808),
            (ke.LICENSE_GPL_ONLY, "gamma_gpl", "", 0x810),
            (ke.LICENSE_GPL_ONLY, "delta_gpl", "USB_STORAGE", 0x814),
        ]
    buf = bytearray(0x8000)
    struct.pack_into("<IIQQQ", buf, 0, 0x14000000, 0, 0x80000, 0, 0xA)
    buf[0x38:0x3C] = b"ARMd"
    banner = (
        f"Linux version {TEST_RELEASE} (test@host) (gcc 9) #1 SMP PREEMPT_RT\n\0"
    ).encode()
    buf[0x100 : 0x100 + len(banner)] = banner

    # Strings in 32-byte slots.
    string_slots: dict[bytes, int] = {}

    def slot_for(raw: bytes) -> int:
        if raw in string_slots:
            return string_slots[raw]
        slot = 0x200 + 32 * len(string_slots)
        if slot + len(raw) + 1 > 0x1000:
            raise RuntimeError("synthetic strings overflow reserved region")
        buf[slot : slot + len(raw) + 1] = raw + b"\0"
        string_slots[raw] = slot
        return slot

    for _, name, ns, _ in entries:
        slot_for(name.encode())
        if ns:
            slot_for(ns.encode())

    entry_size = ke.ENTRY_SIZE[fmt]
    table_off = 0x1000
    off = table_off
    ranges: dict[str, tuple[int, int]] = {}
    for table_name, license_value in (
        (ke.TABLE_NON_GPL, ke.LICENSE_NON_GPL),
        (ke.TABLE_GPL, ke.LICENSE_GPL_ONLY),
    ):
        if table_name == ke.TABLE_GPL and gap:
            off = (off + 3) & ~3
            off += gap
        start = off
        for lic, name, ns, value_off in entries:
            if lic != license_value:
                continue
            name_off = string_slots[name.encode()]
            ns_off = string_slots[ns.encode()] if ns else 0
            val_va = BASE + value_off
            entry_va = BASE + off
            if fmt == ke.FORMAT_ABS64:
                struct.pack_into(
                    "<QQQ",
                    buf,
                    off,
                    val_va,
                    BASE + name_off,
                    BASE + ns_off if ns else 0,
                )
            else:
                struct.pack_into(
                    "<iii",
                    buf,
                    off,
                    val_va - entry_va,
                    (BASE + name_off) - (entry_va + 4),
                    (BASE + ns_off) - (entry_va + 8) if ns else 0,
                )
            off += entry_size
        ranges[table_name] = (start, off)

    if with_kallsyms:
        symbols: list[tuple[str, str, int]] = [
            ("T", "_text", BASE),
            ("T", "kallsyms_lookup_name", BASE + 0x100),
            ("R", "__start___ksymtab", BASE + ranges[ke.TABLE_NON_GPL][0]),
            ("R", "__stop___ksymtab", BASE + ranges[ke.TABLE_NON_GPL][1]),
            ("R", "__start___ksymtab_gpl", BASE + ranges[ke.TABLE_GPL][0]),
            ("R", "__stop___ksymtab_gpl", BASE + ranges[ke.TABLE_GPL][1]),
        ]
        if kallsyms_extra:
            symbols.extend(kallsyms_extra)
        idx = 0
        while len(symbols) < 64:
            symbols.append(("t", f"filler_{idx:02d}", BASE + 0x4000 + idx * 4))
            idx += 1
        symbols = symbols[:64]
        num = len(symbols)
        offsets = [addr - BASE for _, _, addr in symbols]
        assert offsets[0] == 0
        names = bytearray()
        for sym_type, name, _ in symbols:
            expanded = (sym_type + name).encode("ascii")
            if len(expanded) > 127:
                raise RuntimeError("synthetic symbol name too long")
            names += bytes([len(expanded)]) + expanded

        kallsyms_off = 0x2000  # 8-byte aligned
        offs_start = kallsyms_off
        rel_off = offs_start + 4 * num  # 8-byte aligned for even num=64
        buf[offs_start:offs_start + 4 * num] = struct.pack(
            f"<{num}i", *offsets
        )
        struct.pack_into("<QQ", buf, rel_off, BASE, num)
        names_start = rel_off + 16
        buf[names_start:names_start + len(names)] = names
        markers_off = (names_start + len(names) + 7) & ~7
        markers_count = (num >> 8) + 1
        buf[markers_off:markers_off + 4] = struct.pack("<I", 0)
        markers_end = markers_off + 4 * markers_count
        # 256 NUL-terminated tokens: token i is byte value i (token 0 empty).
        tokens = [b""] + [bytes([i]) for i in range(1, 256)]
        token_table = b"".join(t + b"\0" for t in tokens)
        token_off = markers_end
        buf[token_off:token_off + len(token_table)] = token_table
        token_index_off = (token_off + len(token_table) + 1) & ~1
        expected = []
        run = 0
        for tok in tokens:
            expected.append(run)
            run += len(tok) + 1
        buf[token_index_off:token_index_off + 512] = struct.pack(
            "<256H", *expected
        )
        used = token_index_off + 512
    else:
        used = 0x1200

    struct.pack_into("<Q", buf, 0x10, used)
    return bytes(buf[:used])


def make_kheaders(
    *,
    vermagic: str = f"{TEST_RELEASE} SMP preempt_rt mod_unload aarch64",
    uts_release: str = TEST_RELEASE,
    defines: str = "#define CONFIG_KALLSYMS 1\n#define CONFIG_KPROBES 1\n",
) -> bytes:
    """Build a tiny ELF64 kheaders-like module with .modinfo and XZ tar."""
    tar_buf = io.BytesIO()
    with tarfile.open(fileobj=tar_buf, mode="w") as tf:
        for name, content in (
            ("./include/generated/autoconf.h", defines.encode()),
            (
                "./include/generated/utsrelease.h",
                f'#define UTS_RELEASE "{uts_release}"\n'.encode(),
            ),
        ):
            info = tarfile.TarInfo(name)
            info.size = len(content)
            tf.addfile(info, io.BytesIO(content))
    xz = lzma.compress(tar_buf.getvalue(), format=lzma.FORMAT_XZ)
    modinfo = (
        b"description=test\0license=GPL v2\0depends=\0intree=Y\0name=kheaders\0"
        + f"vermagic={vermagic}\0".encode()
    )
    shstr = b"\0.modinfo\0.rodata\0.shstrtab\0"
    shstr_off = 0x40
    modinfo_off = shstr_off + len(shstr)
    rodata_off = modinfo_off + len(modinfo)
    data = bytearray(rodata_off + len(xz))
    data[:16] = b"\x7fELF\x02\x01\x01" + b"\0" * 9
    struct.pack_into("<HHI", data, 16, 1, 0xB7, 1)
    struct.pack_into("<Q", data, 0x28, 0)
    struct.pack_into("<IHHHHHH", data, 0x30, 0, 64, 0, 0, 64, 4, 3)
    data[shstr_off : shstr_off + len(shstr)] = shstr
    data[modinfo_off : modinfo_off + len(modinfo)] = modinfo
    data[rodata_off:] = xz
    shoff = (len(data) + 7) & ~7
    data.extend(b"\0" * (shoff - len(data)))
    struct.pack_into("<Q", data, 0x28, shoff)

    def section(name_off: int, sh_type: int, flags: int, off: int, size: int, align: int) -> bytes:
        return struct.pack(
            "<IIQQQQIIQQ", name_off, sh_type, flags, 0, off, size, 0, 0, align, 0
        )

    for sec in (
        section(0, 0, 0, 0, 0, 0),
        section(1, 1, 2, modinfo_off, len(modinfo), 1),
        section(10, 1, 2, rodata_off, len(xz), 8),
        section(18, 3, 0, shstr_off, len(shstr), 1),
    ):
        data.extend(sec)
    return bytes(data)


def parse_bytes(data: bytes, label: str, **kwargs) -> ke.ImageReport:
    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / label
        p.write_bytes(data)
        return ke.parse_image(p, label, **kwargs)


class SyntheticKernelExportTests(unittest.TestCase):
    def test_abs64_and_prel32_kallsyms_contiguous(self):
        reports = []
        for fmt in (ke.FORMAT_ABS64, ke.FORMAT_PREL32):
            data = make_kernel_image(fmt, with_kallsyms=True, gap=0)
            report = parse_bytes(data, f"synthetic-{fmt}")
            self.assertEqual(report.summary["export_table_source"], "kallsyms")
            self.assertEqual(
                report.summary["counts"],
                {"total": 5, "non_gpl": 3, "gpl_only": 2, "unique_names": 5},
            )
            self.assertEqual([t.format for t in report.tables], [fmt, fmt])
            exports = report.export_map()
            self.assertEqual(exports["beta_export"].license, ke.LICENSE_NON_GPL)
            self.assertEqual(exports["beta_export"].namespace, "VFS_internal_test")
            self.assertEqual(exports["beta_export"].value, BASE + 0x804)
            self.assertEqual(exports["delta_gpl"].license, ke.LICENSE_GPL_ONLY)
            self.assertEqual(exports["delta_gpl"].namespace, "USB_STORAGE")
            self.assertEqual(
                report.tables[0].va_start,
                BASE + report.tables[0].file_offset,
            )
            # Kallsyms metadata and lookups.
            kallsyms = report.summary["kallsyms"]
            self.assertEqual(kallsyms["num_syms"], 64)
            self.assertEqual(
                kallsyms["boundaries"]["__start___ksymtab"][0]["address"],
                f"0x{BASE + report.tables[0].file_offset:x}",
            )
            reports.append(report)

        cmp = ke.compare_reports(reports[0], reports[1])
        self.assertEqual(cmp["exports"]["only_a"], [])
        self.assertEqual(cmp["exports"]["only_b"], [])
        self.assertEqual(cmp["exports"]["license_changes"], [])
        self.assertEqual(cmp["exports"]["address_changed_count"], 0)
        self.assertEqual(cmp["exports"]["shared"], 5)
        for diff in cmp["image"]["export_table_differences"]:
            self.assertFalse(diff["same_format"])
            self.assertTrue(diff["same_names_sha256"])
            self.assertFalse(diff["same_table_sha256"])

    def test_structural_scan_fallback_with_gap(self):
        for fmt in (ke.FORMAT_ABS64, ke.FORMAT_PREL32):
            data = make_kernel_image(fmt, with_kallsyms=False, gap=8)
            report = parse_bytes(data, f"scan-{fmt}")
            self.assertEqual(report.summary["export_table_source"], "scan")
            self.assertEqual(
                report.summary["counts"],
                {"total": 5, "non_gpl": 3, "gpl_only": 2, "unique_names": 5},
            )
            self.assertEqual([t.format for t in report.tables], [fmt, fmt])
            self.assertEqual(
                report.export_map()["beta_export"].namespace, "VFS_internal_test"
            )

    def test_kallsyms_lookup_is_not_export(self):
        data = make_kernel_image(ke.FORMAT_ABS64, with_kallsyms=True, gap=0)
        report = parse_bytes(
            data,
            "lookup",
            kallsyms_lookups=["kallsyms_lookup_name", "missing_symbol"],
        )
        lookups = report.summary["kallsyms"]["lookups"]
        self.assertEqual(
            lookups["kallsyms_lookup_name"],
            [{"type": "T", "address": f"0x{BASE + 0x100:x}"}],
        )
        self.assertEqual(lookups["missing_symbol"], [])
        self.assertNotIn("kallsyms_lookup_name", report.export_map())

    def test_duplicate_export_name_rejected(self):
        entries = [
            (ke.LICENSE_NON_GPL, "dup_symbol", "", 0x800),
            (ke.LICENSE_NON_GPL, "dup_symbol", "", 0x804),
            (ke.LICENSE_GPL_ONLY, "gpl_symbol", "", 0x808),
        ]
        data = make_kernel_image(entries=entries, with_kallsyms=True, gap=0)
        with self.assertRaises(ke.KernelValidationError):
            parse_bytes(data, "dup")

    def test_bad_value_rejected(self):
        data = bytearray(make_kernel_image(ke.FORMAT_ABS64, with_kallsyms=True, gap=0))
        # The first __ksymtab entry is at file offset 0x1000; corrupt value ptr.
        struct.pack_into("<Q", data, 0x1000, 0)
        with self.assertRaises(ke.KernelValidationError):
            parse_bytes(bytes(data), "bad-value")

    def test_bad_header_magic_rejected(self):
        data = bytearray(make_kernel_image(ke.FORMAT_ABS64, with_kallsyms=False))
        data[0x38:0x3C] = b"XXXX"
        with self.assertRaises(ke.KernelFormatError):
            parse_bytes(bytes(data), "bad-magic")

    def test_kheaders_and_pairing_metadata(self):
        kheaders_abs64 = make_kheaders()
        with tempfile.TemporaryDirectory() as td:
            kp = Path(td) / "kheaders.ko"
            kp.write_bytes(kheaders_abs64)
            kh = ke.parse_kheaders(kp)
            self.assertEqual(kh.vermagic, f"{TEST_RELEASE} SMP preempt_rt mod_unload aarch64")
            self.assertEqual(kh.uts_release, TEST_RELEASE)
            self.assertEqual(kh.config_defines["CONFIG_KPROBES"], "1")
            self.assertEqual(kh.archive_entries, 2)

            image = make_kernel_image(
                ke.FORMAT_ABS64, with_kallsyms=True, gap=0
            )
            report = parse_bytes(
                image, "paired", kheaders_path=kp
            )
            kh_summary = report.summary["kheaders"]
            self.assertTrue(kh_summary["image_release_matches_uts"])
            self.assertTrue(kh_summary["export_format_matches_config"])
            self.assertEqual(kh_summary["selected_config"]["CONFIG_KPROBES"], "1")
            self.assertIsNone(
                kh_summary["selected_config"]["CONFIG_MODVERSIONS"]
            )

            # A PREL32 image paired with a config that lacks
            # CONFIG_HAVE_ARCH_PREL32_RELOCATIONS records the mismatch but parses.
            prel_data = make_kernel_image(
                ke.FORMAT_PREL32, with_kallsyms=True, gap=0
            )
            report_mismatch = parse_bytes(
                prel_data, "paired-prel32", kheaders_path=kp
            )
            self.assertFalse(
                report_mismatch.summary["kheaders"]["export_format_matches_config"]
            )

            kheaders_prel = make_kheaders(
                defines=(
                    "#define CONFIG_HAVE_ARCH_PREL32_RELOCATIONS 1\n"
                    "#define CONFIG_KPROBES 1\n"
                )
            )
            kp.write_bytes(kheaders_prel)
            report_match = parse_bytes(
                prel_data, "paired-prel32-config", kheaders_path=kp
            )
            self.assertTrue(
                report_match.summary["kheaders"]["export_format_matches_config"]
            )

    def test_matrix_csv_and_json_are_normalized_and_sorted(self):
        r_abs = parse_bytes(make_kernel_image(ke.FORMAT_ABS64), "z-image")
        r_prel = parse_bytes(make_kernel_image(ke.FORMAT_PREL32), "a-image")
        csv_text = ke.matrix_csv([r_abs, r_prel])
        lines = csv_text.splitlines()
        self.assertEqual(lines[0].split(","), ke.CSV_COLUMNS)
        self.assertEqual(len(lines), 1 + 2 * 5)
        # Sorted by image label, then symbol name.
        self.assertTrue(lines[1].startswith("a-image,"))
        self.assertTrue(lines[1].split(",")[3] == "alpha_export")
        self.assertTrue(lines[6].startswith("z-image,"))
        self.assertEqual(csv_text, ke.matrix_csv([r_prel, r_abs]))
        data = ke.matrix_json([r_abs, r_prel])
        self.assertEqual(data["schema"], ke.SCHEMA_MATRIX)
        self.assertEqual([img["label"] for img in data["images"]], ["a-image", "z-image"])
        self.assertEqual(len(data["exports"]), 10)

    def test_compare_reports_changes(self):
        entries_a = [
            (ke.LICENSE_NON_GPL, "same_export", "", 0x800),
            (ke.LICENSE_NON_GPL, "removed_export", "", 0x804),
            (ke.LICENSE_NON_GPL, "license_shift", "", 0x808),
            (ke.LICENSE_GPL_ONLY, "gpl_only", "", 0x810),
            (ke.LICENSE_GPL_ONLY, "gpl_extra", "", 0x814),
        ]
        entries_b = [
            (ke.LICENSE_NON_GPL, "same_export", "", 0x820),
            (ke.LICENSE_NON_GPL, "added_export", "", 0x804),
            (ke.LICENSE_GPL_ONLY, "license_shift", "", 0x808),
            (ke.LICENSE_GPL_ONLY, "gpl_only", "USB_STORAGE", 0x810),
            (ke.LICENSE_GPL_ONLY, "gpl_extra", "", 0x814),
        ]
        rep_a = parse_bytes(
            make_kernel_image(entries=entries_a, with_kallsyms=False, gap=8),
            "a",
        )
        rep_b = parse_bytes(
            make_kernel_image(entries=entries_b, with_kallsyms=False, gap=8),
            "b",
        )
        cmp = ke.compare_reports(rep_a, rep_b)
        self.assertEqual(
            [x["name"] for x in cmp["exports"]["only_a"]], ["removed_export"]
        )
        self.assertEqual(
            [x["name"] for x in cmp["exports"]["only_b"]], ["added_export"]
        )
        self.assertEqual(
            cmp["exports"]["license_changes"],
            [{"name": "license_shift", "a_license": "non-GPL", "b_license": "GPL-only"}],
        )
        self.assertEqual(cmp["exports"]["address_changed_count"], 1)
        self.assertEqual(cmp["exports"]["namespace_changed_count"], 1)
        self.assertFalse(cmp["image"]["same_sha256"])
        self.assertIn("exports only B (1): added_export", ke.compare_text(cmp))


@unittest.skipUnless(N3_0900_IMAGE.exists(), "N3 0900 production kernel image not present")
class RealN3Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report = ke.parse_image(
            N3_0900_IMAGE,
            "n3-0900",
            kheaders_path=N3_0900_KHEADERS if N3_0900_KHEADERS.exists() else None,
            kallsyms_lookups=["kallsyms_lookup_name", "put_cred"],
        )

    def test_counts_hash_and_tables(self):
        s = self.report.summary
        self.assertEqual(s["image_sha256"],
                         "f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e")
        self.assertEqual(
            s["counts"],
            {"total": 10117, "non_gpl": 5410, "gpl_only": 4707, "unique_names": 10117},
        )
        self.assertEqual(s["export_table_source"], "kallsyms")
        self.assertEqual([t["format"] for t in s["export_tables"]], ["abs64", "abs64"])
        self.assertEqual(s["export_tables"][0]["va_start"], "0xffffffc010e2ecc8")
        self.assertEqual(s["export_tables"][0]["va_end"], "0xffffffc010e4e7f8")
        self.assertEqual(s["export_tables"][1]["va_start"], "0xffffffc010e4e7f8")
        self.assertEqual(s["export_tables"][1]["va_end"], "0xffffffc010e6a140")
        self.assertEqual(s["export_tables"][0]["entry_count"], 5410)
        self.assertEqual(s["export_tables"][1]["entry_count"], 4707)
        self.assertEqual(s["kallsyms"]["num_syms"], 85855)

    def test_key_symbols_and_licensing(self):
        exports = self.report.export_map()
        expected_non_gpl = [
            "__ioremap", "memremap", "__put_cred", "prepare_kernel_cred",
            "override_creds", "revert_creds", "kernel_write",
            "input_register_handler", "filp_open", "filp_close",
        ]
        for name in expected_non_gpl:
            self.assertIn(name, exports)
            self.assertEqual(exports[name].license, ke.LICENSE_NON_GPL, name)
        expected_gpl = [
            "register_kprobe", "usb_register_driver", "usb_alloc_coherent",
            "usb_alloc_streams", "usb_submit_urb", "pwm_request",
        ]
        for name in expected_gpl:
            self.assertIn(name, exports)
            self.assertEqual(exports[name].license, ke.LICENSE_GPL_ONLY, name)
        self.assertNotIn("put_cred", exports)
        self.assertNotIn("kallsyms_lookup_name", exports)
        self.assertEqual(
            exports["__ioremap"].value, 0xFFFFFFC0100A11B8
        )
        self.assertEqual(
            exports["kernel_write"].namespace,
            "VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver",
        )
        dji_display = sorted(
            e.name for e in self.report.exports if e.name.startswith("dji_display_")
        )
        self.assertEqual(len(dji_display), 18)
        self.assertIn("dji_display_wait_vsync", dji_display)
        self.assertTrue(
            all(exports[n].license == ke.LICENSE_NON_GPL for n in dji_display)
        )
        usb = [e for e in self.report.exports if e.name.startswith("usb_")]
        self.assertEqual(len(usb), 288)
        self.assertEqual(sum(e.license == ke.LICENSE_NON_GPL for e in usb), 17)
        self.assertEqual(sum(e.license == ke.LICENSE_GPL_ONLY for e in usb), 271)
        pwm = [e for e in self.report.exports if e.name.startswith("pwm_")]
        self.assertEqual(len(pwm), 10)
        self.assertTrue(all(e.license == ke.LICENSE_GPL_ONLY for e in pwm))

    def test_kallsyms_lookup_name_exists_but_not_exported(self):
        lookups = self.report.summary["kallsyms"]["lookups"]
        self.assertEqual(
            lookups["kallsyms_lookup_name"],
            [{"type": "T", "address": "0xffffffc010147c68"}],
        )
        self.assertEqual(lookups["put_cred"], [])

    def test_kheaders_metadata(self):
        kh = self.report.summary["kheaders"]
        self.assertEqual(
            kh["vermagic"],
            "5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64",
        )
        self.assertEqual(
            kh["config_sha256"],
            "67e1eb212f82f0e45203347b346e1998c4631856a498d904f26fe38bdea17d16",
        )
        self.assertTrue(kh["image_release_matches_uts"])
        self.assertTrue(kh["export_format_matches_config"])
        self.assertIsNone(kh["selected_config"]["CONFIG_HAVE_ARCH_PREL32_RELOCATIONS"])

    @unittest.skipUnless(N3_1000_KHEADERS.exists(), "N3 1000 kheaders not present")
    def test_n3_1000_kheaders(self):
        kh = ke.parse_kheaders(N3_1000_KHEADERS)
        self.assertEqual(
            kh.vermagic,
            "5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64",
        )
        self.assertEqual(
            kh.config_sha256,
            "67e1eb212f82f0e45203347b346e1998c4631856a498d904f26fe38bdea17d16",
        )


@unittest.skipUnless(
    G3_1600_LIVE_IMAGE.exists() and G3_1600_KHEADERS.exists(),
    "G3 1600 live kernel/kheaders not present",
)
class RealG3LiveTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report = ke.parse_image(
            G3_1600_LIVE_IMAGE,
            "g3-1600-live",
            kheaders_path=G3_1600_KHEADERS,
            kallsyms_lookups=["kallsyms_lookup_name", "put_cred"],
        )
        cls.n3 = None
        if N3_0900_IMAGE.exists():
            cls.n3 = ke.parse_image(
                N3_0900_IMAGE,
                "n3-0900",
                kheaders_path=N3_0900_KHEADERS if N3_0900_KHEADERS.exists() else None,
            )

    def test_counts_hash_tables_and_key_symbols(self):
        s = self.report.summary
        self.assertEqual(s["image_sha256"],
                         "b47254e84cf974006120c6abd1868876a1063944bef76591a3a97af242da1f62")
        self.assertEqual(
            s["counts"],
            {"total": 10125, "non_gpl": 5418, "gpl_only": 4707, "unique_names": 10125},
        )
        self.assertEqual([t["format"] for t in s["export_tables"]], ["abs64", "abs64"])
        self.assertEqual(s["export_tables"][0]["va_start"], "0xffffffc010e5cd60")
        self.assertEqual(s["export_tables"][1]["va_end"], "0xffffffc010e98298")
        self.assertEqual(s["kallsyms"]["num_syms"], 86567)
        self.assertEqual(
            s["kallsyms"]["lookups"]["kallsyms_lookup_name"],
            [{"type": "T", "address": "0xffffffc010148248"}],
        )
        exports = self.report.export_map()
        for name in ("dji_iris_rd", "dji_iris_send_cmd"):
            self.assertEqual(exports[name].license, ke.LICENSE_NON_GPL)
        self.assertNotIn("put_cred", exports)
        self.assertNotIn("kallsyms_lookup_name", exports)
        self.assertEqual(
            s["kheaders"]["vermagic"],
            "5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64",
        )
        self.assertEqual(
            s["kheaders"]["config_sha256"],
            "1f9b97ae635cf3889868efc6d1c4bf7f0a053d7d19cd2a730493c703ab77a012",
        )

    def test_compare_n3_vs_g3_1600_live(self):
        if self.n3 is None:
            self.skipTest("N3 0900 image not present")
        cmp = ke.compare_reports(self.n3, self.report)
        self.assertEqual(cmp["exports"]["a_total"], 10117)
        self.assertEqual(cmp["exports"]["b_total"], 10125)
        self.assertEqual(cmp["exports"]["only_a"], [])
        self.assertEqual(
            [e["name"] for e in cmp["exports"]["only_b"]],
            [
                "LZ4_compress_default",
                "LZ4_compress_destSize",
                "LZ4_compress_fast",
                "LZ4_compress_fast_continue",
                "LZ4_loadDict",
                "LZ4_saveDict",
                "dji_iris_rd",
                "dji_iris_send_cmd",
            ],
        )
        self.assertEqual(cmp["exports"]["license_changes"], [])
        self.assertEqual(cmp["exports"]["shared"], 10117)
        self.assertEqual(cmp["kheaders"]["config_diff_count"], 18)
        self.assertFalse(cmp["kheaders"]["same_config_sha256"])
        self.assertFalse(cmp["image"]["same_sha256"])
        table_diffs = {
            d["section"]: d for d in cmp["image"]["export_table_differences"]
        }
        self.assertFalse(table_diffs["__ksymtab"]["same_table_sha256"])
        self.assertTrue(table_diffs["__ksymtab_gpl"]["same_names_sha256"])
        self.assertFalse(table_diffs["__ksymtab_gpl"]["same_table_sha256"])
        self.assertIn("exports only B (8)", ke.compare_text(cmp))


@unittest.skipUnless(
    G3_1400_IMAGE_K2.exists() and G3_1600_IMAGE_K2.exists(),
    "G3 Image_k2 artifacts not present",
)
class RealG3CrashKernelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.r1400 = ke.parse_image(
            G3_1400_IMAGE_K2,
            "g3-1400-k2",
            kheaders_path=G3_1400_KHEADERS if G3_1400_KHEADERS.exists() else None,
            kallsyms_lookups=["kallsyms_lookup_name", "put_cred"],
        )
        cls.r1600 = ke.parse_image(
            G3_1600_IMAGE_K2,
            "g3-1600-k2",
            kheaders_path=G3_1600_KHEADERS if G3_1600_KHEADERS.exists() else None,
            kallsyms_lookups=["kallsyms_lookup_name", "put_cred"],
        )

    def test_counts_prel32_and_identical_exports(self):
        for report, expected_sha in (
            (self.r1400, "bbde599e351eb377dcee4aa3208dc8e45a2dcf1b75c0564ff524daadf1f5a353"),
            (self.r1600, "18698d64e38ea76f162e56ce14737d5ca4e19fe4e94711a23077a8e4739dd906"),
        ):
            s = report.summary
            self.assertEqual(s["image_sha256"], expected_sha)
            self.assertEqual(
                s["counts"],
                {"total": 4681, "non_gpl": 2372, "gpl_only": 2309, "unique_names": 4681},
            )
            self.assertEqual([t["format"] for t in s["export_tables"]],
                             ["prel32", "prel32"])
            self.assertEqual(
                s["export_tables"][0]["table_sha256"],
                "606cd82d668453c4caf42b46819871ffde74df8904ad5de6ea4a9f83f69a2bda",
            )
            self.assertEqual(
                s["export_tables"][1]["table_sha256"],
                "ddb738c475638e821e6c41c2758caf8334914af8ca258a93b441f1022a6a7492",
            )
            exports = report.export_map()
            self.assertEqual(exports["__ioremap"].license, ke.LICENSE_NON_GPL)
            self.assertEqual(exports["kernel_write"].namespace,
                             "VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver")
            self.assertNotIn("register_kprobe", exports)
            self.assertNotIn("dji_display_init", exports)
            self.assertNotIn("put_cred", exports)
            self.assertFalse(
                any(e.name.startswith("dji_display_") for e in report.exports)
            )
            self.assertEqual(
                s["kallsyms"]["lookups"]["kallsyms_lookup_name"],
                [{"type": "T", "address": "0xffffffc010111c38"}],
            )
            self.assertEqual(
                s["kallsyms"]["lookups"]["put_cred"],
                [{"type": "t", "address": "0xffffffc0100be280"}],
            )

    def test_compare_1400_vs_1600_k2(self):
        cmp = ke.compare_reports(self.r1400, self.r1600)
        self.assertEqual(cmp["exports"]["only_a"], [])
        self.assertEqual(cmp["exports"]["only_b"], [])
        self.assertEqual(cmp["exports"]["address_changed_count"], 0)
        self.assertFalse(cmp["image"]["same_sha256"])
        self.assertFalse(cmp["image"]["same_banner"])
        self.assertEqual(cmp["image"]["header_differences"], {})
        for diff in cmp["image"]["export_table_differences"]:
            self.assertTrue(diff["same_table_sha256"])
            self.assertTrue(diff["same_names_sha256"])
        if G3_1400_KHEADERS.exists() and G3_1600_KHEADERS.exists():
            self.assertTrue(cmp["kheaders"]["same_config_sha256"])
            self.assertFalse(cmp["kheaders"]["same_vermagic"])
            self.assertEqual(cmp["kheaders"]["config_diff_count"], 0)
            self.assertFalse(
                self.r1400.summary["kheaders"]["export_format_matches_config"]
            )
            self.assertFalse(
                self.r1600.summary["kheaders"]["export_format_matches_config"]
            )

    @unittest.skipUnless(G3_1400_KHEADERS.exists(), "G3 1400 kheaders not present")
    def test_g3_1400_kheaders_vermagic(self):
        kh = ke.parse_kheaders(G3_1400_KHEADERS)
        self.assertEqual(
            kh.vermagic,
            "5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64",
        )
        self.assertEqual(
            kh.config_sha256,
            "1f9b97ae635cf3889868efc6d1c4bf7f0a053d7d19cd2a730493c703ab77a012",
        )


if __name__ == "__main__":
    unittest.main()
