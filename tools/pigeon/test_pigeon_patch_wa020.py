#!/usr/bin/env python3
"""Synthetic unit tests for tools/pigeon/pigeon_patch_wa020.py.

Never touches vendor firmware, vendor keys, or hardware.
"""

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


def _make_synthetic_rtos() -> bytes:
    buf = bytearray(pw.RTOS_STOCK_SIZE)
    # Populate stock g_sdr_id_tbl[35]
    tbl = [0x0000] * pw.RTOS_ORIG_TBL_COUNT
    tbl[0] = pw.SDR_ID_G2
    tbl[33] = pw.SDR_ID_ZA530_PRO
    tbl[34] = pw.SDR_ID_ZA530_LITE
    struct.pack_into(f"<{pw.RTOS_ORIG_TBL_COUNT}H", buf, pw.RTOS_ORIG_TBL_OFF, *tbl)
    buf[pw.OFF_GET_SDR_ID_TBL_LEN : pw.OFF_GET_SDR_ID_TBL_LEN + 4] = pw.ORIG_GET_SDR_ID_TBL_LEN
    buf[pw.OFF_SDR_ID_TBL_PTR : pw.OFF_SDR_ID_TBL_PTR + 4] = pw.ORIG_SDR_ID_TBL_PTR
    buf[pw.OFF_IS_ZA530_LITE : pw.OFF_IS_ZA530_LITE + 12] = pw.ORIG_IS_ZA530_LITE
    buf[pw.OFF_PEER_FILTER_1_LITE : pw.OFF_PEER_FILTER_1_LITE + 4] = pw.ORIG_PEER_FILTER_1_LITE
    buf[pw.OFF_CN_BAND_SEL_LITE : pw.OFF_CN_BAND_SEL_LITE + 4] = pw.ORIG_CN_BAND_SEL_LITE
    buf[pw.OFF_GET_LOCAL_SDR_ID : pw.OFF_GET_LOCAL_SDR_ID + 4] = pw.ORIG_GET_LOCAL_SDR_ID
    return bytes(buf)


def _make_synthetic_phys() -> bytes:
    buf = bytearray(pw.PHYS_SIZE)
    struct.pack_into("<I", buf, 0x00, pw.SDR_ID_G2)
    struct.pack_into(
        "<5I", buf, 0x14,
        pw.PHYS_MAGIC_START, 2, pw.SDR_ID_ZA530_PRO, pw.SDR_ID_ZA530_LITE, pw.PHYS_MAGIC_END,
    )
    for base in (pw.PHYS_TBL_A_OFF, pw.PHYS_TBL_B_OFF):
        struct.pack_into("<II", buf, base, pw.SDR_ID_G2, pw.SDR_ID_ZA530_PRO)
        struct.pack_into("<II", buf, base + pw.PHYS_REC_SIZE, pw.SDR_ID_G2, pw.SDR_ID_ZA530_LITE)
    return bytes(buf)


def _make_synthetic_nvram() -> bytes:
    buf = bytearray(pw.NVRAM_SIZE)
    buf[0:4] = b"SDRH"
    buf[pw.NVRAM_FLAG_OFF] = 0
    crc = pw.dji_nvram_crc16(bytes(buf[pw.NVRAM_HDR_LEN : pw.NVRAM_CRC_OFF]))
    struct.pack_into("<H", buf, pw.NVRAM_CRC_OFF, crc)
    return bytes(buf)


class PigeonPatchWa020Tests(unittest.TestCase):
    def test_arm_encodings(self) -> None:
        self.assertEqual(pw.encode_arm_movw(1, 0x009E), struct.pack("<I", 0xE300109E))
        self.assertEqual(pw.encode_arm_movw(0, 0x009E), struct.pack("<I", 0xE300009E))
        self.assertEqual(pw.encode_arm_movw(4, 0xA8C1), struct.pack("<I", 0xE30A48C1))
        self.assertEqual(pw.encode_arm_cmp_imm8(1, 0x9E), struct.pack("<I", 0xE351009E))

    def test_nvram_crc_roundtrip(self) -> None:
        nv = _make_synthetic_nvram()
        patched, meta = pw.patch_rta7_nvram(nv, flag_16f=1)
        self.assertEqual(patched[pw.NVRAM_FLAG_OFF], 1)
        self.assertNotEqual(meta["old_crc16_le"], meta["new_crc16_le"])
        # Re-running verifies the newly computed CRC is valid.
        repatched, _ = pw.patch_rta7_nvram(patched, flag_16f=0)
        self.assertEqual(repatched, nv)

    def test_nvram_rejects_corrupt_crc(self) -> None:
        bad = bytearray(_make_synthetic_nvram())
        bad[0x40] ^= 0xFF
        with self.assertRaises(ValueError):
            pw.patch_rta7_nvram(bytes(bad), flag_16f=1)

    def test_rtos_patch_a1_and_a2(self) -> None:
        rtos = _make_synthetic_rtos()
        p_a1, log_a1 = pw.patch_cp_rtos_wa020(rtos, peer_sdr_id=0x009E, local_sdr_id=0x1CC0)
        self.assertEqual(len(log_a1), 6)
        self.assertEqual(p_a1[pw.OFF_GET_LOCAL_SDR_ID : pw.OFF_GET_LOCAL_SDR_ID + 4], pw.ORIG_GET_LOCAL_SDR_ID)
        ext_tbl = struct.unpack_from("<52H", p_a1, pw.RTOS_EXT_TBL_OFF)
        self.assertEqual(ext_tbl[50], 0x009E)
        self.assertEqual(ext_tbl[51], 0x009F)

        p_a2, log_a2 = pw.patch_cp_rtos_wa020(rtos, peer_sdr_id=0x009E, local_sdr_id=0xA8C1)
        self.assertEqual(len(log_a2), 7)
        self.assertEqual(p_a2[pw.OFF_GET_LOCAL_SDR_ID : pw.OFF_GET_LOCAL_SDR_ID + 4], struct.pack("<I", 0xE30A48C1))
        self.assertLessEqual(pw.RTOS_LOAD_VA + len(p_a2), pw.RTOS_DATA_VA)

    def test_rtos_patch_fail_closed_on_mismatch(self) -> None:
        bad = bytearray(_make_synthetic_rtos())
        bad[pw.OFF_PEER_FILTER_1_LITE] ^= 0x01
        with self.assertRaises(ValueError):
            pw.patch_cp_rtos_wa020(bytes(bad))

    def test_phys_patch_a2_and_wa520_profile(self) -> None:
        phys = _make_synthetic_phys()
        patched, _ = pw.patch_cp_phys_wa020(
            phys, peer_sdr_id=0x009E, local_sdr_id=0xA8C1, phys_profile="wa520_triband"
        )
        self.assertEqual(struct.unpack_from("<I", patched, 0x00)[0], 0xA8C1)
        self.assertEqual(struct.unpack_from("<I", patched, 0x20)[0], 0x009E)
        for base, body in ((pw.PHYS_TBL_A_OFF, pw.WA520_PHYS_BODY_A), (pw.PHYS_TBL_B_OFF, pw.WA520_PHYS_BODY_B)):
            self.assertEqual(struct.unpack_from("<II", patched, base), (0xA8C1, 0xBC01))
            s1 = base + pw.PHYS_REC_SIZE
            self.assertEqual(struct.unpack_from("<II", patched, s1), (0xA8C1, 0x009E))
            self.assertEqual(patched[s1 + 8 : s1 + pw.PHYS_REC_SIZE], body)

    def test_dji_json_variants(self) -> None:
        doc = {
            "sdrs_agent_service": {
                "configuration": {
                    "multi_type_compatibility": {
                        "multi_type_list": {
                            "support_type": [
                                {"drone_type": 113, "sdr_id": 48641, "drone_name": "za530_lite",
                                 "firmware_fold": "pigeon_za530", "nvram_fold": "nvram_za530_lite",
                                 "firmware_nvram": "pigeon_za530_lite"}
                            ]
                        }
                    }
                }
            }
        }
        variants = pw.build_dji_json_variants(doc)
        ded = variants["dedicated_slot15"]["sdrs_agent_service"]["configuration"]["multi_type_compatibility"]["multi_type_list"]["support_type"]
        self.assertEqual(len(ded), 2)
        self.assertEqual(ded[-1]["drone_type"], 124)
        self.assertEqual(ded[-1]["sdr_id"], 158)
        ali = variants["alias_za530_lite"]["sdrs_agent_service"]["configuration"]["multi_type_compatibility"]["multi_type_list"]["support_type"]
        self.assertEqual(ali[0]["firmware_fold"], "pigeon_wa020")
        self.assertEqual(ali[0]["firmware_nvram"], "pigeon_wa020")


if __name__ == "__main__":
    unittest.main()
