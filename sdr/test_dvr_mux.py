#!/usr/bin/env python3
"""Unit tests for the pure-stdlib SAR-aware Annex-B H.264 -> MP4 muxer."""

from __future__ import annotations

import json
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

import dvr_mux


def _iter_boxes(data: bytes, start: int = 0, end: int | None = None):
    if end is None:
        end = len(data)
    pos = start
    while pos + 8 <= end:
        size, fourcc = struct.unpack_from(">I4s", data, pos)
        if size < 8 or pos + size > end:
            raise AssertionError(f"Invalid box {fourcc!r} size={size} at {pos}")
        yield fourcc, pos, pos + 8, pos + size
        pos += size
    assert pos == end, f"Trailing bytes in container: {pos} != {end}"


def _find_box(data: bytes, target: bytes, start: int = 0, end: int | None = None):
    for fourcc, bstart, pstart, bend in _iter_boxes(data, start, end):
        if fourcc == target:
            return bstart, pstart, bend
    raise AssertionError(f"Box {target!r} not found")


class DvrMuxTests(unittest.TestCase):
    def test_sar_table_matches_contract(self) -> None:
        expected = {
            ("ntsc", "4:3"): (1, 2),
            ("ntsc", "16:9"): (2, 3),
            ("ntsc", "zoom"): (1, 1),
            ("pal", "4:3"): (3, 5),
            ("pal", "16:9"): (4, 5),
            ("pal", "zoom"): (1, 1),
        }
        for (std, aspect), want in expected.items():
            self.assertEqual(dvr_mux.sar_for(std, aspect), want)

    def test_sanitization_drops_leading_and_corrupt_nals(self) -> None:
        sps = bytes([0x67, 0x42, 0x00, 0x1E, 0xAB])
        pps = bytes([0x68, 0xCE, 0x3C, 0x80])
        p_lead = bytes([0x41, 0x9A, 0x24])
        bad_fzb = bytes([0xE5, 0x88, 0x84])
        idr = bytes([0x65, 0x88, 0x84, 0x00])
        p_ok = bytes([0x41, 0x9A, 0x25])
        stream = b"".join(
            b"\x00\x00\x00\x01" + n for n in (p_lead, bad_fzb, sps, pps, idr, p_ok)
        )
        nals = dvr_mux.split_annexb_nals(stream)
        got_sps, got_pps, aus, stats = dvr_mux.group_access_units(nals)
        self.assertEqual(got_sps, sps)
        self.assertEqual(got_pps, pps)
        self.assertEqual(len(aus), 2)
        self.assertEqual(stats["dropped_leading"], 1)
        self.assertEqual(stats["dropped_corrupt"], 1)
        self.assertEqual(stats["frames"], 2)
        self.assertEqual(stats["keyframes"], 1)

        mp4 = dvr_mux.build_mp4(got_sps, got_pps, aus, 640, 240, 60000, 1001, (1, 2))
        _, ftyp_p, ftyp_e = _find_box(mp4, b"ftyp")
        self.assertEqual(mp4[ftyp_p:ftyp_p + 4], b"isom")
        self.assertTrue(ftyp_e > ftyp_p)

        _, moov_p, moov_e = _find_box(mp4, b"moov")
        _, mdat_p, _ = _find_box(mp4, b"mdat")

        _, trak_p, trak_e = _find_box(mp4, b"trak", moov_p, moov_e)
        _, mdia_p, mdia_e = _find_box(mp4, b"mdia", trak_p, trak_e)
        _, minf_p, minf_e = _find_box(mp4, b"minf", mdia_p, mdia_e)
        _, stbl_p, stbl_e = _find_box(mp4, b"stbl", minf_p, minf_e)

        _, stco_p, _ = _find_box(mp4, b"stco", stbl_p, stbl_e)
        entry_count, chunk_off = struct.unpack_from(">II", mp4, stco_p + 4)
        self.assertEqual(entry_count, 1)
        self.assertEqual(chunk_off, mdat_p)

        _, stsd_p, stsd_e = _find_box(mp4, b"stsd", stbl_p, stbl_e)
        _, avc1_p, avc1_e = _find_box(mp4, b"avc1", stsd_p + 8, stsd_e)
        _find_box(mp4, b"avcC", avc1_p + 78, avc1_e)
        _, pasp_p, _ = _find_box(mp4, b"pasp", avc1_p + 78, avc1_e)
        self.assertEqual(struct.unpack_from(">II", mp4, pasp_p), (1, 2))

    @unittest.skipUnless(
        shutil.which("ffmpeg") and shutil.which("ffprobe"),
        "ffmpeg/ffprobe not installed",
    )
    def test_ffmpeg_roundtrip_and_ffprobe_sar(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            h264 = Path(td) / "src.h264"
            dirty = Path(td) / "dirty.h264"
            out_mp4 = Path(td) / "out.mp4"

            subprocess.run(
                [
                    "ffmpeg",
                    "-v",
                    "error",
                    "-f",
                    "lavfi",
                    "-i",
                    "testsrc=size=640x240:rate=60000/1001:duration=0.25",
                    "-frames:v",
                    "12",
                    "-c:v",
                    "libx264",
                    "-profile:v",
                    "baseline",
                    "-pix_fmt",
                    "yuv420p",
                    "-f",
                    "h264",
                    str(h264),
                ],
                check=True,
            )
            # Prepend a non-IDR slice and a bad forbidden_zero_bit NAL to test sanitization.
            garbage = b"\x00\x00\x00\x01\x41\x9a\x24\x00\x00\x00\x01\xe5\x88\x84"
            dirty.write_bytes(garbage + h264.read_bytes())

            rc = dvr_mux.main([str(dirty), str(out_mp4), "--std", "ntsc", "--aspect", "4:3"])
            self.assertEqual(rc, 0)

            probe = subprocess.run(
                [
                    "ffprobe",
                    "-v",
                    "error",
                    "-select_streams",
                    "v:0",
                    "-show_streams",
                    "-of",
                    "json",
                    str(out_mp4),
                ],
                check=True,
                capture_output=True,
                text=True,
            )
            info = json.loads(probe.stdout)["streams"][0]
            self.assertEqual(info["codec_name"], "h264")
            self.assertEqual(info["width"], 640)
            self.assertEqual(info["height"], 240)
            self.assertEqual(info["sample_aspect_ratio"], "1:2")
            self.assertEqual(info["display_aspect_ratio"], "4:3")
            self.assertGreaterEqual(int(info["nb_frames"]), 12)

            # Decode entire stream with zero errors.
            subprocess.run(
                ["ffmpeg", "-v", "error", "-i", str(out_mp4), "-f", "null", "-"],
                check=True,
            )


if __name__ == "__main__":
    unittest.main()
