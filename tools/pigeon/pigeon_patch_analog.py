#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Reproducible offline image builder for DJI Goggles 2 (`ZV900` / Pigeon) SDR.

Takes the user's own stock `/vendor/modem_firmware/pigeon/` containers
(`normal.img`, `cp.img`, `info.img`), decrypts them with the public
`TBIE-2020-02` key, applies strictly receive-only patches:

  - `normal.img`: patches `system/bin/setup_usb.sh` in `LRFS` to enable ADB on
    Pigeon interface 6 (`normal_adb_plain.img`).
  - `cp.img`: installs the read-only RTA7 IQ-ring mailbox hook (`pigeon_rta7_hook.bin`)
    at `0x10230c00`, makes the RXDFE IQ-ring section write-back cacheable
    (stock non-cacheable is ~6x slower to copy on RTA7), lowers the DMI_10_TX
    task priority from 24 to 30 so its busy-polling stream hook cannot starve
    the other CP channel tasks, widens 5.8 GHz Band 4
    to 5470.5-5969.5 MHz (`0x08ec..0x0adf`), and locks the initial search
    tables to the requested 5.8 GHz channel (`cp_analog_plain.img`). With
    `--lock-5g8-search`, also locks the X164 5.8 GHz scan tuples,
    hop/racing/channel lists, the six RTOS frequency-plan descriptor blocks,
    and the tail search lists.
  - `info.img`: repacks plaintext `info_plain.img`.

With `--freeze-agc`, the X164 AGC update calls are NOPed so the frozen AGC
state stops the 2 ms DFE pauses (recommended for fixed-gain phase-I8 bench
runs; guarded by exact stock bytes).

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

# RXDFE IQ ring section descriptor in cp_RTOS.bin (maps 0xFAB00000..0xFAEFFFFF,
# including the 0xFAD40000 ring).  Stock is 0x00020033 (Normal Non-cacheable,
# TEX=0/C=0/B=0); earlier cached builds patched it to 0x00014c32 (Normal
# Write-Back Cacheable, TEX=4).  Without this, RTA7 uncached copies are
# ~6x slower and the 1.5 ms halves cannot be drained in real time.  This patch
# was lost in the v35 R1 image; keep it in the reproducible builder.
RTOS_RXDFE_CACHE_OFF = 0x23C4EC
RTOS_RXDFE_CACHE_NOCACHE = 0x00020033
RTOS_RXDFE_CACHE_WB = 0x00014C32

# DMI_10_TX task descriptor priority word at cp_RTOS VA 0x102602ec.  The task
# (fn 0x10078674) holds the busy-polling stream hook.  At stock priority 24 it
# starves equal/lower CP channel tasks (25-29) while streaming; their message
# queues exhaust the shared DMI pool after ~70-100 s and CP asserts
# NULL != p_out_sig.  HLC priority experiments (23/24/27) did not prevent the
# crash, so stock HLC priority 27 is left unchanged.  Setting DMI_10_TX to 30
# lets every normal CP task preempt the hook; LIVE 90 s strict gate and 600 s
# soak stayed up with the DMI pool free.
RTOS_DMI10_PRIORITY_OFF = 0x2402EC
RTOS_DMI10_PRIORITY_STOCK = 0x00180004
RTOS_DMI10_PRIORITY_PATCH = 0x001E0004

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
X164_BAND4_ORIG_BASE_KHZ = 5725500  # stock Band 4 is 5725.5-5874.5 MHz (500 kHz offset!)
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

# X164 logical ARM code patches (Xtensa/ARM code segment, 16-bit cell swizzle).
# Freezing the periodic X164 AGC updates removes the ~150 ms 3-state gain cycle
# and its 2 ms DFE pauses on the fixed-gain receive path.  Addresses are
# logical segment VAs; the stock bytes are checked before replacing with NOPs.
X164_AGC_FREEZE_PATCHES: tuple[tuple[int, bytes, bytes], ...] = (
    (0x35F5E, bytes.fromhex("00f88322639b9f0f"), bytes.fromhex("a03ca03ca03ca03c")),
    (0x35F6A, bytes.fromhex("00f88322649b9f17"), bytes.fromhex("a03ca03ca03ca03c")),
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

# FUN_10216a74 hardcoded dual-band / 5.8G-only channel list.  The previous
# band-mode patch forced band_support=2, which enters this function and uses
# movw immediates 0x0A00 (5746.5 MHz) and 0x0A42 (5812.5 MHz), bypassing all
# static search tables.  Patch those movw sites to target_nf and collapse the
# slot count (0x1f6a80, mov r0, #2) to 1.
RTOS_FUN_10216A74_COUNT_OFF = 0x1F6A80
RTOS_FUN_10216A74_COUNT_ORIG = bytes.fromhex("0200a0e3")
RTOS_FUN_10216A74_COUNT_PATCH = bytes.fromhex("0100a0e3")
RTOS_FUN_10216A74_MOVW_SITES: tuple[tuple[int, bytes], ...] = (
    (0x1F6A98, bytes.fromhex("000a00e3")),
    (0x1F6AC8, bytes.fromhex("000a00e3")),
    (0x1F6AD0, bytes.fromhex("420a00e3")),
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
    # Complete the 7-entry tail 5.8 GHz list at 0x375ACE (count=7).  The base
    # table already patches the middle three; the ends stayed stock.
    0x375AD0, 0x375AD2, 0x375AD4, 0x375AD6, 0x375AD8, 0x375ADA, 0x375ADC,
    # Adjacent 6-entry list at 0x375AF8 (all values in the 5.8 GHz Band 4
    # range); lock it for the full-search test.
    *range(0x375AF8, 0x375B04, 2),
)

# Six 5.8 GHz frequency-plan descriptor blocks selected by CP routine
# 0x10224d9c (bases at file 0x2bf4a0..0x2bf8d8; half offset +0x6c).  Each
# record is {u32 count; u32 values[count]; padding}; only the values are
# rewritten.  (record offset, expected count).
RTOS_5G8_PLAN_RECORDS: tuple[tuple[int, int], ...] = (
    (0x2BF50C, 1), (0x2BF530, 3), (0x2BF554, 3),
    (0x2BF5E4, 1), (0x2BF608, 2), (0x2BF62C, 2),
    (0x2BF6BC, 4), (0x2BF6E0, 8), (0x2BF704, 8),
    (0x2BF794, 1), (0x2BF7B8, 3), (0x2BF7DC, 3),
    (0x2BF86C, 1), (0x2BF890, 2), (0x2BF8B4, 2),
    (0x2BF944, 3), (0x2BF968, 7), (0x2BF98C, 7),
)
RTOS_5G8_PLAN_VALUES = sum(count for _, count in RTOS_5G8_PLAN_RECORDS)

# X164 5.8 GHz scan/hop tables missed by the original lock-5g8-search slots.
X164_5G8_SCAN_TUPLES_OFF = 0x0E90C4
X164_5G8_SCAN_TUPLES_ORIG = bytes.fromhex(
    "1900ed09650a05002900f009650a03003c00ee09640a0200"
)
X164_5G8_SCAN_TUPLE_NF_SLOTS = (
    0x0E90C6, 0x0E90C8, 0x0E90CE, 0x0E90D0, 0x0E90D6, 0x0E90D8,
)
X164_5G8_HOP_OFF = 0x0EB7D0
X164_5G8_HOP_ORIG = bytes.fromhex("0a0a1e0a320a460a")
X164_5G8_HOP_SLOTS = tuple(range(0x0EB7D0, 0x0EB7D8, 2))
X164_5G8_RACING_SLOTS = tuple(range(0x0EB8BC, 0x0EB8DC, 2))
X164_5G8_CHANNEL5_SLOT = 0x0DE934
X164_5G8_CHANNEL5_ORIG = bytes.fromhex("4304")

# Hold-experiment scan tuple counts (start=end=nf alone still leaves count>1,
# so a loop driven by count can step away from the target).  Tuple layouts:
# RTOS 0x2BEF70: {u16 start, u16 step, u16 count, u16 end} x132;
# X164 0xE8AD0:  {u16 count, u16 start, u16 end, u16 step} x18;
# X164 0xE90C4:  same 5.8 layout x3 (the preceding 2.4 GHz tuples stay stock).
RTOS_5G8_TUPLE_BASE = 0x2BEF70
RTOS_5G8_TUPLE_COUNT = 132
X164_5G8_TUPLE_BASE = 0xE8AD0
X164_5G8_TUPLE_COUNT = 18
X164_5G8_TUPLE2_BASE = 0xE90C4
X164_5G8_TUPLE2_COUNT = 3

# Verified 5.8 GHz search-lock slots for cp_X164.bin (ZV900 Pigeon 10.00.81.84).
X164_5G8_SEARCH_NF_SLOTS: tuple[int, ...] = (
    # 4 default channel slots
    0x0B3C38, 0x0B3C40, 0x0B3C48, 0x0B3C50,
    # 5-entry 5.8 GHz channel list at 0xDE92C: first four came from the base
    # slots; include the fifth (0xDE934, stock 0x0443) for a complete lock.
    X164_5G8_CHANNEL5_SLOT,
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
    # Second 5.8 GHz scan-tuple block (3 tuples, 5747-5867 MHz, 5/3/2 MHz steps).
    *X164_5G8_SCAN_TUPLE_NF_SLOTS,
    # Adjacent 4-entry 5.8 GHz hop-frequency list at 0xEB7D0.
    *X164_5G8_HOP_SLOTS,
    # 16-entry racing/channel list at 0xEB8BC (all values in Band 4).
    *X164_5G8_RACING_SLOTS,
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
    hold_5g8_search: bool = False,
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
    buf[RTOS_HOOK_BIN_OFF : RTOS_HOOK_BIN_OFF + RTOS_HOOK_MAX_BYTES] = b"\x00" * RTOS_HOOK_MAX_BYTES
    buf[RTOS_HOOK_BIN_OFF : RTOS_HOOK_BIN_OFF + len(hook_bin)] = hook_bin

    cache_word = struct.unpack_from("<I", buf, RTOS_RXDFE_CACHE_OFF)[0]
    if cache_word not in (RTOS_RXDFE_CACHE_NOCACHE, RTOS_RXDFE_CACHE_WB):
        raise ValueError(
            f"unexpected cp_RTOS RXDFE cache word at {RTOS_RXDFE_CACHE_OFF:#x}: "
            f"{cache_word:#010x} (expected {RTOS_RXDFE_CACHE_NOCACHE:#010x} or "
            f"{RTOS_RXDFE_CACHE_WB:#010x})"
        )
    struct.pack_into("<I", buf, RTOS_RXDFE_CACHE_OFF, RTOS_RXDFE_CACHE_WB)

    dmi10_prio = struct.unpack_from("<I", buf, RTOS_DMI10_PRIORITY_OFF)[0]
    if dmi10_prio not in (RTOS_DMI10_PRIORITY_STOCK, RTOS_DMI10_PRIORITY_PATCH):
        raise ValueError(
            f"unexpected cp_RTOS DMI_10_TX priority at {RTOS_DMI10_PRIORITY_OFF:#x}: "
            f"{dmi10_prio:#010x} (expected {RTOS_DMI10_PRIORITY_STOCK:#010x} or "
            f"{RTOS_DMI10_PRIORITY_PATCH:#010x})"
        )
    struct.pack_into("<I", buf, RTOS_DMI10_PRIORITY_OFF, RTOS_DMI10_PRIORITY_PATCH)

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
        # Keep count=2: patching the count immediate to 1 caused Pigeon to
        # reset to BootROM shortly after boot on live G2 (2026-12-25).  Both
        # 5.8G-only slots (0x1f6ac8/0x1f6ad0) are set to target_nf below.
        actual = bytes(
            buf[
                RTOS_FUN_10216A74_COUNT_OFF : RTOS_FUN_10216A74_COUNT_OFF
                + len(RTOS_FUN_10216A74_COUNT_ORIG)
            ]
        )
        if actual != RTOS_FUN_10216A74_COUNT_ORIG:
            raise ValueError(
                f"unexpected cp_RTOS FUN_10216a74 count at {RTOS_FUN_10216A74_COUNT_OFF:#x}: "
                f"{actual.hex()} (expected {RTOS_FUN_10216A74_COUNT_ORIG.hex()})"
            )
        # ARM32 movw r0, #nf (nf < 0x1000 here, general encoding retained).
        fun_movw_patch = struct.pack(
            "<I", 0xE3000000 | ((nf & 0xF000) << 4) | (nf & 0x0FFF)
        )
        for off, orig in RTOS_FUN_10216A74_MOVW_SITES:
            actual = bytes(buf[off : off + 4])
            if actual != orig:
                raise ValueError(
                    f"unexpected cp_RTOS FUN_10216a74 movw at {off:#x}: "
                    f"{actual.hex()} (expected {orig.hex()})"
                )
            buf[off : off + 4] = fun_movw_patch
        movw_patch = struct.pack("<HH", nf, 0xE300)
        for off, orig in RTOS_INIT_MOVW_SITES:
            actual = bytes(buf[off : off + 4])
            if actual != orig:
                raise ValueError(
                    f"unexpected cp_RTOS movw bytes at {off:#x}: {actual.hex()} (expected {orig.hex()})"
                )
            buf[off : off + 4] = movw_patch
        if struct.unpack_from("<H", buf, 0x375ACE)[0] != 7:
            raise ValueError(
                f"unexpected cp_RTOS tail list count at 0x375ace: "
                f"{struct.unpack_from('<H', buf, 0x375ACE)[0]} (expected 7)"
            )
        for rec, count in RTOS_5G8_PLAN_RECORDS:
            actual = struct.unpack_from("<I", buf, rec)[0]
            if actual != count:
                raise ValueError(
                    f"unexpected cp_RTOS plan record count at {rec:#x}: "
                    f"{actual} (expected {count})"
                )
            for i in range(count):
                struct.pack_into("<I", buf, rec + 4 + 4 * i, nf)
        for off in RTOS_5G8_SEARCH_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)
        if hold_5g8_search:
            for i in range(RTOS_5G8_TUPLE_COUNT):
                struct.pack_into("<H", buf, RTOS_5G8_TUPLE_BASE + 8 * i + 4, 1)

    return bytes(buf)


def _x164_unswizzle_cells(data: bytes) -> bytes:
    """Undo X164 type-1 16-bit cell reversal within each 16-byte line."""
    out = bytearray(data)
    for i in range(0, len(out), 16):
        if i + 16 <= len(out):
            cells = struct.unpack_from("<8H", out, i)
            struct.pack_into("<8H", out, i, *cells[::-1])
    return bytes(out)


def patch_x164_logical(x164_blob: bytes, patches: tuple[tuple[int, bytes, bytes], ...]) -> bytes:
    """Patch logical code bytes inside X164 type-1 ELF-like segments."""
    buf = bytearray(x164_blob)
    records: list[tuple[int, int, int, int]] = []
    off = 0
    while off + 32 <= len(buf):
        t, size, addr = struct.unpack_from("<III", buf, off)
        if t == 0:
            break
        if off + 32 + size > len(buf):
            raise ValueError(f"truncated X164 segment at {off:#x}")
        records.append((off, t, size, addr))
        off += 32 + size
    for va, orig, patch in patches:
        if len(orig) != len(patch):
            raise ValueError(f"X164 patch length mismatch at {va:#x}")
        done = False
        for roff, t, size, addr in records:
            if t != 1 or size == 0 or not (addr <= va and va + len(patch) <= addr + size):
                continue
            doff = roff + 32
            logical = bytearray(_x164_unswizzle_cells(bytes(buf[doff : doff + size])))
            rel = va - addr
            actual = bytes(logical[rel : rel + len(orig)])
            if actual == patch:
                done = True
                break
            if actual != orig:
                raise ValueError(
                    f"unexpected cp_X164 logical bytes at {va:#x}: "
                    f"{actual.hex()} (expected {orig.hex()})"
                )
            logical[rel : rel + len(patch)] = patch
            swizzled = bytearray(logical)
            for i in range(0, len(swizzled), 16):
                if i + 16 <= len(swizzled):
                    cells = struct.unpack_from("<8H", swizzled, i)
                    struct.pack_into("<8H", swizzled, i, *cells[::-1])
            buf[doff : doff + size] = swizzled
            done = True
            break
        if not done:
            raise ValueError(f"no X164 type-1 segment contains logical address {va:#x}")
    return bytes(buf)


def patch_cp_x164(
    x164_blob: bytes,
    nf: int,
    lock_all_tables: bool = False,
    lock_5g8_search: bool = False,
    hold_5g8_search: bool = False,
    freeze_agc: bool = False,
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
        # Keep the stock Band 4 descriptor intact.  It already spans
        # 0x09EB..0x0A80 = 5725.5..5874.5 MHz, but its base must remain
        # 5725500 kHz (500 kHz offset): the old 5470000+(lo-2284)*1000
        # formula cancelled lo and pinned 0x0A42 to 5812.0 MHz on every build.
        # Do not widen it to 0x08EC..0x0ADF; that overlaps Band 3 and Band 5.
        orig_desc = struct.pack("<HHI", 0x09EB, 0x0A80, X164_BAND4_ORIG_BASE_KHZ)
        actual_desc = bytes(buf[X164_BAND4_DESC_OFF : X164_BAND4_DESC_OFF + 8])
        if actual_desc != orig_desc:
            raise ValueError(
                f"unexpected cp_X164 Band 4 descriptor at {X164_BAND4_DESC_OFF:#x}: "
                f"{actual_desc.hex()} (expected {orig_desc.hex()})"
            )
        for base in X164_BAND4_LIMIT_OFFS:
            for i in range(X164_BAND4_LIMIT_PAIRS):
                struct.pack_into("<HH", buf, base + 4 * i, BAND4_NF_MIN, BAND4_NF_MAX)
    else:
        orig_desc = struct.pack("<HHI", 0x09EB, 0x0A80, X164_BAND4_ORIG_BASE_KHZ)
        actual_desc = bytes(buf[X164_BAND4_DESC_OFF : X164_BAND4_DESC_OFF + 8])
        if actual_desc != orig_desc:
            raise ValueError(
                f"unexpected cp_X164 Band 4 descriptor at {X164_BAND4_DESC_OFF:#x}: "
                f"{actual_desc.hex()} (expected {orig_desc.hex()})"
            )
        for base in X164_BAND4_LIMIT_OFFS:
            for i in range(X164_BAND4_LIMIT_PAIRS):
                struct.pack_into("<HH", buf, base + 4 * i, BAND4_NF_MIN, BAND4_NF_MAX)

    for off in X164_NF_SLOTS:
        struct.pack_into("<H", buf, off, nf)
    if lock_all_tables or lock_5g8_search:
        for off in X164_EXTRA_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)
    if lock_5g8_search:
        actual = bytes(
            buf[X164_5G8_SCAN_TUPLES_OFF : X164_5G8_SCAN_TUPLES_OFF + len(X164_5G8_SCAN_TUPLES_ORIG)]
        )
        if actual != X164_5G8_SCAN_TUPLES_ORIG:
            raise ValueError(
                f"unexpected cp_X164 5.8 GHz scan tuples at {X164_5G8_SCAN_TUPLES_OFF:#x}: "
                f"{actual.hex()} (expected {X164_5G8_SCAN_TUPLES_ORIG.hex()})"
            )
        actual = bytes(buf[X164_5G8_HOP_OFF : X164_5G8_HOP_OFF + len(X164_5G8_HOP_ORIG)])
        if actual != X164_5G8_HOP_ORIG:
            raise ValueError(
                f"unexpected cp_X164 5.8 GHz hop list at {X164_5G8_HOP_OFF:#x}: "
                f"{actual.hex()} (expected {X164_5G8_HOP_ORIG.hex()})"
            )
        actual = bytes(buf[X164_5G8_CHANNEL5_SLOT : X164_5G8_CHANNEL5_SLOT + len(X164_5G8_CHANNEL5_ORIG)])
        if actual != X164_5G8_CHANNEL5_ORIG:
            raise ValueError(
                f"unexpected cp_X164 channel-5 slot at {X164_5G8_CHANNEL5_SLOT:#x}: "
                f"{actual.hex()} (expected {X164_5G8_CHANNEL5_ORIG.hex()})"
            )
        for off in X164_5G8_SEARCH_NF_SLOTS:
            struct.pack_into("<H", buf, off, nf)
        if hold_5g8_search:
            for i in range(X164_5G8_TUPLE_COUNT):
                struct.pack_into("<H", buf, X164_5G8_TUPLE_BASE + 8 * i, 1)
            for i in range(X164_5G8_TUPLE2_COUNT):
                struct.pack_into("<H", buf, X164_5G8_TUPLE2_BASE + 8 * i, 1)
    if freeze_agc:
        buf = bytearray(patch_x164_logical(bytes(buf), X164_AGC_FREEZE_PATCHES))

    return bytes(buf)


def build_analog_images(
    vendor_dir: Path,
    out_dir: Path,
    tbie_key: bytes,
    hook_bin_path: Path,
    freq_mhz: int = 5804,
    lock_all_tables: bool = False,
    lock_5g8_search: bool = False,
    hold_5g8_search: bool = False,
    freeze_agc: bool = False,
    cp_img: Path | None = None,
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

    cp_path = cp_img if cp_img is not None else vendor_dir / "cp.img"
    cp_c = pu.parse_container(cp_path)
    cp_plain = pu.decrypt_container(cp_c, tbie_key, verify=True)
    patched_rtos = patch_cp_rtos(
        cp_plain["RTOS"],
        hook_bin,
        nf,
        lock_all_tables=lock_all_tables,
        lock_5g8_search=lock_5g8_search,
        hold_5g8_search=hold_5g8_search,
    )
    patched_x164 = patch_cp_x164(
        cp_plain["X164"],
        nf,
        lock_all_tables=lock_all_tables,
        lock_5g8_search=lock_5g8_search,
        hold_5g8_search=hold_5g8_search,
        freeze_agc=freeze_agc,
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
    p.add_argument(
        "--cp-img",
        type=Path,
        help="alternate stock cp.img container (for example /vendor/modem_firmware/pigeon_wm169/cp.img on 10.00.81.98 units whose active pigeon/cp.img layout differs)",
    )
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
        help="Apply full verified RTOS + X164 5.8 GHz band-lock, init movw, scan/hop lists, and frequency-plan descriptor locks",
    )
    p.add_argument(
        "--hold-5g8-search",
        action="store_true",
        help="Additionally collapse RTOS/X164 5.8 GHz scan tuple counts to 1 (implies --lock-5g8-search)",
    )
    p.add_argument(
        "--freeze-agc",
        action="store_true",
        help="NOP the two periodic X164 AGC update calls (stock-byte guarded; removes 2 ms DFE AGC pauses)",
    )
    args = p.parse_args(argv)
    if args.hold_5g8_search:
        args.lock_5g8_search = True

    key = _resolve_key(args)
    n_out, c_out, i_out = build_analog_images(
        args.vendor_dir,
        args.out_dir,
        key,
        args.hook_bin,
        args.freq,
        lock_all_tables=args.lock_all_tables,
        lock_5g8_search=args.lock_5g8_search,
        hold_5g8_search=args.hold_5g8_search,
        freeze_agc=args.freeze_agc,
        cp_img=args.cp_img,
    )
    print(f"Built {n_out} ({n_out.stat().st_size} B)")
    print(f"Built {c_out} ({c_out.stat().st_size} B, freq={args.freq} MHz nf={freq_mhz_to_nf(args.freq):#x})")
    print(f"Built {i_out} ({i_out.stat().st_size} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
