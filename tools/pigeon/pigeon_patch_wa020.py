#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Offline Goggles 2 Pigeon -> WA020 (Neo 2) candidate builder (W3).

Builds the bounded offline candidates described in
``findings/sdr/pigeon-wa020-w3-candidate.md`` from the stock Goggles 2
``01.15.0000`` Pigeon files:

* ``a2``: patched ``pigeon_za530/cp.img`` chunks (``RTOS`` + ``PHYS``) that
  add the WA020 ``sdr_id 0x009e`` mapping/peer path and present the WA020
  allowed peer identity ``0xa8c1`` (N3).  Output as an unencrypted/unsigned
  ``IM*H`` v2 container for volatile LK mode-0 bring-up only, plus an
  encrypted/unsigned inspection copy.
* ``a1``: diagnostic control (``a2`` without the local identity change);
  statically expected to be rejected by the WA020 CP2 allowlist.
* ``c``: unmodified signed stock ``pigeon_za530/cp.img`` selection/UI test.

The tool is strictly offline: it never opens USB/ADB, never writes to a
device, and never embeds a vendor key.  It refuses unexpected stock bytes and
hashes so it cannot silently patch another firmware build.

Usage::

    python3 tools/pigeon/pigeon_patch_wa020.py \
      --vendor-dir <slot2>/vendor/modem_firmware \
      --out-dir /tmp/opencode/wa020-analysis/w3 \
      --ogs-path /path/to/dji-firmware-tools --key-name TBIE-2020-02 \
      --candidate all --dji-json <slot2>/system/etc/dji.json
"""

from __future__ import annotations

import argparse
import difflib
import hashlib
import json
import struct
import sys
from pathlib import Path
from typing import Any

# Allow running both as `python3 tools/pigeon/pigeon_patch_wa020.py` and as a module.
_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_repack as pr  # noqa: E402
import pigeon_unpack as pu  # noqa: E402

SCHEMA = "pigeon-wa020-w3-candidate-v1"
CANDIDATES = ("a1", "a2", "c")

# --- Stock G2 01.15.0000 (slot2) identifiers --------------------------------
STOCK_CP_SHA256 = "d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b"
STOCK_CP_SIZE = 6_318_496
STOCK_CP_PLAIN_CKSUM = 0xB3A5D529
STOCK_CP_ENCR_CKSUM = 0xF79912DA
STOCK_CP_PAYLOAD_DIGEST = (
    "ef9fe36ae5a028a50b4d65a3fa977ef8ecdd64f57301086ff98cd4fffb91d26f"
)
STOCK_DJI_JSON_SHA256 = (
    "ef9344d69b425727ef95817f23b784e8b5ee7e6000189dabd4cea446c1391c31"
)
STOCK_PRO_NVRAM_SHA256 = (
    "8126b8224a28aa1d38872016e731c8232c68b02a0df294d3afddd28a87a5ed7c"
)
STOCK_LITE_NVRAM_SHA256 = (
    "0933de823222f771ee12fd2a6219f09962381ea7066fb9eaf145f9ef708162ec"
)
STOCK_RTOS_SIZE = 0x3A4728
STOCK_PHYS_SIZE = 0x2000
STOCK_NVRAM_SIZE = 0x830
RTOS_LOAD_VA = 0x10020000
PHYS_LOAD_VA = 0x0BBD6000

STOCK_CHUNK_SHA256 = {
    "RTOS": "d0af8ce845ad9761ef5654957532026e471b66a5c4905f5c3ddbd1c1c1daf51b",
    "M0IM": "fae19f3ccedec42abec16c1e070851d5b68c2c62eddf95659993fed4c06d929b",
    "X164": "cc95d2969dffae0912ee1b23213463e69e1c86a953ce3be173092ee22ce603e7",
    "X450": "c3fc524e1e3dd39e563d4ec9f1d3c8c69dff62c040f578a0ad9a0d9d5b70ee2d",
    "X451": "96f6606093998a66bdd849d687a2c143a888feffadf4a80a89c6a85a4219519c",
    "SHRI": "abfe06630d8b61835cffc1653eb051f11b21cbd0e4b010a284a914f822716abc",
    "PHYS": "3f918e2c7deb57d628e5536c5ada0d37b7c19e86b7e8f1414b5602b34f0923c1",
    "RFNV": "bc75b12498a3c85f57eba9c1bd7d676a151055411d94659ae87abf559c6d2b14",
}

# --- WA020 / Pigeon identity and sdr_id table -------------------------------
WA020_SDR_ID = 0x009E          # dji.json wa020 sdr_id / Neo 2 target
WA020_LOCAL_PEER_ID = 0xA8C1   # N3 identity allowed by WA020 CP2 allowlist
SDR_ID_TABLE_OFF = 0x2D7338    # VA 0x102f7338 (35 x u16)
SDR_ID_TABLE_VA = RTOS_LOAD_VA + SDR_ID_TABLE_OFF
SDR_ID_TABLE_STOCK_LEN = 35
SDR_ID_TABLE_LEN = 52
SDR_ID_TABLE_NEW_OFF = 0x3A4730  # VA 0x103c4730, 16-byte aligned after stock RTOS
SDR_ID_TABLE_NEW_VA = RTOS_LOAD_VA + SDR_ID_TABLE_NEW_OFF
NEW_RTOS_SIZE = 0x3A47A0       # 32-byte-aligned extended chunk end

# Stock 35-entry Pigeon za530 table (verified byte-for-byte against stock RTOS).
STOCK_SDR_ID_TABLE = (
    0x1CC0, 0x8001, 0x8281, 0x8481, 0x8601, 0x8801, 0x8A00, 0x8CC1, 0x8E01,
    0x9001, 0x9201, 0x9481, 0x9681, 0x9801, 0x9880, 0x9A01, 0x9C01, 0x9E81,
    0xA201, 0xA241, 0xA400, 0xA440, 0xAC01, 0xAE01, 0xB081, 0xA601, 0xA8C1,
    0xAA01, 0xB200, 0xB240, 0xB401, 0xB601, 0xBA81, 0xBC01, 0xBE01,
)
# Entries 35..51 imported from the Sparrow2 WA020 52-entry table (G3 1600
# wa020 cp_BLLK file offset 0x6c3e8), placing 0x009e at index 50 and 0x009f at
# 51 so the Pigeon sdr_id index message field matches the Sparrow2 layout.
SDR_ID_TABLE_EXTENSION = (
    0xAC01, 0xB840, 0xC241, 0x008B, 0xC801, 0xC401, 0xC681, 0xCA01, 0xCC01,
    0xCE81, 0x00BC, 0xA200, 0x012E, 0x012F, 0x00C7, 0x009E, 0x009F,
)

# --- RTOS patch sites (file offsets within cp_RTOS.bin, VA = +0x10020000) ---
RTOS_LEN_GETTER = (
    0x2028BC, 0x102228BC,
    bytes.fromhex("2300a0e3"),          # mov r0, #35
    bytes.fromhex("3400a0e3"),          # mov r0, #52
)
RTOS_TABLE_PTR = (
    0x2030D4, 0x102230D4,
    struct.pack("<I", SDR_ID_TABLE_VA),
    struct.pack("<I", SDR_ID_TABLE_NEW_VA),
)
# is_za530_lite (0x101e2534..0x101e2560): accept 0xbe01 OR 0x009e, preserving
# both original IDs and the existing return/branch structure.  The final
# `bx lr` at 0x101e2560 is left untouched.
RTOS_IS_ZA530_LITE = (
    0x1C2538, 0x101E2538,
    bytes.fromhex(
        "be2ce0e3" "012082e0" "000052e3" "0100001a" "0100a0e3"
        "020000ea" "00f020e3" "0000a0e3" "00f020e3" "00f020e3"
    ),
    bytes.fromhex(
        "012e0be3" "020051e1" "0200000a" "9e2000e3" "020051e1"
        "0200001a" "0100a0e3" "1eff2fe1" "0000a0e1" "0000a0e3"
    ),
)
RTOS_PEER_FILTER1 = (
    0x18F3B8, 0x101AF3B8,
    bytes.fromhex("011e0be3"),          # movw r1, #0xbe01 (flag=1 lite branch)
    None,                               # filled by movw helper below
)
RTOS_CN_BAND_SEL = (
    0x2185EC, 0x102385EC,
    bytes.fromhex("010e0be3"),          # movw r0, #0xbe01
    None,
)
RTOS_GET_LOCAL_SDR_ID = (
    0x1C388C, 0x101E388C,
    bytes.fromhex("c04c01e3"),          # movw r4, #0x1cc0
    None,
)

# --- PHYS patch sites (u16 LE fields) ---------------------------------------
PHYS_LOCAL_ID_OFFSETS = (0x0000, 0x0800, 0x0828, 0x1000, 0x1028)
PHYS_PEER_ID_OFFSETS = (0x0020, 0x082C, 0x102C)
PHYS_STOCK_LOCAL_ID = 0x1CC0
PHYS_STOCK_SECOND_PEER_ID = 0xBE01

# --- dji.json exact G2 01.15 support_type lines -----------------------------
_G2_ZA530_LITE_LINE = (
    '                        {"drone_type":  113, "sdr_id": 48641, '
    '"drone_name": "za530_lite","firmware_fold": "pigeon_za530",      '
    '"nvram_fold": "nvram_za530_lite", "firmware_nvram": "pigeon_za530_lite"}'
)
_DJI_ALIAS_LINE = (
    '                        {"drone_type":  113, "sdr_id": 48641, '
    '"drone_name": "za530_lite","firmware_fold": "pigeon_wa020",      '
    '"nvram_fold": "nvram_wa020", "firmware_nvram": "pigeon_wa020"}'
)
_DJI_DEDICATED_LINE = (
    '                        {"drone_type": 124, "sdr_id":   158, '
    '"drone_name": "wa020",    "firmware_fold": "pigeon_wa020",    '
    '"nvram_fold": "nvram_wa020", "firmware_nvram": "pigeon_wa020"}'
)


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _md5(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def _movw_bytes(rd: int, imm16: int) -> bytes:
    if not (0 <= rd <= 15) or not (0 <= imm16 <= 0xFFFF):
        raise ValueError(f"invalid movw operands rd={rd} imm16={imm16:#x}")
    word = 0xE3000000 | (((imm16 >> 12) & 0xF) << 16) | (rd << 12) | (imm16 & 0xFFF)
    return struct.pack("<I", word)


def _replace_exact(buf: bytearray, off: int, old: bytes, new: bytes, label: str) -> None:
    if len(old) != len(new):
        raise ValueError(f"{label}: replacement length mismatch")
    actual = bytes(buf[off:off + len(old)])
    if actual != old:
        raise ValueError(
            f"{label}: unexpected stock bytes at {off:#x} ({actual.hex()} != {old.hex()})"
        )
    buf[off:off + len(new)] = new


def _expect_u16(data: bytes, off: int, value: int, label: str) -> None:
    actual = struct.unpack_from("<H", data, off)[0]
    if actual != value:
        raise ValueError(f"{label}: expected {value:#06x} at {off:#x}, got {actual:#06x}")


def patch_rtos(rtos: bytes, *, local_peer_id: int | None = WA020_LOCAL_PEER_ID) -> bytes:
    """Apply the WA020 Candidate A2 RTOS patches (or A1 when local_peer_id=None)."""
    if len(rtos) != STOCK_RTOS_SIZE:
        raise ValueError(f"stock RTOS size is {len(rtos)}, expected {STOCK_RTOS_SIZE}")
    stock_table = struct.unpack_from("<35H", rtos, SDR_ID_TABLE_OFF)
    if stock_table != STOCK_SDR_ID_TABLE:
        raise ValueError("input RTOS sdr_id table does not match stock pigeon_za530 table")

    buf = bytearray(rtos)
    _replace_exact(buf, RTOS_LEN_GETTER[0], RTOS_LEN_GETTER[2], RTOS_LEN_GETTER[3],
                   "get_sdr_id_tbl_len")
    _replace_exact(buf, RTOS_TABLE_PTR[0], RTOS_TABLE_PTR[2], RTOS_TABLE_PTR[3],
                   "g_sdr_id_tbl pointer")
    _replace_exact(buf, RTOS_IS_ZA530_LITE[0], RTOS_IS_ZA530_LITE[2],
                   RTOS_IS_ZA530_LITE[3], "is_za530_lite")
    _replace_exact(buf, RTOS_PEER_FILTER1[0], RTOS_PEER_FILTER1[2],
                   _movw_bytes(1, WA020_SDR_ID), "peer_filter1")
    _replace_exact(buf, RTOS_CN_BAND_SEL[0], RTOS_CN_BAND_SEL[2],
                   _movw_bytes(0, WA020_SDR_ID), "cn_band_sel")
    if local_peer_id is not None:
        _replace_exact(buf, RTOS_GET_LOCAL_SDR_ID[0], RTOS_GET_LOCAL_SDR_ID[2],
                       _movw_bytes(4, local_peer_id), "get_local_sdr_id")

    table_entries = STOCK_SDR_ID_TABLE + SDR_ID_TABLE_EXTENSION
    if len(table_entries) != SDR_ID_TABLE_LEN:
        raise ValueError("extended sdr_id table length mismatch")
    if table_entries.index(WA020_SDR_ID) != 50:
        raise ValueError("WA020 sdr_id must be at table index 50")
    buf.extend(b"\x00" * 8)  # align relocated table to 16 bytes
    buf.extend(struct.pack("<52H", *table_entries))
    buf.extend(b"\x00" * 8)  # align extended chunk end to 32 bytes
    if len(buf) != NEW_RTOS_SIZE:
        raise ValueError(f"patched RTOS size {len(buf)} != {NEW_RTOS_SIZE}")
    return bytes(buf)


def patch_phys(phys: bytes, *, local_peer_id: int | None = WA020_LOCAL_PEER_ID) -> bytes:
    """Patch Pigeon cp_PHYS identity/peer table fields for WA020."""
    if len(phys) != STOCK_PHYS_SIZE:
        raise ValueError(f"stock PHYS size is {len(phys)}, expected {STOCK_PHYS_SIZE}")
    _expect_u16(phys, 0x0000, PHYS_STOCK_LOCAL_ID, "PHYS header local_id")
    _expect_u16(phys, 0x0020, PHYS_STOCK_SECOND_PEER_ID, "PHYS header peer[1]")
    if struct.unpack_from("<I", phys, 0x18)[0] != 2:
        raise ValueError("PHYS header peer count is not 2")
    if struct.unpack_from("<I", phys, 0x24)[0] != 0x52555555:
        raise ValueError("PHYS header end magic mismatch")
    for off in PHYS_LOCAL_ID_OFFSETS:
        _expect_u16(phys, off, PHYS_STOCK_LOCAL_ID, f"PHYS local_id @{off:#x}")
    for off in PHYS_PEER_ID_OFFSETS:
        _expect_u16(phys, off, PHYS_STOCK_SECOND_PEER_ID, f"PHYS peer_id @{off:#x}")

    buf = bytearray(phys)
    if local_peer_id is not None:
        for off in PHYS_LOCAL_ID_OFFSETS:
            struct.pack_into("<H", buf, off, local_peer_id)
    for off in PHYS_PEER_ID_OFFSETS:
        struct.pack_into("<H", buf, off, WA020_SDR_ID)
    return bytes(buf)


def duss_crc16(data: bytes, seed: int = 0x3692) -> int:
    """DJI DUSS CRC-16: reflected polynomial 0x8408, default seed 0x3692."""
    crc = seed
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0x8408 if (crc & 1) else (crc >> 1)
    return crc & 0xFFFF


def patch_nvram_lite(nvram: bytes) -> bytes:
    """Set Pigeon NVRAM rta7 flag 0x16f=1 and recompute the CRC-16 at 0x81e."""
    if len(nvram) != STOCK_NVRAM_SIZE:
        raise ValueError(f"NVRAM size is {len(nvram)}, expected {STOCK_NVRAM_SIZE}")
    buf = bytearray(nvram)
    buf[0x16F] = 1
    crc = duss_crc16(bytes(buf[0x20:0x81E]))
    struct.pack_into("<H", buf, 0x81E, crc)
    return bytes(buf)


def verify_nvram_lite(nvram: bytes) -> bool:
    if len(nvram) != STOCK_NVRAM_SIZE or nvram[0x16F] != 1:
        return False
    stored = struct.unpack_from("<H", nvram, 0x81E)[0]
    return stored == duss_crc16(nvram[0x20:0x81E])


def _replace_unique_line(text: str, old_line: str, new_lines: list[str]) -> str:
    lines = text.splitlines(keepends=True)
    matches = [i for i, line in enumerate(lines) if line.rstrip("\r\n") == old_line]
    if len(matches) != 1:
        raise ValueError(f"expected exactly one dji.json line match, got {len(matches)}")
    idx = matches[0]
    eol = "\r\n" if lines[idx].endswith("\r\n") else "\n"
    replacement = [line + eol for line in new_lines]
    lines[idx:idx + 1] = replacement
    return "".join(lines)


def patch_dji_json_alias(text: str) -> str:
    """Route the existing drone_type=113 (za530_lite) UI slot to pigeon_wa020."""
    return _replace_unique_line(text, _G2_ZA530_LITE_LINE, [_DJI_ALIAS_LINE])


def patch_dji_json_dedicated(text: str) -> str:
    """Add the dedicated drone_type=124 / sdr_id=158 wa020 support entry."""
    return _replace_unique_line(
        text,
        _G2_ZA530_LITE_LINE,
        [_G2_ZA530_LITE_LINE + ",", _DJI_DEDICATED_LINE],
    )


def _cp_info(mode: str) -> str:
    if mode == "c":
        note = "Candidate C selection-only; stock signed pigeon_za530 cp.img"
    else:
        note = f"Candidate {mode.upper()} offline-only; unsigned; LK mode-0 volatile test"
    return f"bin infor:OpenDJI offline pigeon_wa020 {note} (cp_info.txt is informational only)\n"


def _parse_plain_container(data: bytes) -> dict[str, bytes]:
    hs, ss, ps, _ts = struct.unpack_from("<IIII", data, 16)
    chunk_num = struct.unpack_from("<I", data, 156)[0]
    payload = data[hs + ss:hs + ss + ps]
    chunks: dict[str, bytes] = {}
    for i in range(chunk_num):
        cid, coff, csize, _cattr, _caddr = struct.unpack_from("<4sIIIQ", data, 192 + 32 * i)
        chunks[cid.decode("ascii")] = payload[coff:coff + csize]
    return chunks


def _verify_plain_container(path: Path, expected_chunks: dict[str, bytes]) -> dict[str, Any]:
    container = pu.parse_container(path)
    raw = path.read_bytes()
    if container.header_version != 2 or container.header_size != 448:
        raise ValueError("plain candidate header is not IM*H v2 448-byte header")
    if container.signature_size != 256 or container.chunk_num != 8:
        raise ValueError("plain candidate signature/chunk count mismatch")
    if container.auth_alg != 0:
        raise ValueError(f"plain candidate auth_alg is {container.auth_alg}, expected 0")
    sig = raw[container.header_size:container.header_size + container.signature_size]
    if any(sig):
        raise ValueError("plain candidate signature is not zeroed")
    chunks = _parse_plain_container(raw)
    if chunks != expected_chunks:
        raise ValueError("plain candidate chunk contents do not match expected patched chunks")
    calc_plain = sum(pu._sum32(blob) for blob in chunks.values()) & 0xFFFFFFFF
    if calc_plain != container.plain_cksum:
        raise ValueError("plain candidate plain_cksum mismatch")
    if _sha256(container.payload) != container.payload_digest.hex():
        raise ValueError("plain candidate payload_digest mismatch")
    hdr_len = pu.HEADER_SIZE + pu.CHUNK_HEADER_SIZE * container.chunk_num
    hdr = bytearray(raw[:hdr_len])
    struct.pack_into("<I", hdr, 108, 0)
    total = (pu._sum32(bytes(hdr)) + pu._sum32(container.payload) + container.encr_cksum) & 0xFFFFFFFF
    if total != 0:
        raise ValueError("plain candidate encr_cksum does not sum to zero")
    return {
        "size": len(raw),
        "plain_cksum": f"{container.plain_cksum:#010x}",
        "encr_cksum": f"{container.encr_cksum:#010x}",
        "payload_digest": container.payload_digest.hex(),
        "auth_alg": container.auth_alg,
        "signature_zeroed": True,
        "plain_cksum_verified": True,
        "encr_cksum_zero_sum": True,
        "payload_digest_matches": True,
        "chunks": {
            cid: {"size": len(blob), "sha256": _sha256(blob)}
            for cid, blob in chunks.items()
        },
    }


def _verify_unsigned_encrypted_container(
    path: Path, key: bytes, expected_chunks: dict[str, bytes]
) -> dict[str, Any]:
    container = pu.parse_container(path)
    decrypted = pu.decrypt_container(container, key, verify=True)
    if decrypted != expected_chunks:
        raise ValueError("encrypted candidate round-trip chunks mismatch")
    raw = path.read_bytes()
    sig = raw[container.header_size:container.header_size + container.signature_size]
    if any(sig):
        raise ValueError("encrypted candidate signature is not zeroed")
    if _sha256(container.payload) != container.payload_digest.hex():
        raise ValueError("encrypted candidate payload_digest mismatch")
    hdr_len = pu.HEADER_SIZE + pu.CHUNK_HEADER_SIZE * container.chunk_num
    hdr = bytearray(raw[:hdr_len])
    struct.pack_into("<I", hdr, 108, 0)
    total = (pu._sum32(bytes(hdr)) + pu._sum32(container.payload) + container.encr_cksum) & 0xFFFFFFFF
    if total != 0:
        raise ValueError("encrypted candidate encr_cksum does not sum to zero")
    return {
        "size": len(raw),
        "plain_cksum": f"{container.plain_cksum:#010x}",
        "encr_cksum": f"{container.encr_cksum:#010x}",
        "payload_digest": container.payload_digest.hex(),
        "auth_alg": container.auth_alg,
        "signature_zeroed": True,
        "roundtrip_decrypt_verified": True,
        "encr_cksum_zero_sum": True,
        "payload_digest_matches": True,
        "chunks": {
            cid: {"size": len(blob), "sha256": _sha256(blob)}
            for cid, blob in decrypted.items()
        },
    }


def _artifact(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    return {"size": len(data), "sha256": _sha256(data), "md5": _md5(data)}


def _rtos_patch_report(local_peer_id: int | None) -> list[dict[str, Any]]:
    patches = [
        {
            "label": "get_sdr_id_tbl_len_35_to_52",
            "file": "cp_RTOS",
            "offset": RTOS_LEN_GETTER[0],
            "va": RTOS_LEN_GETTER[1],
            "old_hex": RTOS_LEN_GETTER[2].hex(),
            "new_hex": RTOS_LEN_GETTER[3].hex(),
        },
        {
            "label": "g_sdr_id_tbl_ptr_relocate_to_extended_table",
            "file": "cp_RTOS",
            "offset": RTOS_TABLE_PTR[0],
            "va": RTOS_TABLE_PTR[1],
            "old_hex": RTOS_TABLE_PTR[2].hex(),
            "new_hex": RTOS_TABLE_PTR[3].hex(),
        },
        {
            "label": "is_za530_lite_accept_0xbe01_or_0x009e",
            "file": "cp_RTOS",
            "offset": RTOS_IS_ZA530_LITE[0],
            "va": RTOS_IS_ZA530_LITE[1],
            "old_hex": RTOS_IS_ZA530_LITE[2].hex(),
            "new_hex": RTOS_IS_ZA530_LITE[3].hex(),
        },
        {
            "label": "peer_filter1_lite_accept_0x009e",
            "file": "cp_RTOS",
            "offset": RTOS_PEER_FILTER1[0],
            "va": RTOS_PEER_FILTER1[1],
            "old_hex": RTOS_PEER_FILTER1[2].hex(),
            "new_hex": _movw_bytes(1, WA020_SDR_ID).hex(),
        },
        {
            "label": "cn_band_sel_lite_accept_0x009e",
            "file": "cp_RTOS",
            "offset": RTOS_CN_BAND_SEL[0],
            "va": RTOS_CN_BAND_SEL[1],
            "old_hex": RTOS_CN_BAND_SEL[2].hex(),
            "new_hex": _movw_bytes(0, WA020_SDR_ID).hex(),
        },
        {
            "label": "g_sdr_id_tbl_relocated_52_entries",
            "file": "cp_RTOS",
            "offset": SDR_ID_TABLE_NEW_OFF,
            "va": SDR_ID_TABLE_NEW_VA,
            "old_size": STOCK_RTOS_SIZE,
            "new_size": NEW_RTOS_SIZE,
            "entries": 52,
            "sdr_id_0x009e_index": 50,
            "old_hex": "stock_end",
            "new_hex": struct.pack("<52H", *(STOCK_SDR_ID_TABLE + SDR_ID_TABLE_EXTENSION)).hex(),
        },
    ]
    if local_peer_id is not None:
        patches.append(
            {
                "label": "get_local_sdr_id_0x1cc0_to_peer_identity",
                "file": "cp_RTOS",
                "offset": RTOS_GET_LOCAL_SDR_ID[0],
                "va": RTOS_GET_LOCAL_SDR_ID[1],
                "old_hex": RTOS_GET_LOCAL_SDR_ID[2].hex(),
                "new_hex": _movw_bytes(4, local_peer_id).hex(),
                "new_local_peer_id": f"{local_peer_id:#06x}",
            }
        )
    return patches


def _phys_patch_report(local_peer_id: int | None) -> list[dict[str, Any]]:
    patches: list[dict[str, Any]] = []
    if local_peer_id is not None:
        for off in PHYS_LOCAL_ID_OFFSETS:
            patches.append(
                {
                    "label": f"local_id_0x{off:04x}",
                    "file": "cp_PHYS",
                    "offset": off,
                    "va": PHYS_LOAD_VA + off,
                    "old_hex": struct.pack("<H", PHYS_STOCK_LOCAL_ID).hex(),
                    "new_hex": struct.pack("<H", local_peer_id).hex(),
                }
            )
    for off in PHYS_PEER_ID_OFFSETS:
        patches.append(
            {
                "label": f"peer_id_0x{off:04x}",
                "file": "cp_PHYS",
                "offset": off,
                "va": PHYS_LOAD_VA + off,
                "old_hex": struct.pack("<H", PHYS_STOCK_SECOND_PEER_ID).hex(),
                "new_hex": struct.pack("<H", WA020_SDR_ID).hex(),
            }
        )
    return patches


def build_candidate(
    vendor_dir: Path,
    out_root: Path,
    candidate: str,
    key: bytes | None = None,
) -> dict[str, Any]:
    """Build one candidate directory and return its manifest dict."""
    if candidate not in CANDIDATES:
        raise ValueError(f"unknown candidate {candidate!r}")
    cp_path = vendor_dir / "pigeon_za530" / "cp.img"
    nvram_pro_path = vendor_dir / "pigeon_za530" / "rta7_nvram_r2.bin"
    nvram_lite_path = vendor_dir / "pigeon_za530_lite" / "rta7_nvram_r2.bin"
    for path, expected_hash, label in (
        (cp_path, STOCK_CP_SHA256, "stock cp.img"),
        (nvram_pro_path, STOCK_PRO_NVRAM_SHA256, "stock pigeon_za530 NVRAM"),
        (nvram_lite_path, STOCK_LITE_NVRAM_SHA256, "stock pigeon_za530_lite NVRAM"),
    ):
        if not path.exists():
            raise FileNotFoundError(f"missing {label}: {path}")
        if _sha256_file(path) != expected_hash:
            raise ValueError(f"{label} hash mismatch: {path} is not G2 01.15 stock")

    outdir = out_root / f"candidate_{candidate}"
    outdir.mkdir(parents=True, exist_ok=True)
    stock_cp = cp_path.read_bytes()
    info = _cp_info(candidate)
    (outdir / "cp_info.txt").write_text(info, encoding="utf-8")

    manifest: dict[str, Any] = {
        "schema": SCHEMA,
        "candidate": candidate,
        "generated_by": "tools/pigeon/pigeon_patch_wa020.py",
        "stock_inputs": {
            "cp_img": {"size": len(stock_cp), "sha256": _sha256(stock_cp)},
            "rta7_nvram_r2_pro": {
                "path": "pigeon_za530/rta7_nvram_r2.bin",
                "size": STOCK_NVRAM_SIZE,
                "sha256": STOCK_PRO_NVRAM_SHA256,
            },
            "rta7_nvram_r2_lite": {
                "path": "pigeon_za530_lite/rta7_nvram_r2.bin",
                "size": STOCK_NVRAM_SIZE,
                "sha256": STOCK_LITE_NVRAM_SHA256,
            },
        },
        "outputs": {},
    }

    if candidate == "c":
        cp_out = outdir / "cp.img"
        cp_out.write_bytes(stock_cp)
        nvram_out = outdir / "rta7_nvram_r2.bin"
        nvram_out.write_bytes(nvram_lite_path.read_bytes())
        if _sha256_file(cp_out) != STOCK_CP_SHA256:
            raise ValueError("Candidate C cp.img changed unexpectedly")
        if _sha256_file(nvram_out) != STOCK_LITE_NVRAM_SHA256 or not verify_nvram_lite(
            nvram_out.read_bytes()
        ):
            raise ValueError("Candidate C NVRAM verification failed")
        manifest.update(
            {
                "status": "STATIC selection-only; NO-GO for Neo 2 link",
                "patches": {},
                "outputs": {
                    "cp.img": _artifact(cp_out),
                    "rta7_nvram_r2.bin": _artifact(nvram_out),
                    "cp_info.txt": _artifact(outdir / "cp_info.txt"),
                },
                "verification": {
                    "cp_img_unmodified_stock": True,
                    "cp_img_prak_signed": True,
                    "nvram_lite_flag": 1,
                    "nvram_crc16": f"{struct.unpack_from('<H', nvram_out.read_bytes(), 0x81E)[0]:#06x}",
                    "nvram_crc_verified": True,
                    "expected_result": "host selection/UI test only; stock CP lacks 0x009e and announces 0x1cc0",
                },
            }
        )
        (outdir / "manifest.json").write_text(
            json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
        )
        return manifest

    if key is None:
        raise ValueError(f"candidate {candidate} requires a TBIE key")

    container = pu.parse_container(cp_path)
    plain = pu.decrypt_container(container, key, verify=True)
    for cid, expected_hash in STOCK_CHUNK_SHA256.items():
        if cid not in plain:
            raise ValueError(f"stock cp.img missing chunk {cid}")
        if _sha256(plain[cid]) != expected_hash:
            raise ValueError(f"stock cp_img chunk {cid} hash mismatch")
    if container.plain_cksum != STOCK_CP_PLAIN_CKSUM or container.encr_cksum != STOCK_CP_ENCR_CKSUM:
        raise ValueError("stock cp.img header checksums differ from expected 01.15 values")

    local_peer_id = None if candidate == "a1" else WA020_LOCAL_PEER_ID
    patched_rtos = patch_rtos(plain["RTOS"], local_peer_id=local_peer_id)
    patched_phys = patch_phys(plain["PHYS"], local_peer_id=local_peer_id)
    expected_chunks = dict(plain)
    expected_chunks["RTOS"] = patched_rtos
    expected_chunks["PHYS"] = patched_phys

    plain_bytes = pr.repack_container(
        container,
        key,
        chunk_overrides={"RTOS": patched_rtos, "PHYS": patched_phys},
        zero_signature=True,
        plaintext=True,
    )
    plain_path = outdir / f"cp_wa020_{candidate}_plain.img"
    plain_path.write_bytes(plain_bytes)
    plain_verify = _verify_plain_container(plain_path, expected_chunks)

    tbie_bytes = pr.repack_container(
        container,
        key,
        chunk_overrides={"RTOS": patched_rtos, "PHYS": patched_phys},
        zero_signature=True,
        plaintext=False,
    )
    tbie_path = outdir / f"cp_wa020_{candidate}_tbie_unsigned.img"
    tbie_path.write_bytes(tbie_bytes)
    tbie_verify = _verify_unsigned_encrypted_container(tbie_path, key, expected_chunks)

    nvram_pro = nvram_pro_path.read_bytes()
    nvram_patched = patch_nvram_lite(nvram_pro)
    if nvram_patched != nvram_lite_path.read_bytes():
        raise ValueError("patched NVRAM is not byte-identical to stock pigeon_za530_lite NVRAM")
    if not verify_nvram_lite(nvram_patched):
        raise ValueError("patched NVRAM CRC verification failed")
    nvram_out = outdir / "rta7_nvram_r2.bin"
    nvram_out.write_bytes(nvram_patched)

    changed_chunks = sorted(cid for cid in plain if plain[cid] != expected_chunks[cid])
    if changed_chunks != ["PHYS", "RTOS"]:
        raise ValueError(f"unexpected changed chunks: {changed_chunks}")

    manifest.update(
        {
            "status": (
                "STATIC offline candidate A2; hardware link unverified; requires W4/W5 owner gate"
                if candidate == "a2"
                else "STATIC diagnostic control A1; expected NO-GO for link (retains 0x1cc0 local ID)"
            ),
            "patches": {
                "cp_RTOS": _rtos_patch_report(local_peer_id),
                "cp_PHYS": _phys_patch_report(local_peer_id),
                "rta7_nvram_r2.bin": [
                    {
                        "label": "lite_flag_0x16f_and_crc16",
                        "offset": 0x16F,
                        "old_hex": "00",
                        "new_hex": "01",
                        "crc_offset": "0x81e",
                        "old_crc16_le": f"{struct.unpack_from('<H', nvram_pro, 0x81E)[0]:#06x}",
                        "new_crc16_le": f"{struct.unpack_from('<H', nvram_patched, 0x81E)[0]:#06x}",
                    }
                ],
            },
            "local_peer_id": None if local_peer_id is None else f"{local_peer_id:#06x}",
            "peer_sdr_id": f"{WA020_SDR_ID:#06x}",
            "outputs": {
                plain_path.name: _artifact(plain_path),
                tbie_path.name: _artifact(tbie_path),
                "rta7_nvram_r2.bin": _artifact(nvram_out),
                "cp_info.txt": _artifact(outdir / "cp_info.txt"),
            },
            "verification": {
                "plain": plain_verify,
                "tbie_unsigned": tbie_verify,
                "unchanged_chunks": sorted(cid for cid in plain if cid not in changed_chunks),
                "changed_chunks": changed_chunks,
                "nvram_crc_verified": True,
                "nvram_equals_stock_lite": True,
                "nvram_sha256": _sha256(nvram_patched),
                "reproducible_stock_bytes_checked": True,
            },
            "side_effects": {
                "wa020_only_candidate": True,
                "preserved_aircraft_ids": ["0xbc01", "0xbe01 (mapping via is_za530_lite)"],
                "displaced_lite_branches": [
                    "peer_filter1 flag=1 branch now compares 0x009e instead of 0xbe01",
                    "cn_band_sel lite branch now compares 0x009e instead of 0xbe01",
                ],
                "note": "The candidate is WA020-only. Stock O4 Lite peer acceptance is not preserved inside this CP; rollback uses the stock signed cp.img.",
            },
            "expected_link_outcome": (
                "unverified; requires owner-gated W5 bench test"
                if candidate == "a2"
                else "NO-GO for link (retains local ID 0x1cc0; diagnostic control only)"
            ),
            "signature_gate": {
                "stock_cp_img": "PRAK RSA-2048 signed (stock G2 01.15)",
                "candidate_cp_img": "unsigned, 256-byte signature zeroed; patched header/chunk table cannot be re-signed without DJI PRAK private key",
                "deployable_via_stock_bootctrl": False,
                "deployable_via_lk_mode0_only": candidate in ("a1", "a2"),
                "tbie_unsigned_inspection_only": True,
                "note": "LK mode 0 requires omitting modem-pub_key (prior live-verified on 10.00.81.84; 01.15 re-verification owner-gated W5). Never flash modem-pub_key with a patched CP.",
            },
        }
    )
    (outdir / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def _resolve_key(args: argparse.Namespace) -> bytes:
    raw = args.key_hex or args.key_file or args.ogs_path
    if not raw:
        raise SystemExit(
            "TBIE key required for candidate a1/a2: use --key-hex, --key-file, "
            "or --ogs-path + --key-name"
        )
    return pu._load_key(args)


def _find_support_type(doc: Any) -> list[Any]:
    if isinstance(doc, dict):
        if isinstance(doc.get("support_type"), list):
            return doc["support_type"]
        for value in doc.values():
            found = _find_support_type(value)
            if found:
                return found
    elif isinstance(doc, list):
        for value in doc:
            found = _find_support_type(value)
            if found:
                return found
    return []


def _write_dji_candidates(
    dji_json_path: Path, out_root: Path, stock_text: str, stock_hash: str
) -> dict[str, Any]:
    if stock_hash != STOCK_DJI_JSON_SHA256:
        raise ValueError("dji.json is not the expected stock G2 01.15.0000 file")
    result: dict[str, Any] = {}
    for name, func, expected_count in (
        ("alias_za530_lite", patch_dji_json_alias, 14),
        ("dedicated_slot15", patch_dji_json_dedicated, 15),
    ):
        patched = func(stock_text)
        doc = json.loads(patched)
        entries = _find_support_type(doc)
        if len(entries) != expected_count:
            raise ValueError(
                f"{name}: support_type count {len(entries)} != {expected_count}"
            )
        json_path = out_root / f"dji_json_{name}.json"
        json_path.write_text(patched, encoding="utf-8")
        diff = "".join(
            difflib.unified_diff(
                stock_text.splitlines(keepends=True),
                patched.splitlines(keepends=True),
                fromfile="a/system/etc/dji.json",
                tofile="b/system/etc/dji.json",
                n=3,
            )
        )
        diff_path = out_root / f"dji_json_{name}.diff"
        diff_path.write_text(diff, encoding="utf-8")
        result[name] = {
            "json": str(json_path),
            "json_sha256": _sha256(patched.encode("utf-8")),
            "diff": str(diff_path),
            "diff_sha256": _sha256(diff.encode("utf-8")),
            "support_type_count": len(entries),
        }
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--vendor-dir",
        type=Path,
        required=True,
        help="directory containing pigeon_za530/ and pigeon_za530_lite/",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        required=True,
        help="output root (candidate binaries only outside the repo, e.g. /tmp/opencode/wa020-analysis/w3)",
    )
    parser.add_argument(
        "--candidate",
        choices=(*CANDIDATES, "all"),
        default="a2",
        help="candidate to build (default a2)",
    )
    parser.add_argument("--key-hex", help="16-byte TBIE key as 32 hex chars")
    parser.add_argument("--key-file", help="file containing the 16-byte TBIE key (raw or hex)")
    parser.add_argument("--ogs-path", help="path to an o-gs/dji-firmware-tools checkout")
    parser.add_argument("--key-name", default="TBIE-2020-02", help="key name in o-gs table")
    parser.add_argument(
        "--dji-json",
        type=Path,
        help="optional stock G2 dji.json; emits alias/dedicated patched JSON + diffs",
    )
    args = parser.parse_args(argv)

    modes = list(CANDIDATES) if args.candidate == "all" else [args.candidate]
    key = _resolve_key(args) if any(mode in ("a1", "a2") for mode in modes) else None

    args.out_dir.mkdir(parents=True, exist_ok=True)
    summary: dict[str, Any] = {
        "schema": SCHEMA,
        "stock_dji_json_sha256": STOCK_DJI_JSON_SHA256,
        "candidates": {},
        "dji_json": {},
    }
    for mode in modes:
        manifest = build_candidate(args.vendor_dir, args.out_dir, mode, key=key)
        summary["candidates"][mode] = {
            "manifest": str(args.out_dir / f"candidate_{mode}" / "manifest.json"),
            "manifest_sha256": _sha256_file(
                args.out_dir / f"candidate_{mode}" / "manifest.json"
            ),
            "outputs": manifest["outputs"],
            "status": manifest["status"],
        }
        print(f"[{mode}] wrote {args.out_dir / f'candidate_{mode}'}")
        for name, meta in manifest["outputs"].items():
            print(f"  {name:38s} {meta['size']:9d} B  sha256 {meta['sha256'][:16]}...")

    if args.dji_json:
        stock_text = args.dji_json.read_text(encoding="utf-8")
        stock_hash = _sha256_file(args.dji_json)
        dji_result = _write_dji_candidates(
            args.dji_json, args.out_dir, stock_text, stock_hash
        )
        summary["dji_json"] = dji_result
        for name, meta in dji_result.items():
            print(f"[dji.json {name}] support_type={meta['support_type_count']} "
                  f"json_sha256={meta['json_sha256'][:16]}...")

    summary_path = args.out_dir / "w3_build_summary.json"
    summary_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"summary: {summary_path} sha256 {_sha256_file(summary_path)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
