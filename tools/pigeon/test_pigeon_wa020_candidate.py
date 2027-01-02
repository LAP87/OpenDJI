#!/usr/bin/env python3
"""Synthetic unit tests for tools/pigeon/pigeon_patch_wa020.py."""

from __future__ import annotations

import json
import struct
import sys
import unittest
from pathlib import Path

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_patch_wa020 as pw


def _synthetic_rtos() -> bytes:
    buf = bytearray(pw.STOCK_RTOS_SIZE)
    struct.pack_into("<35H", buf, pw.SDR_ID_TABLE_OFF, *pw.STOCK_SDR_ID_TABLE)
    for off, _va, old, _new in (
        pw.RTOS_LEN_GETTER,
        pw.RTOS_TABLE_PTR,
        pw.RTOS_IS_ZA530_LITE,
        pw.RTOS_PEER_FILTER1,
        pw.RTOS_CN_BAND_SEL,
        pw.RTOS_GET_LOCAL_SDR_ID,
    ):
        buf[off:off + len(old)] = old
    return bytes(buf)


def _synthetic_phys() -> bytes:
    buf = bytearray(pw.STOCK_PHYS_SIZE)
    struct.pack_into("<H", buf, 0x0000, pw.PHYS_STOCK_LOCAL_ID)
    struct.pack_into("<I", buf, 0x0018, 2)
    struct.pack_into("<H", buf, 0x001C, 0xBC01)
    struct.pack_into("<H", buf, 0x0020, pw.PHYS_STOCK_SECOND_PEER_ID)
    struct.pack_into("<I", buf, 0x0024, 0x52555555)
    for base, peer in ((0x0800, 0xBC01), (0x1000, 0xBC01)):
        struct.pack_into("<H", buf, base, pw.PHYS_STOCK_LOCAL_ID)
        struct.pack_into("<H", buf, base + 4, peer)
    for base, peer in ((0x0828, pw.PHYS_STOCK_SECOND_PEER_ID), (0x1028, pw.PHYS_STOCK_SECOND_PEER_ID)):
        struct.pack_into("<H", buf, base, pw.PHYS_STOCK_LOCAL_ID)
        struct.pack_into("<H", buf, base + 4, peer)
    return bytes(buf)


class TestPigeonWa020Candidate(unittest.TestCase):
    def test_movw_encoding_matches_assembler(self) -> None:
        self.assertEqual(pw._movw_bytes(0, 0x009E).hex(), "9e0000e3")
        self.assertEqual(pw._movw_bytes(1, 0x009E).hex(), "9e1000e3")
        self.assertEqual(pw._movw_bytes(4, 0xA8C1).hex(), "c1480ae3")
        with self.assertRaises(ValueError):
            pw._movw_bytes(16, 1)
        with self.assertRaises(ValueError):
            pw._movw_bytes(1, 0x10000)

    def test_patch_rtos_a2(self) -> None:
        src = _synthetic_rtos()
        out = pw.patch_rtos(src, local_peer_id=pw.WA020_LOCAL_PEER_ID)
        self.assertEqual(len(out), pw.NEW_RTOS_SIZE)
        self.assertEqual(out[pw.RTOS_LEN_GETTER[0]:pw.RTOS_LEN_GETTER[0] + 4], pw.RTOS_LEN_GETTER[3])
        self.assertEqual(out[pw.RTOS_TABLE_PTR[0]:pw.RTOS_TABLE_PTR[0] + 4], pw.RTOS_TABLE_PTR[3])
        new_ptr = struct.unpack_from("<I", out, pw.RTOS_TABLE_PTR[0])[0]
        self.assertEqual(new_ptr, pw.SDR_ID_TABLE_NEW_VA)
        start = pw.RTOS_IS_ZA530_LITE[0]
        self.assertEqual(
            out[start:start + len(pw.RTOS_IS_ZA530_LITE[3])],
            pw.RTOS_IS_ZA530_LITE[3],
        )
        self.assertEqual(
            out[pw.RTOS_PEER_FILTER1[0]:pw.RTOS_PEER_FILTER1[0] + 4],
            pw._movw_bytes(1, pw.WA020_SDR_ID),
        )
        self.assertEqual(
            out[pw.RTOS_CN_BAND_SEL[0]:pw.RTOS_CN_BAND_SEL[0] + 4],
            pw._movw_bytes(0, pw.WA020_SDR_ID),
        )
        self.assertEqual(
            out[pw.RTOS_GET_LOCAL_SDR_ID[0]:pw.RTOS_GET_LOCAL_SDR_ID[0] + 4],
            pw._movw_bytes(4, pw.WA020_LOCAL_PEER_ID),
        )
        table = struct.unpack_from("<52H", out, pw.SDR_ID_TABLE_NEW_OFF)
        self.assertEqual(table, pw.STOCK_SDR_ID_TABLE + pw.SDR_ID_TABLE_EXTENSION)
        self.assertEqual(table[50], pw.WA020_SDR_ID)
        self.assertEqual(table[51], 0x009F)
        # The old table is left in place; the pointer no longer references it.
        self.assertEqual(
            struct.unpack_from("<35H", out, pw.SDR_ID_TABLE_OFF),
            pw.STOCK_SDR_ID_TABLE,
        )

    def test_patch_rtos_a1_keeps_local_id(self) -> None:
        src = _synthetic_rtos()
        out = pw.patch_rtos(src, local_peer_id=None)
        self.assertEqual(
            out[pw.RTOS_GET_LOCAL_SDR_ID[0]:pw.RTOS_GET_LOCAL_SDR_ID[0] + 4],
            pw.RTOS_GET_LOCAL_SDR_ID[2],
        )
        self.assertEqual(struct.unpack_from("<H", out, pw.SDR_ID_TABLE_NEW_OFF + 100)[0], pw.WA020_SDR_ID)

    def test_patch_rtos_rejects_unexpected_bytes(self) -> None:
        src = bytearray(_synthetic_rtos())
        src[pw.RTOS_LEN_GETTER[0]] ^= 0xFF
        with self.assertRaises(ValueError):
            pw.patch_rtos(bytes(src))
        with self.assertRaises(ValueError):
            pw.patch_rtos(b"\x00" * 16)
        bad_table = bytearray(_synthetic_rtos())
        struct.pack_into("<H", bad_table, pw.SDR_ID_TABLE_OFF, 0x1234)
        with self.assertRaises(ValueError):
            pw.patch_rtos(bytes(bad_table))

    def test_patch_phys_a2_and_a1(self) -> None:
        src = _synthetic_phys()
        out_a2 = pw.patch_phys(src, local_peer_id=pw.WA020_LOCAL_PEER_ID)
        for off in pw.PHYS_LOCAL_ID_OFFSETS:
            self.assertEqual(struct.unpack_from("<H", out_a2, off)[0], pw.WA020_LOCAL_PEER_ID)
        for off in pw.PHYS_PEER_ID_OFFSETS:
            self.assertEqual(struct.unpack_from("<H", out_a2, off)[0], pw.WA020_SDR_ID)
        self.assertEqual(struct.unpack_from("<H", out_a2, 0x1C)[0], 0xBC01)
        self.assertEqual(struct.unpack_from("<H", out_a2, 0x804)[0], 0xBC01)
        self.assertEqual(struct.unpack_from("<I", out_a2, 0x24)[0], 0x52555555)

        out_a1 = pw.patch_phys(src, local_peer_id=None)
        for off in pw.PHYS_LOCAL_ID_OFFSETS:
            self.assertEqual(struct.unpack_from("<H", out_a1, off)[0], pw.PHYS_STOCK_LOCAL_ID)
        for off in pw.PHYS_PEER_ID_OFFSETS:
            self.assertEqual(struct.unpack_from("<H", out_a1, off)[0], pw.WA020_SDR_ID)

    def test_patch_phys_rejects_unexpected_bytes(self) -> None:
        src = bytearray(_synthetic_phys())
        src[0] ^= 0xFF
        with self.assertRaises(ValueError):
            pw.patch_phys(bytes(src))
        bad_count = bytearray(_synthetic_phys())
        struct.pack_into("<I", bad_count, 0x18, 3)
        with self.assertRaises(ValueError):
            pw.patch_phys(bytes(bad_count))
        bad_magic = bytearray(_synthetic_phys())
        struct.pack_into("<I", bad_magic, 0x24, 0)
        with self.assertRaises(ValueError):
            pw.patch_phys(bytes(bad_magic))

    def test_crc16_and_nvram(self) -> None:
        self.assertEqual(pw.duss_crc16(b""), 0x3692)
        self.assertEqual(pw.duss_crc16(b"123456789"), 0x7109)
        self.assertEqual(pw.duss_crc16(bytes(range(16))), 0x7A3C)
        src = bytearray(pw.STOCK_NVRAM_SIZE)
        src[0x81E:0x820] = b"\x00\x00"
        out = pw.patch_nvram_lite(bytes(src))
        self.assertEqual(out[0x16F], 1)
        self.assertTrue(pw.verify_nvram_lite(out))
        bad = bytearray(out)
        bad[0x16F] = 0
        self.assertFalse(pw.verify_nvram_lite(bytes(bad)))
        bad2 = bytearray(out)
        bad2[0x81E] ^= 0xFF
        self.assertFalse(pw.verify_nvram_lite(bytes(bad2)))
        with self.assertRaises(ValueError):
            pw.patch_nvram_lite(b"\x00" * 10)

    def test_dji_json_patches(self) -> None:
        base = (
            '{\n  "sdrs_agent_service": {\n    "configuration": {\n'
            '      "multi_type_compatibility": {\n'
            '        "multi_type_default": "wm169",\n'
            '        "support_type": [\n'
            + pw._G2_ZA530_LITE_LINE + "\n"
            '        ]\n      }\n    }\n  }\n}\n'
        )
        alias = pw.patch_dji_json_alias(base)
        alias_doc = json.loads(alias)
        entries = pw._find_support_type(alias_doc)
        self.assertEqual(len(entries), 1)
        self.assertEqual(entries[0]["firmware_fold"], "pigeon_wa020")
        self.assertEqual(entries[0]["nvram_fold"], "nvram_wa020")
        self.assertEqual(entries[0]["firmware_nvram"], "pigeon_wa020")
        self.assertNotIn(pw._G2_ZA530_LITE_LINE, alias)

        dedicated = pw.patch_dji_json_dedicated(base)
        ded_doc = json.loads(dedicated)
        entries = pw._find_support_type(ded_doc)
        self.assertEqual(len(entries), 2)
        self.assertEqual(entries[1]["drone_type"], 124)
        self.assertEqual(entries[1]["sdr_id"], 158)
        self.assertEqual(entries[1]["drone_name"], "wa020")

        with self.assertRaises(ValueError):
            pw.patch_dji_json_alias("{}")
        with self.assertRaises(ValueError):
            pw.patch_dji_json_alias(pw._G2_ZA530_LITE_LINE + "\n" + pw._G2_ZA530_LITE_LINE + "\n")


if __name__ == "__main__":
    unittest.main()
