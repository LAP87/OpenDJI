#!/usr/bin/env python3
"""Unit tests for tools/pigeon/pigeon_repack.py (synthetic data only)."""

from __future__ import annotations

import gzip
import hashlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_patch_analog as pa
import pigeon_repack as pr
import pigeon_unpack as pu


def _make_newc_entry(name: str, data: bytes, mode: int = 0o100755) -> bytes:
    name_b = name.encode("utf-8") + b"\x00"
    hdr = (
        f"070701"
        f"{1:08X}{mode:08X}{0:08X}{0:08X}{1:08X}{0:08X}"
        f"{len(data):08X}{0:08X}{0:08X}{0:08X}{0:08X}"
        f"{len(name_b):08X}{0:08X}"
    ).encode("ascii")
    assert len(hdr) == 110
    out = bytearray(hdr)
    out.extend(name_b)
    out.extend(b"\x00" * pr._pad4(len(hdr) + len(name_b)))
    out.extend(data)
    out.extend(b"\x00" * pr._pad4(len(data)))
    return bytes(out)


def _make_synthetic_cpio(files: dict[str, bytes]) -> bytes:
    out = bytearray()
    for name, data in files.items():
        out.extend(_make_newc_entry(name, data))
    out.extend(_make_newc_entry("TRAILER!!!", b"", mode=0))
    return bytes(out)


def _make_synthetic_container(path: Path, tbie_key: bytes, chunks: list[tuple[str, bytes, int]]) -> Path:
    scram_key = bytes(range(16))
    content_key = pu._aes_ecb_decrypt(tbie_key, scram_key)
    plain_stream = bytearray()
    chunk_hdrs = bytearray()
    plain_cksum = 0
    for cid, blob, addr in chunks:
        off = len(plain_stream)
        plain_stream.extend(blob)
        pad = (pu.CHUNK_PAD - len(blob) % pu.CHUNK_PAD) % pu.CHUNK_PAD
        plain_stream.extend(b"\x00" * pad)
        plain_cksum = (plain_cksum + pr._fast_sum32(blob)) & 0xFFFFFFFF
        chunk_hdrs.extend(struct.pack("<4sIIIQ8s", cid.encode("ascii"), off, len(blob), 0, addr, b"\x00" * 8))

    enc_payload = pu._aes_ctr_decrypt(content_key, bytes(plain_stream))
    header_size = pu.HEADER_SIZE + len(chunk_hdrs)
    sig_size = 256
    total_size = header_size + sig_size + len(enc_payload)
    digest = hashlib.sha256(enc_payload).digest()

    hdr = bytearray(pu.HEADER_SIZE)
    hdr[0:4] = pu.MAGIC
    struct.pack_into("<III", hdr, 4, 2, total_size, 0)
    struct.pack_into("<IIII", hdr, 16, header_size, sig_size, len(enc_payload), total_size)
    hdr[40:44] = b"PRAK"
    hdr[44:48] = b"TBIE"
    hdr[48:64] = scram_key
    hdr[64:70] = b"normal"
    hdr[96:100] = b"TKRN"
    struct.pack_into("<II", hdr, 152, plain_cksum, len(chunks))
    hdr[160:192] = digest

    full_hdr = bytearray(hdr) + chunk_hdrs
    sum_all = (pr._fast_sum32(bytes(full_hdr)) + pr._fast_sum32(enc_payload)) & 0xFFFFFFFF
    struct.pack_into("<I", full_hdr, 108, (-sum_all) & 0xFFFFFFFF)

    path.write_bytes(bytes(full_hdr) + b"\x00" * sig_size + enc_payload)
    return path


def _seed_sysmon_branches(rtos: bytearray, za530: bool = False) -> None:
    if za530:
        struct.pack_into("<I", rtos, pa.ZA530_RTOS_SYSMON_SKIP103_OFF, pa.ZA530_RTOS_SYSMON_SKIP103_STOCK)
        struct.pack_into("<I", rtos, pa.ZA530_RTOS_SYSMON_SKIP100_OFF, pa.ZA530_RTOS_SYSMON_SKIP100_STOCK)
        struct.pack_into("<I", rtos, pa.ZA530_RTOS_DMI10_RX_PRIORITY_OFF, pa.ZA530_RTOS_DMI10_RX_PRIORITY_STOCK)
        struct.pack_into("<I", rtos, pa.ZA530_RTOS_HLC_PRIORITY_OFF, pa.ZA530_RTOS_HLC_PRIORITY_STOCK)
    else:
        struct.pack_into("<I", rtos, pa.RTOS_SYSMON_SKIP103_OFF, pa.RTOS_SYSMON_SKIP103_STOCK)
        struct.pack_into("<I", rtos, pa.RTOS_SYSMON_SKIP100_OFF, pa.RTOS_SYSMON_SKIP100_STOCK)
        struct.pack_into("<I", rtos, pa.RTOS_DMI10_RX_PRIORITY_OFF, pa.RTOS_DMI10_RX_PRIORITY_STOCK)
        struct.pack_into("<I", rtos, pa.RTOS_HLC_PRIORITY_OFF, pa.RTOS_HLC_PRIORITY_STOCK)


class TestPigeonRepack(unittest.TestCase):
    def test_cpio_patch_preserves_untouched_entries(self) -> None:
        orig_usb = (
            "#!/system/bin/sh\n"
            "if [ $mpstate -eq 0 ] && ([ $sec_state -eq 0 ] || [ $sec_exist -ne 0 ]); then\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm\n"
            "else\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm,adb\n"
            "fi\n"
        ).encode("utf-8")
        blob = gzip.compress(_make_synthetic_cpio({
            "system/bin/setup_usb.sh": orig_usb,
            "etc/keep.txt": b"untouched-payload-12345",
        }))
        patched_gz = pr.build_adb_patched_lrfs(blob)
        raw = gzip.decompress(patched_gz)
        self.assertIn(b"if false; then # OpenDJI volatile ADB enable", raw)
        self.assertIn(b"untouched-payload-12345", raw)

    def test_repack_identity_and_override(self) -> None:
        try:
            pu._aes_ecb_decrypt(b"\x00" * 16, b"\x00" * 16)
        except RuntimeError:
            self.skipTest("AES backend unavailable")

        key = bytes.fromhex("00112233445566778899aabbccddeeff")
        with tempfile.TemporaryDirectory() as td:
            src = _make_synthetic_container(
                Path(td) / "normal.img",
                key,
                [
                    ("TZOS", b"A" * 100, 0x1F600000),
                    ("KERN", b"B" * 333, 0x05000000),
                    ("LRFS", b"C" * 517, 0x06000000),
                ],
            )
            orig_bytes = src.read_bytes()
            c = pu.parse_container(src)
            rebuilt = pr.repack_container(c, key, zero_signature=True)
            self.assertEqual(rebuilt, orig_bytes)

            # Now override LRFS with different size and verify decrypt + checksums.
            patched = pr.repack_container(c, key, chunk_overrides={"LRFS": b"NEW_LRFS!" * 90})
            out = Path(td) / "patched.img"
            out.write_bytes(patched)
            c2 = pu.parse_container(out)
            dec = pu.decrypt_container(c2, key, verify=True)
            self.assertEqual(dec["TZOS"], b"A" * 100)
            self.assertEqual(dec["KERN"], b"B" * 333)
            self.assertEqual(dec["LRFS"], b"NEW_LRFS!" * 90)
            # Verify encr_cksum two's complement sums to 0.
            hdr_len = pu.HEADER_SIZE + pu.CHUNK_HEADER_SIZE * c2.chunk_num
            hdr_copy = bytearray(c2.data[:hdr_len])
            struct.pack_into("<I", hdr_copy, 108, 0)
            chk = (pr._fast_sum32(bytes(hdr_copy)) + pr._fast_sum32(c2.payload) + c2.encr_cksum) & 0xFFFFFFFF
            self.assertEqual(chk, 0)

    def test_patch_analog_synthetic(self) -> None:
        self.assertEqual(pa.freq_mhz_to_nf(5804), 0x0A3A)
        self.assertEqual(pa.freq_mhz_to_nf(5806), 0x0A3C)
        with self.assertRaises(ValueError):
            pa.freq_mhz_to_nf(2412)

        rtos = bytearray(0x380000)
        rtos[pa.RTOS_HOOK_CALL_OFF : pa.RTOS_HOOK_CALL_OFF + 3] = pa.RTOS_HOOK_CALL_ORIG
        struct.pack_into("<I", rtos, pa.RTOS_RXDFE_CACHE_OFF, pa.RTOS_RXDFE_CACHE_NOCACHE)
        struct.pack_into("<I", rtos, pa.RTOS_DMI10_PRIORITY_OFF, pa.RTOS_DMI10_PRIORITY_STOCK)
        _seed_sysmon_branches(rtos)
        struct.pack_into("<I", rtos, 0x240260, 0x001B0004)
        rtos[pa.RTOS_HOOK_BIN_OFF : pa.RTOS_HOOK_BIN_OFF + pa.RTOS_HOOK_MAX_BYTES] = b"\xAA" * pa.RTOS_HOOK_MAX_BYTES
        hook = b"\x01\x02\x03\x04" * 16
        nf = pa.freq_mhz_to_nf(5804)
        out_rtos = pa.patch_cp_rtos(bytes(rtos), hook, nf)
        self.assertEqual(out_rtos[pa.RTOS_HOOK_CALL_OFF : pa.RTOS_HOOK_CALL_OFF + 3], pa.RTOS_HOOK_CALL_PATCH)
        self.assertEqual(out_rtos[pa.RTOS_HOOK_BIN_OFF : pa.RTOS_HOOK_BIN_OFF + len(hook)], hook)
        self.assertEqual(
            out_rtos[pa.RTOS_HOOK_BIN_OFF + len(hook) : pa.RTOS_HOOK_BIN_OFF + pa.RTOS_HOOK_MAX_BYTES],
            b"\x00" * (pa.RTOS_HOOK_MAX_BYTES - len(hook)),
        )
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(rtos), b"\x00" * (pa.RTOS_HOOK_MAX_BYTES + 1), nf)
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_RXDFE_CACHE_OFF)[0],
            pa.RTOS_RXDFE_CACHE_WB,
        )
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_DMI10_PRIORITY_OFF)[0],
            pa.RTOS_DMI10_PRIORITY_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_SYSMON_SKIP103_OFF)[0],
            pa.RTOS_SYSMON_SKIP103_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_SYSMON_SKIP100_OFF)[0],
            pa.RTOS_SYSMON_SKIP100_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_HLC_PRIORITY_OFF)[0],
            pa.RTOS_HLC_PRIORITY_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out_rtos, pa.RTOS_DMI10_RX_PRIORITY_OFF)[0],
            pa.RTOS_DMI10_RX_PRIORITY_PATCH,
        )
        for off in pa.RTOS_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], nf)
        # Rebuilding an image that already has the cacheable descriptor keeps it.
        already_cached = bytearray(rtos)
        struct.pack_into("<I", already_cached, pa.RTOS_RXDFE_CACHE_OFF,
                         pa.RTOS_RXDFE_CACHE_WB)
        self.assertEqual(
            struct.unpack_from(
                "<I", pa.patch_cp_rtos(bytes(already_cached), hook, nf),
                pa.RTOS_RXDFE_CACHE_OFF,
            )[0],
            pa.RTOS_RXDFE_CACHE_WB,
        )
        # An unexpected descriptor value must fail loudly rather than silently
        # shipping an uncached image again.
        bad_rtos = bytearray(rtos)
        struct.pack_into("<I", bad_rtos, pa.RTOS_RXDFE_CACHE_OFF, 0x12345678)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad_rtos), hook, nf)
        bad_rtos = bytearray(rtos)
        struct.pack_into("<I", bad_rtos, pa.RTOS_DMI10_PRIORITY_OFF, 0x00190004)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad_rtos), hook, nf)
        bad_rtos = bytearray(rtos)
        struct.pack_into("<I", bad_rtos, pa.RTOS_SYSMON_SKIP100_OFF, 0x12345678)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad_rtos), hook, nf)

        x164 = bytearray(0x100000)
        struct.pack_into(
            "<HHI", x164, pa.X164_BAND4_DESC_OFF, 0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ
        )
        out_x164 = pa.patch_cp_x164(bytes(x164), nf)
        # Stock Band 4 descriptor stays intact (including the 500 kHz offset).
        self.assertEqual(
            struct.unpack_from("<HHI", out_x164, pa.X164_BAND4_DESC_OFF),
            (0x09EB, 0x0A80, 5725500),
        )
        for off in pa.X164_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        for off in pa.X164_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], 0)

        out_rtos_all = pa.patch_cp_rtos(bytes(rtos), hook, nf, lock_all_tables=True)
        out_x164_all = pa.patch_cp_x164(bytes(x164), nf, lock_all_tables=True)
        for off in pa.RTOS_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_rtos_all, off)[0], nf)
        for off in pa.X164_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164_all, off)[0], nf)

    def test_build_analog_uses_cp_img_override(self) -> None:
        try:
            pu._aes_ecb_decrypt(b"\x00" * 16, b"\x00" * 16)
        except RuntimeError:
            self.skipTest("AES backend unavailable")
        key = bytes.fromhex("00112233445566778899aabbccddeeff")
        orig_usb = (
            "#!/system/bin/sh\n"
            "if [ $mpstate -eq 0 ] && ([ $sec_state -eq 0 ] || [ $sec_exist -ne 0 ]); then\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm\n"
            "else\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm,adb\n"
            "fi\n"
        ).encode("utf-8")
        lrfs = gzip.compress(_make_synthetic_cpio({"system/bin/setup_usb.sh": orig_usb}))
        rtos = bytearray(0x380000)
        rtos[pa.RTOS_HOOK_CALL_OFF : pa.RTOS_HOOK_CALL_OFF + 3] = pa.RTOS_HOOK_CALL_ORIG
        struct.pack_into("<I", rtos, pa.RTOS_RXDFE_CACHE_OFF, pa.RTOS_RXDFE_CACHE_NOCACHE)
        struct.pack_into("<I", rtos, pa.RTOS_DMI10_PRIORITY_OFF, pa.RTOS_DMI10_PRIORITY_STOCK)
        _seed_sysmon_branches(rtos)
        x164 = bytearray(0x100000)
        struct.pack_into(
            "<HHI", x164, pa.X164_BAND4_DESC_OFF,
            0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ,
        )
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            vendor = root / "vendor"
            vendor.mkdir()
            _make_synthetic_container(vendor / "normal.img", key, [("LRFS", lrfs, 0x06000000)])
            _make_synthetic_container(vendor / "info.img", key, [("INFO", b"I" * 64, 0x01000000)])
            alt_cp = _make_synthetic_container(
                root / "pigeon_wm169_cp.img", key,
                [("RTOS", bytes(rtos), 0x10020000), ("X164", bytes(x164), 0x12804000)],
            )
            hook = root / "hook.bin"
            hook.write_bytes(b"\x01\x02\x03\x04" * 8)
            out = root / "out"
            n_out, c_out, i_out = pa.build_analog_images(
                vendor, out, key, hook, freq_mhz=5804, freeze_agc=False, cp_img=alt_cp,
            )
            self.assertTrue(n_out.exists() and c_out.exists() and i_out.exists())
            c = pu.parse_container(c_out)
            rtos_chunk = next(ch for ch in c.chunks if ch.id == "RTOS")
            rtos_out = c.payload[rtos_chunk.offset : rtos_chunk.offset + rtos_chunk.size]
            self.assertEqual(
                rtos_out[pa.RTOS_HOOK_CALL_OFF : pa.RTOS_HOOK_CALL_OFF + 3],
                pa.RTOS_HOOK_CALL_PATCH,
            )
            self.assertEqual(
                struct.unpack_from("<I", rtos_out, pa.RTOS_DMI10_PRIORITY_OFF)[0],
                pa.RTOS_DMI10_PRIORITY_PATCH,
            )

    def test_patch_analog_freeze_agc(self) -> None:
        x164 = bytearray(0x100000)
        struct.pack_into(
            "<HHI", x164, pa.X164_BAND4_DESC_OFF, 0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ
        )
        # Minimal X164 type-1 segment covering logical address 0x35000..0x36000.
        seg_addr = 0x35000
        struct.pack_into("<III", x164, 0, 1, 0x1000, seg_addr)
        logical = bytearray(0x1000)
        for va, orig, patch in pa.X164_AGC_FREEZE_PATCHES:
            rel = va - seg_addr
            logical[rel : rel + len(orig)] = orig
        swizzled = bytearray(logical)
        for i in range(0, len(swizzled), 16):
            cells = struct.unpack_from("<8H", swizzled, i)
            struct.pack_into("<8H", swizzled, i, *cells[::-1])
        x164[32 : 32 + 0x1000] = swizzled

        nf = pa.freq_mhz_to_nf(5804)
        plain = pa.patch_cp_x164(bytes(x164), nf)
        self.assertEqual(bytes(plain[32 : 32 + 0x1000]), bytes(swizzled))
        out = pa.patch_cp_x164(bytes(x164), nf, freeze_agc=True)
        got = pa._x164_unswizzle_cells(bytes(out[32 : 32 + 0x1000]))
        for va, orig, patch in pa.X164_AGC_FREEZE_PATCHES:
            rel = va - seg_addr
            self.assertEqual(orig[0] != patch[0], True)
            self.assertEqual(got[rel : rel + len(patch)], patch)
        # Re-applying the already-frozen patch is idempotent.
        self.assertEqual(pa.patch_cp_x164(out, nf, freeze_agc=True), out)

        bad_logical = bytearray(pa._x164_unswizzle_cells(bytes(x164[32 : 32 + 0x1000])))
        bad_logical[pa.X164_AGC_FREEZE_PATCHES[0][0] - seg_addr] ^= 0xFF
        bad_swizzled = bytearray(bad_logical)
        for i in range(0, len(bad_swizzled), 16):
            cells = struct.unpack_from("<8H", bad_swizzled, i)
            struct.pack_into("<8H", bad_swizzled, i, *cells[::-1])
        bad = bytearray(x164)
        bad[32 : 32 + 0x1000] = bad_swizzled
        with self.assertRaises(ValueError):
            pa.patch_cp_x164(bytes(bad), nf, freeze_agc=True)

    def test_patch_analog_za530_x164_layout(self) -> None:
        x164 = bytearray(pa.X164_ZA530_SIZE)
        struct.pack_into(
            "<HHI", x164, pa.X164_ZA530_BAND4_DESC_OFF,
            0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ,
        )
        # Minimal X164 type-1 segment covering logical 0x35000..0x36000.
        seg_addr = 0x35000
        struct.pack_into("<III", x164, 0, 1, 0x1000, seg_addr)
        logical = bytearray(0x1000)
        for va, orig, _patch in pa.X164_ZA530_AGC_FREEZE_PATCHES:
            rel = va - seg_addr
            logical[rel : rel + len(orig)] = orig
        for i in range(0, len(logical), 16):
            cells = struct.unpack_from("<8H", logical, i)
            struct.pack_into("<8H", logical, i, *cells[::-1])
        x164[32 : 32 + 0x1000] = logical
        x164[pa.X164_ZA530_5G8_SCAN_TUPLES_OFF : pa.X164_ZA530_5G8_SCAN_TUPLES_OFF + len(pa.X164_ZA530_5G8_SCAN_TUPLES_ORIG)] = pa.X164_ZA530_5G8_SCAN_TUPLES_ORIG
        x164[pa.X164_ZA530_5G8_HOP_OFF : pa.X164_ZA530_5G8_HOP_OFF + len(pa.X164_ZA530_5G8_HOP_ORIG)] = pa.X164_ZA530_5G8_HOP_ORIG
        x164[pa.X164_ZA530_5G8_CHANNEL5_SLOT : pa.X164_ZA530_5G8_CHANNEL5_SLOT + len(pa.X164_ZA530_5G8_CHANNEL5_ORIG)] = pa.X164_ZA530_5G8_CHANNEL5_ORIG
        # Preceding 2.4 GHz tuples at wm 0xE90AC..0xE90C3 map to 0xEBB28.
        for i, count in enumerate((16, 27, 38)):
            struct.pack_into("<H", x164, 0x0EBB28 + 8 * i, count)

        nf = pa.freq_mhz_to_nf(5806)
        base = pa.patch_cp_x164(bytes(x164), nf)
        self.assertEqual(
            struct.unpack_from("<HHI", base, pa.X164_ZA530_BAND4_DESC_OFF),
            (0x09EB, 0x0A80, 5725500),
        )
        for off in pa.X164_ZA530_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", base, off)[0], nf)
        for off in pa.X164_ZA530_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", base, off)[0], 0)
        for base_off in pa.X164_ZA530_BAND4_LIMIT_OFFS:
            for i in range(pa.X164_BAND4_LIMIT_PAIRS):
                self.assertEqual(
                    struct.unpack_from("<HH", base, base_off + 4 * i),
                    (pa.BAND4_NF_MIN, pa.BAND4_NF_MAX),
                )
        # wm169 tables must not be touched on the za530 layout.
        self.assertEqual(struct.unpack_from("<H", base, 0x0DE92C)[0], 0)

        out_all = pa.patch_cp_x164(bytes(x164), nf, lock_all_tables=True)
        for off in pa.X164_ZA530_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_all, off)[0], nf)

        out = pa.patch_cp_x164(
            bytes(x164), nf, lock_all_tables=True, lock_5g8_search=True,
            hold_5g8_search=True, freeze_agc=True,
        )
        for off in pa.X164_ZA530_5G8_SEARCH_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out, off)[0], nf)
        out_no_hold = pa.patch_cp_x164(bytes(x164), nf, lock_5g8_search=True)
        tuples_no_hold = out_no_hold[
            pa.X164_ZA530_5G8_SCAN_TUPLES_OFF : pa.X164_ZA530_5G8_SCAN_TUPLES_OFF
            + len(pa.X164_ZA530_5G8_SCAN_TUPLES_ORIG)
        ]
        for base_off, count, step in ((0, 0x19, 5), (8, 0x29, 3), (16, 0x3C, 2)):
            got_count, start, end, got_step = struct.unpack_from(
                "<HHHH", tuples_no_hold, base_off
            )
            self.assertEqual((got_count, start, end, got_step), (count, nf, nf, step))
        tuples = out[
            pa.X164_ZA530_5G8_SCAN_TUPLES_OFF : pa.X164_ZA530_5G8_SCAN_TUPLES_OFF
            + len(pa.X164_ZA530_5G8_SCAN_TUPLES_ORIG)
        ]
        for base_off, _count, step in ((0, 0x19, 5), (8, 0x29, 3), (16, 0x3C, 2)):
            got_count, start, end, got_step = struct.unpack_from("<HHHH", tuples, base_off)
            self.assertEqual((got_count, start, end, got_step), (1, nf, nf, step))
        for off in pa.X164_ZA530_5G8_HOP_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out, off)[0], nf)
        for off in pa.X164_ZA530_5G8_RACING_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out, off)[0], nf)
        for i in range(pa.X164_ZA530_5G8_TUPLE_COUNT):
            count, start, end, _step = struct.unpack_from(
                "<4H", out, pa.X164_ZA530_5G8_TUPLE_BASE + 8 * i
            )
            self.assertEqual((count, start, end), (1, nf, nf))
        for i in range(pa.X164_ZA530_5G8_TUPLE2_COUNT):
            count, start, end, _step = struct.unpack_from(
                "<4H", out, pa.X164_ZA530_5G8_TUPLE2_BASE + 8 * i
            )
            self.assertEqual((count, start, end), (1, nf, nf))
        for i, count in enumerate((16, 27, 38)):
            self.assertEqual(struct.unpack_from("<H", out, 0x0EBB28 + 8 * i)[0], count)
        seg_logical = pa._x164_unswizzle_cells(bytes(out[32 : 32 + 0x1000]))
        for va, orig, patch in pa.X164_ZA530_AGC_FREEZE_PATCHES:
            rel = va - seg_addr
            self.assertEqual(orig[0] != patch[0], True)
            self.assertEqual(seg_logical[rel : rel + len(patch)], patch)
        # Re-applying the freeze patch alone on the frozen output is idempotent.
        frozen = pa.patch_cp_x164(bytes(x164), nf, freeze_agc=True)
        self.assertEqual(pa.patch_cp_x164(frozen, nf, freeze_agc=True), frozen)

        # Layout detection: a non-za530-sized blob with only the za530
        # descriptor also selects the za530 layout; wm169 descriptor wins.
        probe_long = bytearray(0x100000)
        struct.pack_into(
            "<HHI", probe_long, pa.X164_ZA530_BAND4_DESC_OFF,
            0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ,
        )
        self.assertEqual(pa._select_x164_layout(bytes(probe_long)).name, "za530")
        probe_long[pa.X164_ZA530_BAND4_DESC_OFF : pa.X164_ZA530_BAND4_DESC_OFF + 8] = b"\x00" * 8
        struct.pack_into(
            "<HHI", probe_long, pa.X164_BAND4_DESC_OFF,
            0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ,
        )
        self.assertEqual(pa._select_x164_layout(bytes(probe_long)).name, "wm169")

        # Stock-byte guards for the za530 layout.
        bad = bytearray(x164)
        bad[pa.X164_ZA530_BAND4_DESC_OFF] ^= 0xFF
        with self.assertRaises(ValueError):
            pa.patch_cp_x164(bytes(bad), nf)
        for off, length in (
            (pa.X164_ZA530_5G8_SCAN_TUPLES_OFF, len(pa.X164_ZA530_5G8_SCAN_TUPLES_ORIG)),
            (pa.X164_ZA530_5G8_HOP_OFF, len(pa.X164_ZA530_5G8_HOP_ORIG)),
            (pa.X164_ZA530_5G8_CHANNEL5_SLOT, len(pa.X164_ZA530_5G8_CHANNEL5_ORIG)),
        ):
            bad = bytearray(x164)
            bad[off] ^= 0xFF
            with self.assertRaises(ValueError):
                pa.patch_cp_x164(bytes(bad), nf, lock_5g8_search=True)
        bad_seg = bytearray(pa._x164_unswizzle_cells(bytes(x164[32 : 32 + 0x1000])))
        bad_seg[pa.X164_ZA530_AGC_FREEZE_PATCHES[0][0] - seg_addr] ^= 0xFF
        for i in range(0, len(bad_seg), 16):
            cells = struct.unpack_from("<8H", bad_seg, i)
            struct.pack_into("<8H", bad_seg, i, *cells[::-1])
        bad = bytearray(x164)
        bad[32 : 32 + 0x1000] = bad_seg
        with self.assertRaises(ValueError):
            pa.patch_cp_x164(bytes(bad), nf, freeze_agc=True)

    def test_patch_analog_lock_5g8_search(self) -> None:
        rtos = bytearray(0x380000)
        rtos[pa.RTOS_HOOK_CALL_OFF : pa.RTOS_HOOK_CALL_OFF + 3] = pa.RTOS_HOOK_CALL_ORIG
        struct.pack_into("<I", rtos, pa.RTOS_RXDFE_CACHE_OFF, pa.RTOS_RXDFE_CACHE_NOCACHE)
        struct.pack_into("<I", rtos, pa.RTOS_DMI10_PRIORITY_OFF, pa.RTOS_DMI10_PRIORITY_STOCK)
        _seed_sysmon_branches(rtos)
        for off, orig, _ in pa.RTOS_BAND_MODE_PATCH:
            rtos[off : off + len(orig)] = orig
        for off, orig in pa.RTOS_INIT_MOVW_SITES:
            rtos[off : off + len(orig)] = orig
        rtos[
            pa.RTOS_FUN_10216A74_COUNT_OFF : pa.RTOS_FUN_10216A74_COUNT_OFF
            + len(pa.RTOS_FUN_10216A74_COUNT_ORIG)
        ] = pa.RTOS_FUN_10216A74_COUNT_ORIG
        for off, orig in pa.RTOS_FUN_10216A74_MOVW_SITES:
            rtos[off : off + 4] = orig
        struct.pack_into("<HH", rtos, 0x2BEF72, 0x0001, 0x0053)
        struct.pack_into("<H", rtos, 0x375ACE, 7)
        for rec, count in pa.RTOS_5G8_PLAN_RECORDS:
            struct.pack_into("<I", rtos, rec, count)
        hook = b"\x01\x02\x03\x04" * 16
        nf = pa.freq_mhz_to_nf(5806)

        out_rtos = pa.patch_cp_rtos(bytes(rtos), hook, nf, lock_5g8_search=True)
        for off, _, patch in pa.RTOS_BAND_MODE_PATCH:
            self.assertEqual(out_rtos[off : off + len(patch)], patch)
        for off, _ in pa.RTOS_INIT_MOVW_SITES:
            self.assertEqual(out_rtos[off : off + 4], struct.pack("<HH", nf, 0xE300))
        self.assertEqual(
            out_rtos[
                pa.RTOS_FUN_10216A74_COUNT_OFF : pa.RTOS_FUN_10216A74_COUNT_OFF + 4
            ],
            pa.RTOS_FUN_10216A74_COUNT_ORIG,
        )
        for off, _ in pa.RTOS_FUN_10216A74_MOVW_SITES:
            self.assertEqual(
                struct.unpack_from("<I", out_rtos, off)[0],
                0xE3000000 | ((nf & 0xF000) << 4) | (nf & 0x0FFF),
            )
        for off in pa.RTOS_5G8_SEARCH_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], nf)
        self.assertEqual(struct.unpack_from("<HH", out_rtos, 0x2BEF72), (0x0001, 0x0053))
        # Newly covered trailing 5.8 GHz min/max slots and untouched 2.4 GHz tail.
        for off in range(0x2BF418, 0x2BF488, 2):
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], nf)
        for off in range(0x2BF488, 0x2BF4A0, 2):
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], 0)
        # Complete tail + adjacent lists.
        for off in (0x375AD0, 0x375AD2, 0x375AD4, 0x375AD6, 0x375AD8, 0x375ADA, 0x375ADC):
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], nf)
        for off in range(0x375AF8, 0x375B04, 2):
            self.assertEqual(struct.unpack_from("<H", out_rtos, off)[0], nf)
        # Six 5.8 GHz frequency-plan blocks: all 61 values rewritten as u32.
        for rec, count in pa.RTOS_5G8_PLAN_RECORDS:
            self.assertEqual(struct.unpack_from("<I", out_rtos, rec)[0], count)
            for i in range(count):
                self.assertEqual(struct.unpack_from("<I", out_rtos, rec + 4 + 4 * i)[0], nf)

        # Mismatch guards must raise ValueError.
        bad_rtos = bytearray(rtos)
        bad_rtos[0x16E310] ^= 0xFF
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad_rtos), hook, nf, lock_5g8_search=True)
        bad_rtos = bytearray(rtos)
        struct.pack_into("<I", bad_rtos, pa.RTOS_5G8_PLAN_RECORDS[0][0], 99)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad_rtos), hook, nf, lock_5g8_search=True)

        # Hold experiment: every 5.8 GHz search tuple collapses to count=1
        # while start/end remain locked to nf.
        out_rtos_hold = pa.patch_cp_rtos(bytes(rtos), hook, nf, lock_5g8_search=True, hold_5g8_search=True)
        for i in range(pa.RTOS_5G8_TUPLE_COUNT):
            off = pa.RTOS_5G8_TUPLE_BASE + 8 * i
            start, _step, count, end = struct.unpack_from("<4H", out_rtos_hold, off)
            self.assertEqual((start, count, end), (nf, 1, nf))

        x164 = bytearray(0x100000)
        struct.pack_into(
            "<HHI", x164, pa.X164_BAND4_DESC_OFF, 0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ
        )
        struct.pack_into("<H", x164, 0x0E4CD4, 0x0020)
        struct.pack_into("<H", x164, 0x0E4D1C, 0x0020)
        struct.pack_into("<H", x164, 0x0E4D64, 0x0020)
        struct.pack_into("<H", x164, 0x0E4DA6, 0x0303)
        x164[0x0E8D44:0x0E8D48] = bytes.fromhex("08090a0b")
        x164[pa.X164_5G8_SCAN_TUPLES_OFF : pa.X164_5G8_SCAN_TUPLES_OFF + len(pa.X164_5G8_SCAN_TUPLES_ORIG)] = pa.X164_5G8_SCAN_TUPLES_ORIG
        x164[pa.X164_5G8_HOP_OFF : pa.X164_5G8_HOP_OFF + len(pa.X164_5G8_HOP_ORIG)] = pa.X164_5G8_HOP_ORIG
        x164[pa.X164_5G8_CHANNEL5_SLOT : pa.X164_5G8_CHANNEL5_SLOT + len(pa.X164_5G8_CHANNEL5_ORIG)] = pa.X164_5G8_CHANNEL5_ORIG
        # Preceding 2.4 GHz tuples at 0xE90AC..0xE90C3 keep their stock counts.
        for i, count in enumerate((16, 27, 38)):
            struct.pack_into("<H", x164, 0xE90AC + 8 * i, count)

        out_x164 = pa.patch_cp_x164(bytes(x164), nf, lock_5g8_search=True)
        for off in pa.X164_5G8_SEARCH_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        # The entire 5-entry list at 0xDE92C is now locked, including the fifth
        # entry at 0xDE934.
        for off in (0x0DE92C, 0x0DE92E, 0x0DE930, 0x0DE932, 0x0DE934):
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        for off in range(0x0DE936, 0x0DE946, 2):
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        # Scan tuples keep count/step while start/end collapse to nf.
        tuples = out_x164[pa.X164_5G8_SCAN_TUPLES_OFF : pa.X164_5G8_SCAN_TUPLES_OFF + len(pa.X164_5G8_SCAN_TUPLES_ORIG)]
        for base, count, step in ((0x0E90C4, 0x19, 5), (0x0E90CC, 0x29, 3), (0x0E90D4, 0x3C, 2)):
            off = base - pa.X164_5G8_SCAN_TUPLES_OFF
            got_count, start, end, got_step = struct.unpack_from("<HHHH", tuples, off)
            self.assertEqual((got_count, start, end, got_step), (count, nf, nf, step))
        for off in pa.X164_5G8_HOP_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        for off in pa.X164_5G8_RACING_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out_x164, off)[0], nf)
        self.assertEqual(struct.unpack_from("<H", out_x164, 0x0E4CD4)[0], 0x0020)
        self.assertEqual(struct.unpack_from("<H", out_x164, 0x0E4D1C)[0], 0x0020)
        self.assertEqual(struct.unpack_from("<H", out_x164, 0x0E4D64)[0], 0x0020)
        self.assertEqual(struct.unpack_from("<H", out_x164, 0x0E4DA6)[0], 0x0303)
        self.assertEqual(out_x164[0x0E8D44:0x0E8D48], bytes.fromhex("08090a0b"))
        # Hold experiment: all 18 + 3 5.8 GHz tuples have count=1, start=end=nf;
        # the preceding 2.4 GHz tuple counts stay untouched.
        out_x164_hold = pa.patch_cp_x164(bytes(x164), nf, lock_5g8_search=True, hold_5g8_search=True)
        for i in range(pa.X164_5G8_TUPLE_COUNT):
            off = pa.X164_5G8_TUPLE_BASE + 8 * i
            count, start, end, _step = struct.unpack_from("<4H", out_x164_hold, off)
            self.assertEqual((count, start, end), (1, nf, nf))
        for i in range(pa.X164_5G8_TUPLE2_COUNT):
            off = pa.X164_5G8_TUPLE2_BASE + 8 * i
            count, start, end, _step = struct.unpack_from("<4H", out_x164_hold, off)
            self.assertEqual((count, start, end), (1, nf, nf))
        for i, count in enumerate((16, 27, 38)):
            self.assertEqual(struct.unpack_from("<H", out_x164_hold, 0xE90AC + 8 * i)[0], count)

        # Mismatch guards for the new 5.8 GHz tables.
        for off, length in (
            (pa.X164_5G8_SCAN_TUPLES_OFF, len(pa.X164_5G8_SCAN_TUPLES_ORIG)),
            (pa.X164_5G8_HOP_OFF, len(pa.X164_5G8_HOP_ORIG)),
            (pa.X164_5G8_CHANNEL5_SLOT, len(pa.X164_5G8_CHANNEL5_ORIG)),
        ):
            bad_x164 = bytearray(x164)
            bad_x164[off] ^= 0xFF
            with self.assertRaises(ValueError):
                pa.patch_cp_x164(bytes(bad_x164), nf, lock_5g8_search=True)


    def test_patch_analog_za530_rtos_synthetic(self) -> None:
        nf = pa.freq_mhz_to_nf(5658)
        rtos = bytearray(0x3A5000)
        rtos[
            pa.ZA530_RTOS_HOOK_CALL_OFF : pa.ZA530_RTOS_HOOK_CALL_OFF + 4
        ] = bytes.fromhex("3defffeb")
        struct.pack_into(
            "<I", rtos, pa.ZA530_RTOS_RXDFE_CACHE_OFF, pa.ZA530_RTOS_RXDFE_CACHE_NOCACHE
        )
        struct.pack_into(
            "<I", rtos, pa.ZA530_RTOS_DMI10_PRIORITY_OFF,
            pa.ZA530_RTOS_DMI10_PRIORITY_STOCK,
        )
        _seed_sysmon_branches(rtos, za530=True)
        for o, orig, _ in pa.ZA530_RTOS_BAND_MODE_PATCH:
            rtos[o : o + len(orig)] = orig
        self.assertTrue(pa._is_za530_rtos(bytes(rtos)))

        # Synthetic wm169-linked hook: absolute return target, one self pointer,
        # and the optional watch/debug helper literals must be rebased/remapped.
        hook = bytearray(0x200)
        hook[0x10:0x14] = struct.pack("<I", 0x100747FC)
        hook[0x100:0x104] = struct.pack("<I", pa.ZA530_RTOS_HOOK_OLD_BASE_VA + 0x20)
        off = 0x104
        for key in pa.ZA530_HOOK_ABS_REMAP:
            if key == 0x100747FC:
                continue
            hook[off : off + 4] = struct.pack("<I", key)
            off += 4
        out = pa.patch_cp_rtos(bytes(rtos), bytes(hook), nf)
        self.assertEqual(
            out[pa.ZA530_RTOS_HOOK_CALL_OFF : pa.ZA530_RTOS_HOOK_CALL_OFF + 3],
            pa.ZA530_RTOS_HOOK_CALL_PATCH,
        )
        self.assertEqual(
            out[pa.ZA530_RTOS_HOOK_CALL_OFF : pa.ZA530_RTOS_HOOK_CALL_OFF + 4].hex(),
            "bc2e07eb",
        )
        inst = out[pa.ZA530_RTOS_HOOK_BIN_OFF : pa.ZA530_RTOS_HOOK_BIN_OFF + len(hook)]
        self.assertEqual(inst[: len(hook)], bytes(hook[:0x10]) + struct.pack("<I", 0x10074C80) + bytes(hook[0x14:0x100])
                         + struct.pack("<I", pa.ZA530_RTOS_HOOK_BASE_VA + 0x20)
                         + b"".join(
                             struct.pack("<I", pa.ZA530_HOOK_ABS_REMAP[k])
                             for k in pa.ZA530_HOOK_ABS_REMAP if k != 0x100747FC
                         )
                         + b"\x00" * (len(hook) - off))
        self.assertEqual(
            out[pa.ZA530_RTOS_HOOK_BIN_OFF + len(hook) : pa.ZA530_RTOS_HOOK_BIN_OFF + 0x1000],
            b"\x00" * (0x1000 - len(hook)),
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_RXDFE_CACHE_OFF)[0],
            pa.ZA530_RTOS_RXDFE_CACHE_WB,
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_DMI10_PRIORITY_OFF)[0],
            pa.ZA530_RTOS_DMI10_PRIORITY_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_SYSMON_SKIP103_OFF)[0],
            pa.ZA530_RTOS_SYSMON_SKIP103_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_SYSMON_SKIP100_OFF)[0],
            pa.ZA530_RTOS_SYSMON_SKIP100_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_HLC_PRIORITY_OFF)[0],
            pa.ZA530_RTOS_HLC_PRIORITY_PATCH,
        )
        self.assertEqual(
            struct.unpack_from("<I", out, pa.ZA530_RTOS_DMI10_RX_PRIORITY_OFF)[0],
            pa.ZA530_RTOS_DMI10_RX_PRIORITY_PATCH,
        )
        for i in range(pa.ZA530_RTOS_BAND4_LIMIT_PAIRS):
            self.assertEqual(
                struct.unpack_from(
                    "<HH", out, pa.ZA530_RTOS_BAND4_LIMIT_OFF + 4 * i
                ),
                (pa.BAND4_NF_MIN, pa.BAND4_NF_MAX),
            )
        for off in pa.ZA530_RTOS_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out, off)[0], nf)
        for off in pa.ZA530_RTOS_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out, off)[0], 0)
        self.assertEqual(out[0x1784F4:0x1784F8], bytes.fromhex("0040a0e1"))

        # Full 5.8 GHz lock requires all stock guard bytes; populate them.
        full = bytearray(rtos)
        for o, orig, _ in pa.ZA530_RTOS_BAND_MODE_PATCH:
            full[o : o + len(orig)] = orig
        for o, orig in pa.ZA530_RTOS_INIT_MOVW_SITES:
            full[o : o + len(orig)] = orig
        full[
            pa.ZA530_RTOS_FUN_10216A74_COUNT_OFF : pa.ZA530_RTOS_FUN_10216A74_COUNT_OFF
            + len(pa.ZA530_RTOS_FUN_10216A74_COUNT_ORIG)
        ] = pa.ZA530_RTOS_FUN_10216A74_COUNT_ORIG
        for o, orig in pa.ZA530_RTOS_FUN_10216A74_MOVW_SITES:
            full[o : o + 4] = orig
        struct.pack_into(
            "<H", full, pa.ZA530_RTOS_TAIL_COUNT_OFF,
            pa.ZA530_RTOS_TAIL_COUNT_EXPECTED,
        )
        for rec, count in pa.ZA530_RTOS_5G8_PLAN_RECORDS:
            struct.pack_into("<I", full, rec, count)
        out2 = pa.patch_cp_rtos(
            bytes(full), bytes(hook), nf, lock_5g8_search=True, hold_5g8_search=True
        )
        for o, _, patch in pa.ZA530_RTOS_BAND_MODE_PATCH:
            self.assertEqual(out2[o : o + len(patch)], patch)
        self.assertEqual(out2[0x1784F4:0x1784F8], bytes.fromhex("0240a0e3"))
        for o, _ in pa.ZA530_RTOS_INIT_MOVW_SITES:
            self.assertEqual(out2[o : o + 4], struct.pack("<HH", nf, 0xE300))
        for o, _ in pa.ZA530_RTOS_FUN_10216A74_MOVW_SITES:
            self.assertEqual(
                struct.unpack_from("<I", out2, o)[0],
                0xE3000000 | ((nf & 0xF000) << 4) | (nf & 0x0FFF),
            )
        self.assertEqual(
            out2[
                pa.ZA530_RTOS_FUN_10216A74_COUNT_OFF : pa.ZA530_RTOS_FUN_10216A74_COUNT_OFF + 4
            ],
            pa.ZA530_RTOS_FUN_10216A74_COUNT_ORIG,
        )
        for rec, count in pa.ZA530_RTOS_5G8_PLAN_RECORDS:
            self.assertEqual(struct.unpack_from("<I", out2, rec)[0], count)
            for i in range(count):
                self.assertEqual(
                    struct.unpack_from("<I", out2, rec + 4 + 4 * i)[0], nf
                )
        for o in pa.ZA530_RTOS_5G8_SEARCH_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out2, o)[0], nf)
        for i in range(pa.ZA530_RTOS_5G8_TUPLE_COUNT):
            self.assertEqual(
                struct.unpack_from(
                    "<H", out2, pa.ZA530_RTOS_5G8_TUPLE_BASE + 8 * i + 4
                )[0],
                1,
            )
        for o in pa.ZA530_RTOS_EXTRA_NF_SLOTS:
            self.assertEqual(struct.unpack_from("<H", out2, o)[0], nf)

        # Mismatch guards.
        for field, value in (
            (pa.ZA530_RTOS_RXDFE_CACHE_OFF, 0x12345678),
            (pa.ZA530_RTOS_DMI10_PRIORITY_OFF, 0x00190004),
        ):
            bad = bytearray(rtos)
            struct.pack_into("<I", bad, field, value)
            with self.assertRaises(ValueError):
                pa.patch_cp_rtos(bytes(bad), bytes(hook), nf)
        bad = bytearray(full)
        bad[0x219BB4] ^= 0xFF
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad), bytes(hook), nf, lock_5g8_search=True)
        bad = bytearray(full)
        struct.pack_into("<I", bad, pa.ZA530_RTOS_5G8_PLAN_RECORDS[0][0], 99)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad), bytes(hook), nf, lock_5g8_search=True)
        bad = bytearray(full)
        struct.pack_into("<H", bad, pa.ZA530_RTOS_TAIL_COUNT_OFF, 6)
        with self.assertRaises(ValueError):
            pa.patch_cp_rtos(bytes(bad), bytes(hook), nf, lock_5g8_search=True)

    def test_build_analog_za530_and_mixed_layout_guard(self) -> None:
        try:
            pu._aes_ecb_decrypt(b"\x00" * 16, b"\x00" * 16)
        except RuntimeError:
            self.skipTest("AES backend unavailable")
        key = bytes.fromhex("00112233445566778899aabbccddeeff")
        orig_usb = (
            "#!/system/bin/sh\n"
            "if [ $mpstate -eq 0 ] && ([ $sec_state -eq 0 ] || [ $sec_exist -ne 0 ]); then\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm\n"
            "else\n"
            "  setprop sys.usb.config rndis,mass_storage,bulk,acm,adb\n"
            "fi\n"
        ).encode("utf-8")
        lrfs = gzip.compress(_make_synthetic_cpio({"system/bin/setup_usb.sh": orig_usb}))
        rtos = bytearray(0x3A5000)
        rtos[
            pa.ZA530_RTOS_HOOK_CALL_OFF : pa.ZA530_RTOS_HOOK_CALL_OFF + 4
        ] = bytes.fromhex("3defffeb")
        struct.pack_into(
            "<I", rtos, pa.ZA530_RTOS_RXDFE_CACHE_OFF, pa.ZA530_RTOS_RXDFE_CACHE_NOCACHE
        )
        struct.pack_into(
            "<I", rtos, pa.ZA530_RTOS_DMI10_PRIORITY_OFF,
            pa.ZA530_RTOS_DMI10_PRIORITY_STOCK,
        )
        _seed_sysmon_branches(rtos, za530=True)
        x164 = bytearray(0x100000)
        x164[
            pa.X164_ZA530_BAND4_DESC_OFF : pa.X164_ZA530_BAND4_DESC_OFF + 8
        ] = struct.pack("<HHI", 0x09EB, 0x0A80, pa.X164_BAND4_ORIG_BASE_KHZ)
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            vendor = root / "vendor"
            vendor.mkdir()
            _make_synthetic_container(vendor / "normal.img", key, [("LRFS", lrfs, 0x06000000)])
            _make_synthetic_container(vendor / "info.img", key, [("INFO", b"I" * 64, 0x01000000)])
            cp_za = _make_synthetic_container(
                root / "cp_za.img", key,
                [("RTOS", bytes(rtos), 0x10020000), ("X164", bytes(x164), 0x12804000)],
            )
            hook = root / "hook.bin"
            hook.write_bytes(b"\x01\x02\x03\x04" * 8)
            out = root / "out"
            _, c_out, _ = pa.build_analog_images(
                vendor, out, key, hook, freq_mhz=5804, freeze_agc=False, cp_img=cp_za,
            )
            c = pu.parse_container(c_out)
            chunks = {ch.id: c.payload[ch.offset : ch.offset + ch.size] for ch in c.chunks}
            self.assertEqual(
                chunks["RTOS"][
                    pa.ZA530_RTOS_HOOK_CALL_OFF : pa.ZA530_RTOS_HOOK_CALL_OFF + 3
                ],
                pa.ZA530_RTOS_HOOK_CALL_PATCH,
            )
            self.assertEqual(
                struct.unpack_from(
                    "<I", chunks["RTOS"], pa.ZA530_RTOS_DMI10_PRIORITY_OFF
                )[0],
                pa.ZA530_RTOS_DMI10_PRIORITY_PATCH,
            )
            self.assertEqual(
                struct.unpack_from(
                    "<HH", chunks["X164"], pa.X164_ZA530_BAND4_LIMIT_OFFS[0]
                ),
                (pa.BAND4_NF_MIN, pa.BAND4_NF_MAX),
            )
            # Mixed RTOS/X164 layouts must be rejected rather than patched with
            # incompatible offset tables.
            cp_mixed = _make_synthetic_container(
                root / "cp_mixed.img", key,
                [("RTOS", bytes(rtos), 0x10020000), ("X164", bytes(0x100000), 0x12804000)],
            )
            with self.assertRaises(ValueError):
                pa.build_analog_images(
                    vendor, root / "out2", key, hook, freq_mhz=5804, cp_img=cp_mixed,
                )


if __name__ == "__main__":
    unittest.main()
