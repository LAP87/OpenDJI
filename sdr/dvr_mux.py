#!/usr/bin/env python3
"""Pure-stdlib SAR-aware Annex-B H.264 -> MP4 muxer for OpenDJI Analog DVR.

CLI:
    python3 sdr/dvr_mux.py <input.h264> <output.mp4> --std ntsc|pal
        [--aspect 4:3|16:9|zoom] [--width 640] [--height 240|288] [--fps 59.94|50]

Library API:
    split_annexb_nals(data: bytes) -> list[bytes]
    group_access_units(nals: list[bytes]) -> (sps, pps, aus, stats)
    sar_for(std: str, aspect: str) -> tuple[int, int]
    build_mp4(sps, pps, aus, width, height, timescale, sample_delta, sar) -> bytes
"""

from __future__ import annotations

import argparse
import struct
import sys
from fractions import Fraction
from pathlib import Path

_SAR_TABLE: dict[tuple[str, str], tuple[int, int]] = {
    ("ntsc", "4:3"): (1, 2),
    ("ntsc", "16:9"): (2, 3),
    ("ntsc", "zoom"): (1, 1),
    ("pal", "4:3"): (3, 5),
    ("pal", "16:9"): (4, 5),
    ("pal", "zoom"): (1, 1),
}

_DEFAULT_GEOM: dict[str, tuple[int, int, int, int]] = {
    # (width, height, timescale, sample_delta)
    "ntsc": (640, 240, 60000, 1001),
    "pal": (640, 288, 50000, 1000),
}


def sar_for(std: str, aspect: str) -> tuple[int, int]:
    """Return rational (h_spacing, v_spacing) matching sdr/dvr_au.h."""
    return _SAR_TABLE.get((std.lower(), aspect.lower()), (1, 1))


def split_annexb_nals(data: bytes) -> list[bytes]:
    """Split an H.264 Annex-B byte stream into raw NAL units (no start codes)."""
    nals: list[bytes] = []
    n = len(data)
    i = 0
    start: int | None = None

    while i < n:
        sc_len = 0
        if i + 4 <= n and data[i] == 0 and data[i + 1] == 0 and data[i + 2] == 0 and data[i + 3] == 1:
            sc_len = 4
        elif i + 3 <= n and data[i] == 0 and data[i + 1] == 0 and data[i + 2] == 1:
            sc_len = 3

        if sc_len:
            if start is not None and i > start:
                nal = data[start:i].rstrip(b"\x00")
                if nal:
                    nals.append(nal)
            start = i + sc_len
            i += sc_len
            continue
        i += 1

    if start is not None and start < n:
        nal = data[start:n].rstrip(b"\x00")
        if nal:
            nals.append(nal)

    return nals


def _first_mb_in_slice_is_zero(nal: bytes) -> bool:
    """Detect whether a VCL slice NAL begins a new coded picture (first_mb_in_slice == 0).

    In Exp-Golomb ue(v), value 0 is encoded as a single leading '1' bit (MSB of byte 1).
    """
    return len(nal) >= 2 and (nal[1] & 0x80) != 0


def group_access_units(
    nals: list[bytes],
) -> tuple[bytes, bytes, list[tuple[list[bytes], bool]], dict[str, int]]:
    """Extract SPS/PPS and group valid NAL units into access units starting at the first IDR."""
    sps = b""
    pps = b""
    aus: list[tuple[list[bytes], bool]] = []
    cur: list[bytes] = []
    cur_has_vcl = False
    cur_is_idr = False
    seen_idr = False

    stats = {
        "dropped_leading": 0,
        "dropped_corrupt": 0,
        "frames": 0,
        "keyframes": 0,
    }

    def flush_cur() -> None:
        nonlocal cur, cur_has_vcl, cur_is_idr, seen_idr
        if not cur_has_vcl:
            cur = []
            cur_is_idr = False
            return
        if not seen_idr:
            if cur_is_idr:
                seen_idr = True
            else:
                stats["dropped_leading"] += 1
                cur = []
                cur_has_vcl = False
                cur_is_idr = False
                return
        aus.append((cur, cur_is_idr))
        stats["frames"] += 1
        if cur_is_idr:
            stats["keyframes"] += 1
        cur = []
        cur_has_vcl = False
        cur_is_idr = False

    for nal in nals:
        if not nal:
            stats["dropped_corrupt"] += 1
            continue
        hdr = nal[0]
        if hdr & 0x80:
            stats["dropped_corrupt"] += 1
            continue
        nal_type = hdr & 0x1F

        if nal_type == 7:
            if not sps:
                sps = nal
            if cur_has_vcl:
                flush_cur()
            cur.append(nal)
        elif nal_type == 8:
            if not pps:
                pps = nal
            if cur_has_vcl:
                flush_cur()
            cur.append(nal)
        elif nal_type in (6, 9):
            if cur_has_vcl:
                flush_cur()
            cur.append(nal)
        elif 1 <= nal_type <= 5:
            if cur_has_vcl and _first_mb_in_slice_is_zero(nal):
                flush_cur()
            cur.append(nal)
            cur_has_vcl = True
            if nal_type == 5:
                cur_is_idr = True
        else:
            # Keep unknown non-VCL NALs attached unless corrupt.
            cur.append(nal)

    flush_cur()
    return sps, pps, aus, stats


def _box(fourcc: bytes, payload: bytes) -> bytes:
    return struct.pack(">I4s", 8 + len(payload), fourcc) + payload


def _fullbox(fourcc: bytes, version: int, flags: int, payload: bytes) -> bytes:
    vf = struct.pack(">I", ((version & 0xFF) << 24) | (flags & 0xFFFFFF))
    return _box(fourcc, vf + payload)


def _identity_matrix() -> bytes:
    return struct.pack(">9I", 0x00010000, 0, 0, 0, 0x00010000, 0, 0, 0, 0x40000000)


def _build_avcc(sps: bytes, pps: bytes) -> bytes:
    if len(sps) < 4:
        raise ValueError("SPS too short for avcC header")
    profile_idc = sps[1]
    profile_compat = sps[2]
    level_idc = sps[3]
    payload = bytearray()
    payload.extend(
        struct.pack(
            ">BBBBBB",
            1,  # configurationVersion
            profile_idc,
            profile_compat,
            level_idc,
            0xFF,  # lengthSizeMinusOne = 3 (4-byte NAL length)
            0xE1,  # numOfSequenceParameterSets = 1
        )
    )
    payload.extend(struct.pack(">H", len(sps)))
    payload.extend(sps)
    payload.append(1)  # numOfPictureParameterSets = 1
    payload.extend(struct.pack(">H", len(pps)))
    payload.extend(pps)
    return _box(b"avcC", bytes(payload))


def _build_moov(
    sps: bytes,
    pps: bytes,
    sample_sizes: list[int],
    sync_samples: list[int],
    chunk_offset: int,
    width: int,
    height: int,
    timescale: int,
    sample_delta: int,
    sar: tuple[int, int],
) -> bytes:
    total_samples = len(sample_sizes)
    duration = total_samples * sample_delta
    display_w_fixed = int(round(width * sar[0] / sar[1])) << 16
    display_h_fixed = height << 16

    mvhd_payload = struct.pack(">IIII", 0, 0, timescale, duration)
    mvhd_payload += struct.pack(">IH", 0x00010000, 0x0100)
    mvhd_payload += b"\x00" * 10
    mvhd_payload += _identity_matrix()
    mvhd_payload += b"\x00" * 24
    mvhd_payload += struct.pack(">I", 2)  # next_track_ID
    mvhd = _fullbox(b"mvhd", 0, 0, mvhd_payload)

    tkhd_payload = struct.pack(">IIIII", 0, 0, 1, 0, duration)
    tkhd_payload += b"\x00" * 8
    tkhd_payload += struct.pack(">HHHH", 0, 0, 0, 0)
    tkhd_payload += _identity_matrix()
    tkhd_payload += struct.pack(">II", display_w_fixed, display_h_fixed)
    tkhd = _fullbox(b"tkhd", 0, 0x000003, tkhd_payload)  # enabled | in_movie

    mdhd_payload = struct.pack(">IIII", 0, 0, timescale, duration)
    mdhd_payload += struct.pack(">HH", 0x55C4, 0)  # 'und'
    mdhd = _fullbox(b"mdhd", 0, 0, mdhd_payload)

    hdlr_payload = struct.pack(">I4sIII", 0, b"vide", 0, 0, 0) + b"VideoHandler\x00"
    hdlr = _fullbox(b"hdlr", 0, 0, hdlr_payload)

    vmhd = _fullbox(b"vmhd", 0, 1, struct.pack(">HHHH", 0, 0, 0, 0))
    url = _fullbox(b"url ", 0, 1, b"")
    dref = _fullbox(b"dref", 0, 0, struct.pack(">I", 1) + url)
    dinf = _box(b"dinf", dref)

    avcc = _build_avcc(sps, pps)
    pasp = _box(b"pasp", struct.pack(">II", sar[0], sar[1]))
    compressor = b"\x00" * 32
    avc1_payload = (
        b"\x00" * 6
        + struct.pack(">H", 1)  # data_reference_index
        + struct.pack(">HHIII", 0, 0, 0, 0, 0)
        + struct.pack(">HH", width, height)
        + struct.pack(">II", 0x00480000, 0x00480000)  # 72 dpi
        + struct.pack(">I", 0)
        + struct.pack(">H", 1)  # frame_count
        + compressor
        + struct.pack(">Hh", 0x0018, -1)  # depth=24, pre_defined=-1
        + avcc
        + pasp
    )
    avc1 = _box(b"avc1", avc1_payload)
    stsd = _fullbox(b"stsd", 0, 0, struct.pack(">I", 1) + avc1)
    stts = _fullbox(b"stts", 0, 0, struct.pack(">III", 1, total_samples, sample_delta))
    stss_entries = b"".join(struct.pack(">I", idx) for idx in sync_samples)
    stss = _fullbox(b"stss", 0, 0, struct.pack(">I", len(sync_samples)) + stss_entries)
    stsz_entries = b"".join(struct.pack(">I", sz) for sz in sample_sizes)
    stsz = _fullbox(b"stsz", 0, 0, struct.pack(">II", 0, total_samples) + stsz_entries)
    stsc = _fullbox(b"stsc", 0, 0, struct.pack(">IIII", 1, 1, total_samples, 1))
    stco = _fullbox(b"stco", 0, 0, struct.pack(">II", 1, chunk_offset))

    stbl = _box(b"stbl", stsd + stts + stss + stsc + stsz + stco)
    minf = _box(b"minf", vmhd + dinf + stbl)
    mdia = _box(b"mdia", mdhd + hdlr + minf)
    trak = _box(b"trak", tkhd + mdia)
    return _box(b"moov", mvhd + trak)


def build_mp4(
    sps: bytes,
    pps: bytes,
    aus: list[tuple[list[bytes], bool]],
    width: int,
    height: int,
    timescale: int,
    sample_delta: int,
    sar: tuple[int, int],
) -> bytes:
    """Build a complete ISO-BMFF MP4 file (ftyp + moov + mdat) with AVCC framing and pasp SAR."""
    if not sps or not pps:
        raise ValueError("Missing SPS or PPS NAL unit")
    if not aus:
        raise ValueError("No valid H.264 access units to mux")
    if sar[0] <= 0 or sar[1] <= 0:
        raise ValueError("SAR numerator and denominator must be positive")
    if width <= 0 or height <= 0 or timescale <= 0 or sample_delta <= 0:
        raise ValueError("width, height, timescale, and sample_delta must be positive")

    ftyp = _box(b"ftyp", b"isom" + struct.pack(">I", 512) + b"isomavc1")

    mdat_body = bytearray()
    sample_sizes: list[int] = []
    sync_samples: list[int] = []
    for idx, (au_nals, is_idr) in enumerate(aus, start=1):
        start_len = len(mdat_body)
        for nal in au_nals:
            # Strip inline parameter sets from AVCC sample payload if identical to avcC;
            # keeping them is valid in some players, keeping only non-SPS/PPS matches strict avc1.
            nt = nal[0] & 0x1F
            if nt in (7, 8, 9):
                continue
            mdat_body.extend(struct.pack(">I", len(nal)))
            mdat_body.extend(nal)
        sample_sizes.append(len(mdat_body) - start_len)
        if is_idr:
            sync_samples.append(idx)

    # First pass to obtain exact moov length, then patch stco to exact mdat payload offset.
    moov_placeholder = _build_moov(
        sps, pps, sample_sizes, sync_samples, 0, width, height, timescale, sample_delta, sar
    )
    chunk_offset = len(ftyp) + len(moov_placeholder) + 8
    moov = _build_moov(
        sps, pps, sample_sizes, sync_samples, chunk_offset, width, height, timescale, sample_delta, sar
    )
    assert len(moov) == len(moov_placeholder)
    mdat = _box(b"mdat", bytes(mdat_body))
    return ftyp + moov + mdat


def _fps_to_timing(fps_str: str) -> tuple[int, int]:
    val = fps_str.strip()
    if val in ("59.94", "60000/1001"):
        return 60000, 1001
    if val in ("29.97", "30000/1001"):
        return 30000, 1001
    frac = Fraction(val).limit_denominator(10000)
    return int(frac.numerator) * 1000, int(frac.denominator) * 1000


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="SAR-aware Annex-B H.264 -> MP4 muxer")
    ap.add_argument("input", type=Path, help="Input Annex-B .h264 file")
    ap.add_argument("output", type=Path, help="Output .mp4 file")
    ap.add_argument("--std", required=True, choices=["ntsc", "pal"], help="Analog standard")
    ap.add_argument("--aspect", default="4:3", choices=["4:3", "16:9", "zoom"], help="Display aspect")
    ap.add_argument("--width", type=int, default=0, help="Frame width (default: 640)")
    ap.add_argument("--height", type=int, default=0, help="Frame height (default: 240 NTSC / 288 PAL)")
    ap.add_argument("--fps", default="", help="Override frame rate (e.g. 59.94 or 50)")
    args = ap.parse_args(argv)

    def_w, def_h, timescale, sample_delta = _DEFAULT_GEOM[args.std]
    width = args.width if args.width > 0 else def_w
    height = args.height if args.height > 0 else def_h
    if args.fps:
        timescale, sample_delta = _fps_to_timing(args.fps)

    sar = sar_for(args.std, args.aspect)
    raw = args.input.read_bytes()
    nals = split_annexb_nals(raw)
    sps, pps, aus, stats = group_access_units(nals)
    mp4 = build_mp4(sps, pps, aus, width, height, timescale, sample_delta, sar)
    args.output.write_bytes(mp4)
    print(
        f"muxed {args.output}: {stats['frames']} frames ({stats['keyframes']} keyframes), "
        f"dropped_leading={stats['dropped_leading']}, dropped_corrupt={stats['dropped_corrupt']}, "
        f"sar={sar[0]}:{sar[1]}, bytes={len(mp4)}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
