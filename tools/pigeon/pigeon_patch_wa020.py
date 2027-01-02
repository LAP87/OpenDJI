#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline prototype builder for porting `WA020` (DJI Neo 2) to Goggles 2 Pigeon.

Strictly offline: never opens USB, never invokes `brload`/`fastboot`, never
writes to a device, and never embeds vendor binaries or encryption keys.

Builds reproducible `pigeon_wa020` prototype candidates from the user's own
stock Goggles 2 (`ZV900` `01.15.0000`) `pigeon_za530` files:

  - Candidate A1 (`--mode a1`): patches `pigeon_za530/cp.img` (`RTOS` + `PHYS`)
    to accept peer `sdr_id = 0x009e` (`wa020`) when `rta7_nvram_r2.bin[0x16f]=1`
    while keeping local `sdr_id = 0x1cc0` (Goggles 2).  Statically predicted to
    be rejected by stock Neo 2 air-side CP (diagnostic control).
  - Candidate A2 (`--mode a2`): same as A1 plus patches local `sdr_id` from
    `0x1cc0` (G2) to `0xa8c1` (Goggles N3, 2-antenna class `0x2082`) in
    `cp_RTOS` (`get_local_sdr_id`) and `cp_PHYS`, matching stock Neo 2's
    air-side peer allowlist (`wa020` `cp2_rw` `0x1ab6`).
  - Candidate C (`--mode c`): unmodified stock `pigeon_za530/cp.img` paired with
    `rta7_nvram_r2.bin` (`0x16f=1`) and `dji.json` diff (host-selection smoke
    baseline).

Outputs both `--plaintext` (`auth_alg=0, enc_alg=0`, for volatile LK mode-0
bringup without `modem-pub_key`) and optionally re-encrypted TBIE (`cp_tbie.img`,
checksum-valid, unsigned) alongside CRC-verified `rta7_nvram_r2.bin`,
`cp_info.txt`, `dji.json` diffs, and a SHA-256 `manifest.json`.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_repack as pr
import pigeon_unpack as pu

# ---------------------------------------------------------------------------
# Verified STATIC constants for ZV900 01.15.0000 pigeon_za530/cp_RTOS.bin
# (load VA 0x10020000, stock size 0x3a4728 = 3,819,304 B, end VA 0x103c4728)
# ---------------------------------------------------------------------------

RTOS_LOAD_VA = 0x10020000
RTOS_STOCK_SIZE = 0x3A4728
RTOS_DATA_VA = 0x10400000  # Verified from scatter table @ 0x103037f0

# Extended g_sdr_id_tbl[52] placed inside the unused 244 KiB DDR gap
# [0x103c4728..0x10400000) at 16-byte aligned VA 0x103c4730.
RTOS_EXT_TBL_OFF = 0x3A4730
RTOS_EXT_TBL_VA = RTOS_LOAD_VA + RTOS_EXT_TBL_OFF
RTOS_ORIG_TBL_OFF = 0x2D7338
RTOS_ORIG_TBL_VA = RTOS_LOAD_VA + RTOS_ORIG_TBL_OFF
RTOS_ORIG_TBL_COUNT = 35
RTOS_EXT_TBL_COUNT = 52

# Sparrow2 wa020/cp_BLLK 0x6c3e8 entries [35..51] (appended after pigeon_za530 [0..34]).
# Index 50 = 0x009e (WA020 / Neo 2), index 51 = 0x009f (WA530 / Avata 360).
SPARROW2_SDR_ID_TAIL_35_51: tuple[int, ...] = (
    0xAC01, 0xB840, 0xC241, 0x008B, 0xC801, 0xC401, 0xC681, 0xCA01,
    0xCC01, 0xCE81, 0x00BC, 0xA200, 0x012E, 0x012F, 0x00C7, 0x009E,
    0x009F,
)

# Exact file offsets and expected stock ARMv7 words inside pigeon_za530/cp_RTOS.bin
OFF_GET_SDR_ID_TBL_LEN = 0x2028BC    # VA 0x102228bc: mov r0, #35 -> mov r0, #52
ORIG_GET_SDR_ID_TBL_LEN = struct.pack("<I", 0xE3A00023)
PATCH_GET_SDR_ID_TBL_LEN = struct.pack("<I", 0xE3A00034)

OFF_SDR_ID_TBL_PTR = 0x2030D4        # VA 0x102230d4: sole u32 ref to 0x102f7338
ORIG_SDR_ID_TBL_PTR = struct.pack("<I", RTOS_ORIG_TBL_VA)
PATCH_SDR_ID_TBL_PTR = struct.pack("<I", RTOS_EXT_TBL_VA)

OFF_IS_ZA530_LITE = 0x1C2538         # VA 0x101e2538: mvn r2,#0xbe00; add r2,r2,r1; cmp r2,#0
ORIG_IS_ZA530_LITE = struct.pack("<3I", 0xE3E02CBE, 0xE0822001, 0xE3520000)

OFF_PEER_FILTER_1_LITE = 0x18F3B8    # VA 0x101af3b8: movw r1, #0xbe01
ORIG_PEER_FILTER_1_LITE = struct.pack("<I", 0xE30B1E01)

OFF_CN_BAND_SEL_LITE = 0x2185EC      # VA 0x102385ec: movw r0, #0xbe01
ORIG_CN_BAND_SEL_LITE = struct.pack("<I", 0xE30B0E01)

OFF_GET_LOCAL_SDR_ID = 0x1C388C      # VA 0x101e388c: movw r4, #0x1cc0
ORIG_GET_LOCAL_SDR_ID = struct.pack("<I", 0xE3014CC0)

# cp_PHYS.bin layout (load VA 0x0bbd6000, 8,192 B)
PHYS_SIZE = 0x2000
PHYS_MAGIC_START = 0x51555555
PHYS_MAGIC_END = 0x52555555
PHYS_REC_SIZE = 40
PHYS_TBL_A_OFF = 0x0800  # r4 == 1 table
PHYS_TBL_B_OFF = 0x1000  # r4 == 0 table

# Verified tri-band (2.4+5.1+5.8 GHz) capability payloads from stock G2 pigeon_wa520
# cp_PHYS.bin (+0x0808..+0x0827 and +0x1008..+0x1027). Marked HYPOTHESIS for WA020.
WA520_PHYS_BODY_A = bytes.fromhex(
    "018800101014090502d3225e0f0f030fc4030000000000321320000000000000"
)
WA520_PHYS_BODY_B = bytes.fromhex(
    "018800000014090503511144030f0f03c4020000000000321310000000000000"
)

# rta7_nvram_r2.bin constants (2,096 B, 0x20-byte SDRH header, LE CRC-16 at 0x81e)
NVRAM_SIZE = 2096
NVRAM_HDR_LEN = 0x20
NVRAM_FLAG_OFF = 0x16F
NVRAM_CRC_OFF = 0x81E

# Default SDR IDs
SDR_ID_G2 = 0x1CC0
SDR_ID_N3 = 0xA8C1
SDR_ID_G3 = 0x8CC1
SDR_ID_ZA530_PRO = 0xBC01
SDR_ID_ZA530_LITE = 0xBE01
SDR_ID_WA020 = 0x009E


def _sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _md5_bytes(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def encode_arm_movw(rd: int, imm16: int) -> bytes:
    """Encode unconditional ARMv7 `movw Rd, #imm16` (little-endian)."""
    if not (0 <= rd <= 14) or not (0 <= imm16 <= 0xFFFF):
        raise ValueError(f"invalid movw args rd={rd} imm16={imm16:#x}")
    imm4 = (imm16 >> 12) & 0xF
    imm12 = imm16 & 0xFFF
    word = 0xE3000000 | (imm4 << 16) | (rd << 12) | imm12
    return struct.pack("<I", word)


def encode_arm_cmp_imm8(rn: int, imm8: int) -> bytes:
    """Encode unconditional ARMv7 `cmp Rn, #imm8` (little-endian)."""
    if not (0 <= rn <= 14) or not (0 <= imm8 <= 0xFF):
        raise ValueError(f"invalid cmp args rn={rn} imm8={imm8:#x}")
    word = 0xE3500000 | (rn << 16) | imm8
    return struct.pack("<I", word)


def dji_nvram_crc16(payload: bytes) -> int:
    """Compute DJI Pigeon `rta7_nvram_r2.bin` CRC-16 (poly 0x1021, init 0x496c, reflected)."""
    crc = 0x496C
    for byte in payload:
        b = int(f"{byte:08b}"[::-1], 2)
        crc ^= b << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return int(f"{crc:016b}"[::-1], 2)


def patch_rta7_nvram(nvram_blob: bytes, flag_16f: int = 1) -> tuple[bytes, dict[str, Any]]:
    """Set `rta7_nvram_r2.bin` offset `0x16f` and recompute DJI CRC-16 at `0x81e`."""
    if len(nvram_blob) != NVRAM_SIZE:
        raise ValueError(f"rta7_nvram_r2.bin: expected {NVRAM_SIZE} B, got {len(nvram_blob)}")
    if nvram_blob[:4] != b"SDRH":
        raise ValueError("rta7_nvram_r2.bin: missing SDRH header")
    if not (0 <= flag_16f <= 0xFF):
        raise ValueError(f"invalid flag_16f={flag_16f}")

    orig_crc = struct.unpack_from("<H", nvram_blob, NVRAM_CRC_OFF)[0]
    calc_orig_crc = dji_nvram_crc16(nvram_blob[NVRAM_HDR_LEN:NVRAM_CRC_OFF])
    if orig_crc != calc_orig_crc:
        raise ValueError(
            f"rta7_nvram_r2.bin: input CRC mismatch (stored={orig_crc:#06x}, calc={calc_orig_crc:#06x})"
        )

    out = bytearray(nvram_blob)
    old_flag = out[NVRAM_FLAG_OFF]
    out[NVRAM_FLAG_OFF] = flag_16f
    new_crc = dji_nvram_crc16(bytes(out[NVRAM_HDR_LEN:NVRAM_CRC_OFF]))
    struct.pack_into("<H", out, NVRAM_CRC_OFF, new_crc)
    result = bytes(out)
    meta = {
        "flag_offset": hex(NVRAM_FLAG_OFF),
        "old_flag": old_flag,
        "new_flag": flag_16f,
        "old_crc16_le": f"{orig_crc:#06x}",
        "new_crc16_le": f"{new_crc:#06x}",
        "sha256": _sha256_bytes(result),
        "md5": _md5_bytes(result),
    }
    return result, meta


def _check_and_patch(buf: bytearray, off: int, expected: bytes, replacement: bytes, label: str) -> dict[str, Any]:
    actual = bytes(buf[off : off + len(expected)])
    if actual != expected:
        raise ValueError(
            f"cp_RTOS patch {label} @ {off:#x} (VA {RTOS_LOAD_VA + off:#010x}): "
            f"expected {expected.hex()}, got {actual.hex()}"
        )
    buf[off : off + len(replacement)] = replacement
    return {
        "label": label,
        "file_offset": f"{off:#x}",
        "va": f"{RTOS_LOAD_VA + off:#010x}",
        "orig_hex": expected.hex(),
        "new_hex": replacement.hex(),
    }


def patch_cp_rtos_wa020(
    rtos_blob: bytes,
    *,
    peer_sdr_id: int = SDR_ID_WA020,
    local_sdr_id: int = SDR_ID_G2,
) -> tuple[bytes, list[dict[str, Any]]]:
    """Apply minimal fail-closed WA020 patches to `pigeon_za530/cp_RTOS.bin`."""
    if len(rtos_blob) != RTOS_STOCK_SIZE:
        raise ValueError(
            f"cp_RTOS.bin: expected stock pigeon_za530 size {RTOS_STOCK_SIZE} B, got {len(rtos_blob)}"
        )
    if not (0 <= peer_sdr_id <= 0xFF):
        raise ValueError(f"peer_sdr_id must fit ARM cmp imm8 (0..0xff), got {peer_sdr_id:#x}")

    out = bytearray(rtos_blob)
    log: list[dict[str, Any]] = []

    # 1. Verify stock g_sdr_id_tbl[0..34] starts with 0x1cc0 and ends with 0xbc01, 0xbe01.
    orig_tbl = list(struct.unpack_from(f"<{RTOS_ORIG_TBL_COUNT}H", out, RTOS_ORIG_TBL_OFF))
    if orig_tbl[0] != SDR_ID_G2 or orig_tbl[33] != SDR_ID_ZA530_PRO or orig_tbl[34] != SDR_ID_ZA530_LITE:
        raise ValueError(
            f"cp_RTOS g_sdr_id_tbl sanity check failed: [0]={orig_tbl[0]:#x} "
            f"[33]={orig_tbl[33]:#x} [34]={orig_tbl[34]:#x}"
        )

    # Append 52-entry g_sdr_id_tbl in unused DDR gap [0x103c4728..0x10400000).
    ext_tbl = orig_tbl + list(SPARROW2_SDR_ID_TAIL_35_51)
    if len(ext_tbl) != RTOS_EXT_TBL_COUNT:
        raise RuntimeError("internal table length mismatch")
    if peer_sdr_id not in ext_tbl:
        ext_tbl[50] = peer_sdr_id

    pad_before = RTOS_EXT_TBL_OFF - len(out)
    out.extend(b"\x00" * pad_before)
    ext_bytes = struct.pack(f"<{RTOS_EXT_TBL_COUNT}H", *ext_tbl)
    out.extend(ext_bytes)
    # Pad total RTOS length to 16 bytes cleanly (stays well below 0x10400000).
    rem = len(out) & 0xF
    if rem:
        out.extend(b"\x00" * (16 - rem))
    if RTOS_LOAD_VA + len(out) > RTOS_DATA_VA:
        raise RuntimeError("extended cp_RTOS would overlap .data at 0x10400000")

    log.append(
        {
            "label": "append_g_sdr_id_tbl_52",
            "file_offset": f"{RTOS_EXT_TBL_OFF:#x}",
            "va": f"{RTOS_EXT_TBL_VA:#010x}",
            "entries": RTOS_EXT_TBL_COUNT,
            "new_rtos_size": len(out),
            "peer_index": ext_tbl.index(peer_sdr_id),
        }
    )

    # 2. Update get_sdr_id_tbl_len (35 -> 52) and literal pointer to g_sdr_id_tbl.
    log.append(
        _check_and_patch(
            out, OFF_GET_SDR_ID_TBL_LEN, ORIG_GET_SDR_ID_TBL_LEN, PATCH_GET_SDR_ID_TBL_LEN,
            "get_sdr_id_tbl_len_35_to_52",
        )
    )
    log.append(
        _check_and_patch(
            out, OFF_SDR_ID_TBL_PTR, ORIG_SDR_ID_TBL_PTR, PATCH_SDR_ID_TBL_PTR,
            "g_sdr_id_tbl_ptr_reloc",
        )
    )

    # 3. Patch is_za530_lite (0x101e2538): match peer_sdr_id (maps to internal type 140).
    arm_nop = struct.pack("<I", 0xE320F000)
    is_lite_patch = encode_arm_cmp_imm8(1, peer_sdr_id) + arm_nop + arm_nop
    log.append(
        _check_and_patch(
            out, OFF_IS_ZA530_LITE, ORIG_IS_ZA530_LITE, is_lite_patch,
            "is_za530_lite_match_wa020",
        )
    )

    # 4. Patch Peer Filter #1 (nvram_14f == 1 branch at 0x101af3b8).
    log.append(
        _check_and_patch(
            out, OFF_PEER_FILTER_1_LITE, ORIG_PEER_FILTER_1_LITE,
            encode_arm_movw(1, peer_sdr_id),
            "peer_filter_1_lite_wa020",
        )
    )

    # 5. Patch CN country-code table selector (0x102385ec).
    log.append(
        _check_and_patch(
            out, OFF_CN_BAND_SEL_LITE, ORIG_CN_BAND_SEL_LITE,
            encode_arm_movw(0, peer_sdr_id),
            "cn_band_sel_lite_wa020",
        )
    )

    # 6. Optional local SDR ID patch (Candidate A2: 0x1cc0 -> 0xa8c1 Goggles N3).
    if local_sdr_id != SDR_ID_G2:
        log.append(
            _check_and_patch(
                out, OFF_GET_LOCAL_SDR_ID, ORIG_GET_LOCAL_SDR_ID,
                encode_arm_movw(4, local_sdr_id),
                f"get_local_sdr_id_{local_sdr_id:#06x}",
            )
        )

    return bytes(out), log


def patch_cp_phys_wa020(
    phys_blob: bytes,
    *,
    peer_sdr_id: int = SDR_ID_WA020,
    local_sdr_id: int = SDR_ID_G2,
    phys_profile: str = "za530_lite",
) -> tuple[bytes, list[dict[str, Any]]]:
    """Patch `pigeon_za530/cp_PHYS.bin` slot 1 (`0xbe01` -> `peer_sdr_id`) & optional `local_id`."""
    if len(phys_blob) != PHYS_SIZE:
        raise ValueError(f"cp_PHYS.bin: expected {PHYS_SIZE} B, got {len(phys_blob)}")
    if phys_profile not in ("za530_lite", "wa520_triband"):
        raise ValueError(f"unsupported phys_profile {phys_profile!r}")

    orig_local, = struct.unpack_from("<I", phys_blob, 0x00)
    magic_start, peer_count, peer0, peer1, magic_end = struct.unpack_from("<5I", phys_blob, 0x14)
    if (
        orig_local != SDR_ID_G2
        or magic_start != PHYS_MAGIC_START
        or peer_count != 2
        or peer0 != SDR_ID_ZA530_PRO
        or peer1 != SDR_ID_ZA530_LITE
        or magic_end != PHYS_MAGIC_END
    ):
        raise ValueError(
            f"cp_PHYS.bin header mismatch: local={orig_local:#x} magic={magic_start:#x}/{magic_end:#x} "
            f"count={peer_count} peers=[{peer0:#x}, {peer1:#x}]"
        )

    out = bytearray(phys_blob)
    log: list[dict[str, Any]] = []

    # Update header local_id (if A2) and peer_ids[1] (0xbe01 -> peer_sdr_id).
    if local_sdr_id != orig_local:
        struct.pack_into("<I", out, 0x00, local_sdr_id)
        log.append({"field": "hdr.local_id", "offset": "0x0", "old": hex(orig_local), "new": hex(local_sdr_id)})
    struct.pack_into("<I", out, 0x20, peer_sdr_id)
    log.append({"field": "hdr.peer_ids[1]", "offset": "0x20", "old": hex(peer1), "new": hex(peer_sdr_id)})

    # Update both 40-byte capability tables (+0x0800 and +0x1000).
    for tbl_name, tbl_base, wa520_body in (
        ("tbl_a_0800", PHYS_TBL_A_OFF, WA520_PHYS_BODY_A),
        ("tbl_b_1000", PHYS_TBL_B_OFF, WA520_PHYS_BODY_B),
    ):
        # Slot 0 (0xbc01): only update local_id if changed.
        s0_local, s0_peer = struct.unpack_from("<II", out, tbl_base)
        if s0_local != SDR_ID_G2 or s0_peer != SDR_ID_ZA530_PRO:
            raise ValueError(f"cp_PHYS {tbl_name} slot 0 mismatch: ({s0_local:#x}, {s0_peer:#x})")
        if local_sdr_id != s0_local:
            struct.pack_into("<I", out, tbl_base, local_sdr_id)
            log.append({"field": f"{tbl_name}[0].local_id", "offset": hex(tbl_base), "old": hex(s0_local), "new": hex(local_sdr_id)})

        # Slot 1 (0xbe01 -> peer_sdr_id).
        s1_off = tbl_base + PHYS_REC_SIZE
        s1_local, s1_peer = struct.unpack_from("<II", out, s1_off)
        if s1_local != SDR_ID_G2 or s1_peer != SDR_ID_ZA530_LITE:
            raise ValueError(f"cp_PHYS {tbl_name} slot 1 mismatch: ({s1_local:#x}, {s1_peer:#x})")
        if local_sdr_id != s1_local:
            struct.pack_into("<I", out, s1_off, local_sdr_id)
            log.append({"field": f"{tbl_name}[1].local_id", "offset": hex(s1_off), "old": hex(s1_local), "new": hex(local_sdr_id)})
        struct.pack_into("<I", out, s1_off + 4, peer_sdr_id)
        log.append({"field": f"{tbl_name}[1].peer_id", "offset": hex(s1_off + 4), "old": hex(s1_peer), "new": hex(peer_sdr_id)})

        if phys_profile == "wa520_triband":
            old_body = bytes(out[s1_off + 8 : s1_off + PHYS_REC_SIZE])
            out[s1_off + 8 : s1_off + PHYS_REC_SIZE] = wa520_body
            log.append({
                "field": f"{tbl_name}[1].cap_body_32B",
                "offset": hex(s1_off + 8),
                "profile": "wa520_triband (HYPOTHESIS)",
                "old_hex": old_body.hex(),
                "new_hex": wa520_body.hex(),
            })

    return bytes(out), log


def build_dji_json_variants(stock_dji_json: dict[str, Any]) -> dict[str, dict[str, Any]]:
    """Produce two reversible `dji.json` patch proposals (dedicated 15th slot & za530_lite alias)."""
    import copy

    def _get_list(doc: dict[str, Any]) -> list[dict[str, Any]]:
        return (
            doc["sdrs_agent_service"]["configuration"]["multi_type_compatibility"]
            ["multi_type_list"]["support_type"]
        )

    # Variant 1: dedicated 15th entry (drone_type=124, sdr_id=158)
    v_ded = copy.deepcopy(stock_dji_json)
    lst_ded = _get_list(v_ded)
    if len(lst_ded) >= 16:
        raise ValueError(f"dji.json support_type already at max capacity ({len(lst_ded)} >= 16)")
    lst_ded.append({
        "drone_type": 124,
        "sdr_id": SDR_ID_WA020,
        "drone_name": "wa020",
        "firmware_fold": "pigeon_wa020",
        "nvram_fold": "nvram_wa020",
    })

    # Variant 2: zero-UI-hook alias on za530_lite (drone_type=113)
    v_alias = copy.deepcopy(stock_dji_json)
    lst_alias = _get_list(v_alias)
    matched = False
    for entry in lst_alias:
        if entry.get("drone_type") == 113 and entry.get("drone_name") == "za530_lite":
            entry["firmware_fold"] = "pigeon_wa020"
            entry["nvram_fold"] = "nvram_wa020"
            entry["firmware_nvram"] = "pigeon_wa020"
            matched = True
            break
    if not matched:
        raise ValueError("dji.json missing expected za530_lite (drone_type=113) entry")

    return {
        "dedicated_slot15": v_ded,
        "alias_za530_lite": v_alias,
    }


def _verify_plaintext_container(path: Path) -> dict[str, Any]:
    """Verify IM*H v2 plaintext container header checksums and SHA-256 payload digest."""
    c = pu.parse_container(path)
    blob = c.data
    enc_payload = c.payload
    digest = hashlib.sha256(enc_payload).digest()
    if digest != c.payload_digest:
        raise ValueError("plaintext container payload_digest mismatch")
    hdr_sum_len = pu.HEADER_SIZE + pu.CHUNK_HEADER_SIZE * len(c.chunks)
    hdr_zero = bytearray(blob[:hdr_sum_len])
    struct.pack_into("<I", hdr_zero, 108, 0)
    sum_all = (pr._fast_sum32(bytes(hdr_zero)) + pr._fast_sum32(enc_payload)) & 0xFFFFFFFF
    expected_encr_cksum = (-sum_all) & 0xFFFFFFFF
    if expected_encr_cksum != c.encr_cksum:
        raise ValueError(f"plaintext encr_cksum mismatch: {c.encr_cksum:#x} != {expected_encr_cksum:#x}")
    calc_plain_cksum = 0
    for ch in c.chunks:
        if ch.size:
            calc_plain_cksum = (calc_plain_cksum + pr._fast_sum32(enc_payload[ch.offset : ch.offset + ch.size])) & 0xFFFFFFFF
    if calc_plain_cksum != c.plain_cksum:
        raise ValueError(f"plaintext plain_cksum mismatch: {c.plain_cksum:#x} != {calc_plain_cksum:#x}")
    return {
        "size": len(blob),
        "auth_alg": c.auth_alg,
        "plain_cksum": f"{c.plain_cksum:#010x}",
        "encr_cksum": f"{c.encr_cksum:#010x}",
        "payload_digest": c.payload_digest.hex(),
        "sha256": _sha256_bytes(blob),
        "md5": _md5_bytes(blob),
        "plaintext_checksums_verified": True,
    }


def _build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--za530-dir", required=True, help="stock G2 01.15 pigeon_za530 directory (contains cp.img, rta7_nvram_r2.bin)")
    p.add_argument("--out-dir", required=True, help="output directory for offline candidate package and manifest")
    p.add_argument("--mode", choices=("a1", "a2", "c"), default="a2", help="candidate variant: a1 (local 0x1cc0), a2 (local 0xa8c1 N3 spoof), c (stock cp.img)")
    p.add_argument("--phys-profile", choices=("za530_lite", "wa520_triband"), default="za530_lite", help="cp_PHYS slot-1 capability body profile")
    p.add_argument("--local-sdr-id", type=lambda x: int(x, 0), help="override local sdr_id (default 0x1cc0 for a1, 0xa8c1 for a2)")
    p.add_argument("--emit-tbie", action="store_true", help="also emit re-encrypted unsigned TBIE cp_tbie.img (verified via pigeon_unpack)")
    p.add_argument("--dji-json", help="optional stock G2 /system/etc/dji.json to generate unified diffs")
    p.add_argument("--key-hex", help="16-byte TBIE key as 32 hex chars")
    p.add_argument("--key-file", help="file containing 16-byte TBIE key")
    p.add_argument("--ogs-path", help="path to o-gs/dji-firmware-tools checkout")
    p.add_argument("--key-name", default="TBIE-2020-02", help="TBIE key name in o-gs table")
    return p


def main(argv: list[str] | None = None) -> int:
    args = _build_parser().parse_args(argv)
    za_dir = Path(args.za530_dir)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    cp_in = za_dir / "cp.img"
    nv_in = za_dir / "rta7_nvram_r2.bin"
    if not cp_in.is_file() or not nv_in.is_file():
        raise SystemExit(f"expected cp.img and rta7_nvram_r2.bin inside {za_dir}")

    key = pu._load_key(args)
    container = pu.parse_container(cp_in)
    plain_chunks = pu.decrypt_container(container, key, verify=True)

    local_id = args.local_sdr_id
    if local_id is None:
        local_id = SDR_ID_N3 if args.mode == "a2" else SDR_ID_G2

    manifest: dict[str, Any] = {
        "mode": args.mode,
        "phys_profile": args.phys_profile,
        "peer_sdr_id": f"{SDR_ID_WA020:#06x}",
        "local_sdr_id": f"{local_id:#06x}",
        "stock_inputs": {
            "cp.img": {"path": str(cp_in), "size": cp_in.stat().st_size, "sha256": _sha256_bytes(cp_in.read_bytes())},
            "rta7_nvram_r2.bin": {"path": str(nv_in), "size": nv_in.stat().st_size, "sha256": _sha256_bytes(nv_in.read_bytes())},
        },
        "patches": {},
        "outputs": {},
        "signature_gate_note": (
            "Modified cp.img lacks DJI PRAK RSA-2048 signature. Use cp_plain.img via "
            "volatile LK mode-0 bringup (omitting modem-pub_key) or verified dji.json bootctrl overlay."
        ),
    }

    # 1. NVRAM (flag 0x16f = 1 so cp_RTOS selects slot 1 = WA020)
    nv_patched, nv_meta = patch_rta7_nvram(nv_in.read_bytes(), flag_16f=1)
    nv_out = out_dir / "rta7_nvram_r2.bin"
    nv_out.write_bytes(nv_patched)
    manifest["patches"]["rta7_nvram_r2.bin"] = nv_meta
    manifest["outputs"]["rta7_nvram_r2.bin"] = {
        "size": len(nv_patched), "sha256": nv_meta["sha256"], "md5": nv_meta["md5"],
    }

    # 2. cp.img candidate
    overrides: dict[str, bytes] = {}
    if args.mode in ("a1", "a2"):
        rtos_patched, rtos_log = patch_cp_rtos_wa020(
            plain_chunks["RTOS"], peer_sdr_id=SDR_ID_WA020, local_sdr_id=local_id
        )
        phys_patched, phys_log = patch_cp_phys_wa020(
            plain_chunks["PHYS"],
            peer_sdr_id=SDR_ID_WA020,
            local_sdr_id=local_id,
            phys_profile=args.phys_profile,
        )
        overrides["RTOS"] = rtos_patched
        overrides["PHYS"] = phys_patched
        manifest["patches"]["cp_RTOS"] = rtos_log
        manifest["patches"]["cp_PHYS"] = phys_log

        # Write plaintext mode-0 container (for LK volatile bringup)
        cp_plain_bytes = pr.repack_container(
            container, key, chunk_overrides=overrides, zero_signature=True, plaintext=True
        )
        cp_plain_out = out_dir / "cp_plain.img"
        cp_plain_out.write_bytes(cp_plain_bytes)
        plain_meta = _verify_plaintext_container(cp_plain_out)
        manifest["outputs"]["cp_plain.img"] = plain_meta

        if args.emit_tbie:
            cp_tbie_bytes = pr.repack_container(
                container, key, chunk_overrides=overrides, zero_signature=True, plaintext=False
            )
            cp_tbie_out = out_dir / "cp_tbie.img"
            cp_tbie_out.write_bytes(cp_tbie_bytes)
            # Round-trip decrypt & verify via pigeon_unpack
            check_c = pu.parse_container(cp_tbie_out)
            dec_check = pu.decrypt_container(check_c, key, verify=True)
            if dec_check["RTOS"] != rtos_patched or dec_check["PHYS"] != phys_patched:
                raise RuntimeError("TBIE round-trip verification failed")
            manifest["outputs"]["cp_tbie.img"] = {
                "size": len(cp_tbie_bytes),
                "plain_cksum": f"{check_c.plain_cksum:#010x}",
                "encr_cksum": f"{check_c.encr_cksum:#010x}",
                "payload_digest": check_c.payload_digest.hex(),
                "sha256": _sha256_bytes(cp_tbie_bytes),
                "md5": _md5_bytes(cp_tbie_bytes),
                "roundtrip_decrypt_verified": True,
            }
    else:
        # Mode C: stock unmodified cp.img (still copy + hash for package completeness)
        stock_cp_bytes = cp_in.read_bytes()
        cp_out = out_dir / "cp.img"
        cp_out.write_bytes(stock_cp_bytes)
        manifest["outputs"]["cp.img"] = {
            "size": len(stock_cp_bytes),
            "sha256": _sha256_bytes(stock_cp_bytes),
            "md5": _md5_bytes(stock_cp_bytes),
            "unmodified_stock": True,
        }

    # 3. cp_info.txt (informational provenance)
    primary_cp = "cp.img" if args.mode == "c" else "cp_plain.img"
    cp_sha = manifest["outputs"][primary_cp]["sha256"][:16]
    cp_info_text = (
        f"bin infor:opendji/offline_prototype/zv900/pigeon_wa020/"
        f"mode_{args.mode}_phys_{args.phys_profile}_local_{local_id:04x}_sha256_{cp_sha}\n"
    )
    cp_info_out = out_dir / "cp_info.txt"
    cp_info_out.write_text(cp_info_text, encoding="utf-8")
    manifest["outputs"]["cp_info.txt"] = {
        "size": len(cp_info_text.encode("utf-8")),
        "sha256": _sha256_bytes(cp_info_text.encode("utf-8")),
    }

    # 4. Optional dji.json variants + unified diffs
    if args.dji_json:
        import difflib
        dj_path = Path(args.dji_json)
        orig_text = dj_path.read_text(encoding="utf-8")
        stock_doc = json.loads(orig_text)
        variants = build_dji_json_variants(stock_doc)
        norm_orig = json.dumps(stock_doc, indent=2) + "\n"
        manifest["dji_json_diffs"] = {}
        for vname, vdoc in variants.items():
            norm_new = json.dumps(vdoc, indent=2) + "\n"
            diff_text = "".join(
                difflib.unified_diff(
                    norm_orig.splitlines(keepends=True),
                    norm_new.splitlines(keepends=True),
                    fromfile="stock/system/etc/dji.json",
                    tofile=f"pigeon_wa020_{vname}/system/etc/dji.json",
                    n=3,
                )
            )
            diff_path = out_dir / f"dji_json_{vname}.diff"
            diff_path.write_text(diff_text, encoding="utf-8")
            manifest["dji_json_diffs"][vname] = {
                "diff_file": diff_path.name,
                "sha256": _sha256_bytes(diff_text.encode("utf-8")),
            }

    manifest_path = out_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote candidate mode={args.mode} phys={args.phys_profile} local={local_id:#06x} -> {out_dir}")
    print(f"  manifest: {manifest_path}")
    for k, v in manifest["outputs"].items():
        print(f"  {k:20s} {v['size']:10d} B  sha256={v['sha256'][:16]}...")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
