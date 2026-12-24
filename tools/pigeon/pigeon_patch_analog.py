#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Reproducible offline image builder for DJI Goggles 2 (`ZV900` / Pigeon) SDR.

Takes the user's own stock `/vendor/modem_firmware/pigeon/` containers
(`normal.img`, `cp.img`, `info.img`), decrypts them with the public
`TBIE-2020-02` key, applies strictly receive-only patches:

  - `normal.img`: patches `system/bin/setup_usb.sh` in `LRFS` to enable ADB on
    Pigeon interface 6 (`normal_adb_plain.img`).
  - `cp.img`: installs the read-only RTA7 IQ-ring mailbox hook (`pigeon_rta7_hook.bin`)
    at `0x10230c00`, widens 5.8 GHz Band 4 to 5470.5-5969.5 MHz (`0x08ec..0x0adf`),
    and locks the initial search tables to the requested 5.8 GHz channel
    (`cp_analog_plain.img`).
  - `info.img`: repacks plaintext `info_plain.img`.

Output containers are plaintext (`--plaintext`) for volatile LK mode-0 bringup via
`sdr/pigeon_bringup.py` (never flashes `modem-pub_key`, never touches OTP/efuse,
never enables TX/PA).
"""

from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_repack as pr
import pigeon_unpack as pu

BAND4_NF_MIN = 0x08EC  # 2284 -> 5470 MHz
BAND4_NF_MAX = 0x0ADF  # 2783 -> 5969 MHz
BAND4_BASE_KHZ = 5470000

# cp_RTOS.bin patch points (ZV900 Pigeon fw 10.00.81.84)
RTOS_HOOK_CALL_OFF = 0x0586AC
RTOS_HOOK_CALL_ORIG = b"\x52\xf0\xff"
RTOS_HOOK_CALL_PATCH = b"\x53\xe1\x06"  # bl 0x10230c00
RTOS_HOOK_BIN_OFF = 0x210C00
RTOS_HOOK_MAX_BYTES = 0x1000

RTOS_BAND4_LIMIT_OFF = 0x2BF400
RTOS_BAND4_LIMIT_PAIRS = 6

# Exact non-zero 16-bit NF search table slots inside cp_RTOS.bin
RTOS_NF_SLOTS: tuple[int, ...] = (
    # 0x2bebf6..0x2bec3e (skipping 0x2bec06/08/0e/10/2a/30/32 which are 0 or high flags)
    0x2BEBF6, 0x2BEBF8, 0x2BEBFA, 0x2BEBFC, 0x2BEBFE, 0x2BEC00, 0x2BEC02, 0x2BEC04,
    0x2BEC0A, 0x2BEC0C,
    0x2BEC12, 0x2BEC14, 0x2BEC16, 0x2BEC18, 0x2BEC1A, 0x2BEC1C, 0x2BEC1E, 0x2BEC20,
    0x2BEC22, 0x2BEC24, 0x2BEC26, 0x2BEC28, 0x2BEC2C, 0x2BEC2E,
    0x2BEC34, 0x2BEC36, 0x2BEC38, 0x2BEC3A, 0x2BEC3C, 0x2BEC3E,
    # 0x2bedd4..0x2bede4 (skipping 0x2beddc)
    0x2BEDD4, 0x2BEDD6, 0x2BEDD8, 0x2BEDDA, 0x2BEDDE, 0x2BEDE0, 0x2BEDE2, 0x2BEDE4,
    # 0x2bee3a..0x2bee54
    *range(0x2BEE3A, 0x2BEE56, 2),
    # 0x2bee70..0x2bee7c
    *range(0x2BEE70, 0x2BEE7E, 2),
    # 0x2bef4c..0x2bef6e (skipping 0x2bef58 which is 0x0000)
    *range(0x2BEF4C, 0x2BEF58, 2),
    *range(0x2BEF5A, 0x2BEF70, 2),
    # tail tables
    0x375AD4, 0x375AD6, 0x375AD8,
    *range(0x375B0C, 0x375B18, 2),
    *range(0x375F4E, 0x375F56, 2),
)

# cp_X164.bin patch points (ZV900 Pigeon fw 10.00.81.84)
X164_BAND4_DESC_OFF = 0x09A010
X164_BAND4_ORIG_PREFIX = struct.pack("<HH", 0x09EB, 0x0A80)
X164_BAND4_LIMIT_OFFS = (0x0E8A90, 0x0E8BB0)
X164_BAND4_LIMIT_PAIRS = 5

X164_NF_SLOTS: tuple[int, ...] = (
    *range(0x0DE92C, 0x0DE934, 2),
    *range(0x0E8AB8, 0x0E8AD0, 2),
    *range(0x0E8BE4, 0x0E8BEC, 2),
    *range(0x0E8C3C, 0x0E8C44, 2),
    *range(0x0E8C46, 0x0E8C4E, 2),
    *range(0x0E8DC4, 0x0E8DDA, 2),
    *range(0x0EB7C8, 0x0EB7D0, 2),
)

# Additional 5.8 GHz channel & 12-entry search slots discovered on cp.img
# (0x0E8DDC..0x0E8DF4). Gated behind --lock-all-tables pending live RF bench test.
X164_EXTRA_NF_SLOTS: tuple[int, ...] = (
    *range(0x0E8C24, 0x0E8C3A, 2),
    0x0E8C44,
    *range(0x0E8C4E, 0x0E8C56, 2),
    *range(0x0E8CA4, 0x0E8CD8, 2),
    *range(0x0E8DDC, 0x0E8DF4, 2),
)

RTOS_EXTRA_NF_SLOTS: tuple[int, ...] = (
    0x2BEDDC,
    0x2BEDE6,
    0x2BEDE8,
    0x2BEDEA,
    0x2BEDEC,
    *range(0x2BEE56, 0x2BEE70, 2),
)

# Verified 5.8 GHz search-lock patches for cp_RTOS.bin (ZV900 Pigeon 10.00.81.84).
RTOS_BAND_MODE_PATCH: tuple[tuple[int, bytes, bytes], ...] = (
    # FUN_1018e2f4 surgical band=2 (5.8 GHz) preserving FUN_101d795c(2) and [r5,#37]=0x1f8
    (0x16E310, bytes.fromhex("030054e30600001a"), bytes.fromhex("0240a0e3060000ea")),
    # FUN_10226358 band bitmap: return 0x10 (5.8 GHz Band 4) only
    (0x206370, bytes.fromhex("0100001a"), bytes.fromhex("00f020e3")),
    (0x2063EC, bytes.fromhex("024084e3"), bytes.fromhex("00f020e3")),
)

# FUN_101d8e3c hardcoded movw r0, #nf init sites (valid for nf < 0x1000).
RTOS_INIT_MOVW_SITES: tuple[tuple[int, bytes], ...] = (
    (0x1B8EA4, bytes.fromhex("f20300e3")),
    (0x1B8EC4, bytes.fromhex("f60900e3")),
    (0x1B8EE4, bytes.fromhex("f20300e3")),
    (0x1B8EF0, bytes.fromhex("f60900e3")),
    (0x1B8F2C, bytes.fromhex("f20300e3")),
)

RTOS_5G8_SEARCH_NF_SLOTS: tuple[int, ...] = (
    *range(0x2BEDEE, 0x2BEE3A, 2),  # 38 slots
    # 132 x 8-byte (start_nf, step, count, end_nf) tuples: patch +0 and +6 (264 slots)
    *[o + k for o in range(0x2BEF70, 0x2BF390, 8) for k in (0, 6)],
    # 40 min/max slots before the widened RTOS_BAND4_LIMIT_OFF (0x2BF400..0x2BF418)
    *range(0x2BF3B0, 0x2BF400, 2),
    # 56 remaining 5.8 GHz min/max slots after the widened limits
    # (0x2BF418..0x2BF488; trailing 0x0824/0x0888 2.4 GHz pairs stay stock)
    *range(0x2BF418, 0x2BF488, 2),
)

# Verified 5.8 GHz search-lock slots for cp_X164.bin (ZV900 Pigeon 10.00.81.84).
X164_5G8_SEARCH_NF_SLOTS: tuple[int, ...] = (
    # 4 default channel slots
    0x0B3C38, 0x0B3C40, 0x0B3C48, 0x0B3C50,
    # 5.8 GHz 20 MHz channel list adjacent to the 2.4 GHz list at 0x0DE92C..
    *range(0x0DE936, 0x0DE946, 2),
    # 2.4G / 5.2G / 5.8G 0x20-entry scan tables (skip count 0x0020 and padding/0x0303)
    0x0E4CD0, 0x0E4CD2, *range(0x0E4CD6, 0x0E4D16, 2),
    0x0E4D18, 0x0E4D1A, *range(0x0E4D1E, 0x0E4D5E, 2),
    0x0E4D60, 0x0E4D62, *range(0x0E4D66, 0x0E4DA6, 2),
    # 60 band min/max slots
    *range(0x0E8A40, 0x0E8AB8, 2),
    # 18 x 8-byte (count, start, end, step) tuples: patch +2 and +4 (36 slots)
    *[o + k for o in range(0x0E8AD0, 0x0E8B60, 8) for k in (2, 4)],
    # 60 band min/max slots
    *range(0x0E8B60, 0x0E8BD8, 2),
    # 63 channel slots (skipping 0x0000 sentinels)
    0x0E8BEC,
    *range(0x0E8BF0, 0x0E8BFA, 2),
    *range(0x0E8BFC, 0x0E8C06, 2),
    *range(0x0E8C08, 0x0E8C22, 2),
    *range(0x0E8C56, 0x0E8CA4, 2),
    # 6 band-min slots (starts at 0x0E8D48; preserves 08 09 0a 0b at 0x0E8D44)
    *range(0x0E8D48, 0x0E8D54, 2),
)


def freq_mhz_to_nf(freq_mhz: int) -> int:
    if freq_mhz < 5470 or freq_mhz > 5969:
        raise ValueError(f"freq_mhz {freq_mhz} outside widened Band 4 (5470..5969 MHz)")
    return BAND4_NF_MIN + (freq_mhz - 5470)


def patch_cp_rtos(
    rtos_blob: bytes,
    hook_bin: bytes,
    nf: int,
    lock_all_tables: bool = False,
    lock_5g8_search: bool = False,
) -> bytes:
    if len(hook_bin) > RTOS_HOOK_MAX_BYTES:
        raise ValueError(f"hook binary too large ({len(hook_bin)} > {RTOS_HOOK_MAX_BYTES})")
    if nf < BAND4_NF_MIN or nf > BAND4_NF_MAX:
        raise ValueError(f"nf {nf:#x} out of range [{BAND4_NF_MIN:#x}..{BAND4_NF_MAX:#x}]")

    buf = bytearray(rtos_blob)
    if buf[RTOS_HOOK_CALL_OFF : RTOS_HOOK_CALL_OFF + 3] != RTOS_HOOK_CALL_ORIG:
        raise ValueError(
            f"unexpected cp_RTOS bytes at {RTOS_HOOK_CALL_OFF:#x}: "
            f"{buf[RTOS_HOOK_CALL_OFF : RTOS_HOOK_CALL_OFF + 3].hex()}"
        )

    buf[RTOS_HOOK_CALL_OFF : RTOS_HOOK_CALL_OFF + 3] = RTOS_HOOK_CALL_PATCH
    buf[RTOS_HOOK_BIN_OFF : RTOS_HOOK_BIN_OFF + len(hook_bin)] = hook_bin

    for i in range(RTOS_BAND4_LIMIT_PAIRS):
        struct.pack_into("<HH", buf, RTOS_BAND4_LIMIT_OFF + 4 * i, BAND4_NF_MIN, BAND4_NF_MAX)

    for off in RTOS_NF_SLOTS:
        struct.pack_into("<H", buf, off, nf)
    if lock_all_tables or lock_5g8_search:
        for off in RTOS_EXTRA_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)
    if lock_5g8_search:
        for off, orig, patch in RTOS_BAND_MODE_PATCH:
            actual = bytes(buf[off : off + len(orig)])
            if actual != orig:
                raise ValueError(
                    f"unexpected cp_RTOS bytes at {off:#x}: {actual.hex()} (expected {orig.hex()})"
                )
            buf[off : off + len(patch)] = patch
        movw_patch = struct.pack("<HH", nf, 0xE300)
        for off, orig in RTOS_INIT_MOVW_SITES:
            actual = bytes(buf[off : off + 4])
            if actual != orig:
                raise ValueError(
                    f"unexpected cp_RTOS movw bytes at {off:#x}: {actual.hex()} (expected {orig.hex()})"
                )
            buf[off : off + 4] = movw_patch
        for off in RTOS_5G8_SEARCH_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)

    return bytes(buf)


def patch_cp_x164(
    x164_blob: bytes,
    nf: int,
    lock_all_tables: bool = False,
    lock_5g8_search: bool = False,
) -> bytes:
    if nf < BAND4_NF_MIN or nf > BAND4_NF_MAX:
        raise ValueError(f"nf {nf:#x} out of range [{BAND4_NF_MIN:#x}..{BAND4_NF_MAX:#x}]")

    buf = bytearray(x164_blob)
    if buf[X164_BAND4_DESC_OFF : X164_BAND4_DESC_OFF + 4] != X164_BAND4_ORIG_PREFIX:
        raise ValueError(
            f"unexpected cp_X164 Band 4 descriptor at {X164_BAND4_DESC_OFF:#x}: "
            f"{buf[X164_BAND4_DESC_OFF : X164_BAND4_DESC_OFF + 8].hex()}"
        )

    if lock_all_tables or lock_5g8_search:
        # Stock Band 4 spans 149 MHz (0x09EB..0x0A80 = 5725.5..5874.5 MHz).
        # Center that same-width span on the target nf/base instead of the
        # widened 499 MHz range: collapsing below ~150 MHz killed reception
        # (PLL/VCO band span), while 499 MHz lets the X164 sweep the whole
        # band.  base_khz is the frequency of min_nf.
        lo = max(BAND4_NF_MIN, nf - 74)
        hi = min(BAND4_NF_MAX, nf + 74)
        base_khz = BAND4_BASE_KHZ + (lo - BAND4_NF_MIN) * 1000
        struct.pack_into("<HHI", buf, X164_BAND4_DESC_OFF, lo, hi, base_khz)
        for base in X164_BAND4_LIMIT_OFFS:
            for i in range(X164_BAND4_LIMIT_PAIRS):
                struct.pack_into("<HH", buf, base + 4 * i, BAND4_NF_MIN, BAND4_NF_MAX)
    else:
        struct.pack_into("<HHI", buf, X164_BAND4_DESC_OFF, BAND4_NF_MIN, BAND4_NF_MAX, BAND4_BASE_KHZ)
        for base in X164_BAND4_LIMIT_OFFS:
            for i in range(X164_BAND4_LIMIT_PAIRS):
                struct.pack_into("<HH", buf, base + 4 * i, BAND4_NF_MIN, BAND4_NF_MAX)

    for off in X164_NF_SLOTS:
        struct.pack_into("<H", buf, off, nf)
    if lock_all_tables or lock_5g8_search:
        for off in X164_EXTRA_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)
    if lock_5g8_search:
        for off in X164_5G8_SEARCH_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)

    return bytes(buf)


def build_analog_images(
    vendor_dir: Path,
    out_dir: Path,
    tbie_key: bytes,
    hook_bin_path: Path,
    freq_mhz: int = 5804,
    lock_all_tables: bool = False,
    lock_5g8_search: bool = False,
) -> tuple[Path, Path, Path]:
    nf = freq_mhz_to_nf(freq_mhz)
    hook_bin = hook_bin_path.read_bytes()
    out_dir.mkdir(parents=True, exist_ok=True)

    normal_c = pu.parse_container(vendor_dir / "normal.img")
    normal_plain = pu.decrypt_container(normal_c, tbie_key, verify=True)
    patched_lrfs = pr.build_adb_patched_lrfs(normal_plain["LRFS"])
    normal_out = out_dir / "normal_adb_plain.img"
    normal_out.write_bytes(
        pr.repack_container(normal_c, tbie_key, chunk_overrides={"LRFS": patched_lrfs}, plaintext=True)
    )

    cp_c = pu.parse_container(vendor_dir / "cp.img")
    cp_plain = pu.decrypt_container(cp_c, tbie_key, verify=True)
    patched_rtos = patch_cp_rtos(
        cp_plain["RTOS"],
        hook_bin,
        nf,
        lock_all_tables=lock_all_tables,
        lock_5g8_search=lock_5g8_search,
    )
    patched_x164 = patch_cp_x164(
        cp_plain["X164"],
        nf,
        lock_all_tables=lock_all_tables,
        lock_5g8_search=lock_5g8_search,
    )
    cp_out = out_dir / "cp_analog_plain.img"
    cp_out.write_bytes(
        pr.repack_container(
            cp_c,
            tbie_key,
            chunk_overrides={"RTOS": patched_rtos, "X164": patched_x164},
            plaintext=True,
        )
    )

    info_c = pu.parse_container(vendor_dir / "info.img")
    info_out = out_dir / "info_plain.img"
    info_out.write_bytes(pr.repack_container(info_c, tbie_key, plaintext=True))

    return normal_out, cp_out, info_out


def _resolve_key(args: argparse.Namespace) -> bytes:
    raw = args.key_hex or os.environ.get("PIGEON_TBIE_KEY")
    if raw:
        raw = raw.strip().replace(" ", "").replace(":", "")
        if raw.startswith("0x"):
            raw = raw[2:]
        if len(raw) != 32:
            raise SystemExit("--key-hex must be 32 hex chars")
        return bytes.fromhex(raw)
    if args.ogs_path:
        return pu._load_ogs_key(Path(args.ogs_path), args.key_name)
    raise SystemExit("TBIE key required: pass --key-hex, PIGEON_TBIE_KEY, or --ogs-path")


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--vendor-dir", type=Path, required=True, help="Directory holding stock normal.img, cp.img, info.img")
    p.add_argument("--out-dir", type=Path, required=True, help="Output directory for volatile plaintext images")
    p.add_argument(
        "--hook-bin",
        type=Path,
        default=_THIS_DIR.parent.parent / "sdr" / "pigeon_rta7_hook.bin",
        help="Compiled pigeon_rta7_hook.bin",
    )
    p.add_argument("--freq", type=int, default=5804, help="Initial 5.8 GHz center frequency in MHz (default 5804 for R5 5806 NTSC)")
    p.add_argument("--key-hex", help="32-hex-char TBIE key")
    p.add_argument("--ogs-path", help="Path to dji-firmware-tools")
    p.add_argument("--key-name", default="TBIE-2020-02")
    p.add_argument(
        "--lock-all-tables",
        action="store_true",
        help="Also pin X164 5.8 GHz 12-ch search list (0x0E8DDC..0x0E8DF4) and trailing tables",
    )
    p.add_argument(
        "--lock-5g8-search",
        action="store_true",
        help="Apply full verified RTOS + X164 5.8 GHz band-lock, init movw, and scan-table lock patches",
    )
    args = p.parse_args(argv)

    key = _resolve_key(args)
    n_out, c_out, i_out = build_analog_images(
        args.vendor_dir,
        args.out_dir,
        key,
        args.hook_bin,
        args.freq,
        lock_all_tables=args.lock_all_tables,
        lock_5g8_search=args.lock_5g8_search,
    )
    print(f"Built {n_out} ({n_out.stat().st_size} B)")
    print(f"Built {c_out} ({c_out.stat().st_size} B, freq={args.freq} MHz nf={freq_mhz_to_nf(args.freq):#x})")
    print(f"Built {i_out} ({i_out.stat().st_size} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
