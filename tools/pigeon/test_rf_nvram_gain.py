#!/usr/bin/env python3
"""Unit tests for tools/pigeon/pigeon_rf_nvram_gain.py (synthetic data only)."""

from __future__ import annotations

import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import pigeon_rf_nvram_gain as rng


def _make_synthetic_rf_nvram() -> bytes:
    data = bytearray(rng.RF_NVRAM_SIZE)
    data[:4] = rng.RF_NVRAM_MAGIC
    data[-16:-12] = rng.RF_NVRAM_MAGIC
    for group, off in rng.ladder_offsets():
        base = 0x10 if group == "A" else 0x20
        struct.pack_into(f"<{rng.LADDER_ROWS}I", data, off, *[base + i for i in range(rng.LADDER_ROWS)])
    crc = rng.crc16(data[rng.CRC_START:rng.CRC_OFFSET])
    struct.pack_into("<H", data, rng.CRC_OFFSET, crc)
    return bytes(data)


class TestRfNvramGain(unittest.TestCase):
    def test_validate_synthetic_and_reject_bad_bytes(self) -> None:
        data = _make_synthetic_rf_nvram()
        info = rng.validate(data)
        self.assertEqual(info["ladders_a"], 6)
        self.assertEqual(info["ladders_b"], 30)

        bad_crc = bytearray(data)
        bad_crc[rng.CRC_OFFSET] ^= 0xFF
        with self.assertRaisesRegex(ValueError, "checksum"):
            rng.validate(bytes(bad_crc))

        with self.assertRaisesRegex(ValueError, "size"):
            rng.validate(data[:-1])

        bad_magic = bytearray(data)
        bad_magic[0] = 0
        with self.assertRaisesRegex(ValueError, "SDRH"):
            rng.validate(bytes(bad_magic))

    def test_flat_gain_rewrites_all_ladders_and_keeps_trailers(self) -> None:
        data = _make_synthetic_rf_nvram()
        patched, info = rng.fixed_gain(data, -50)
        self.assertEqual(info["rewritten_ladders"], 36)
        self.assertEqual(info["row"], 15)
        self.assertEqual(info["base_a"], 0x10 + 15)
        self.assertEqual(info["base_b"], 0x20 + 15)
        self.assertEqual(rng.validate(patched)["stored_crc"], info["crc"])
        # Input is untouched and every ladder row holds the chosen gain word.
        self.assertEqual(data, _make_synthetic_rf_nvram())
        for group, off in rng.ladder_offsets():
            words = struct.unpack_from(f"<{rng.LADDER_ROWS}I", patched, off)
            want = 0x10 + 15 if group == "A" else 0x20 + 15
            self.assertEqual(words, (want,) * rng.LADDER_ROWS)
            self.assertEqual(patched[off + rng.LADDER_BYTES:off + rng.LADDER_STRIDE],
                             data[off + rng.LADDER_BYTES:off + rng.LADDER_STRIDE])
        # Re-applying the same gain is idempotent.
        again, info2 = rng.fixed_gain(patched, -50)
        self.assertEqual(again, patched)
        self.assertEqual(info2["changed_bytes"], 0)

    def test_split_edge_sets_high_rows(self) -> None:
        data = _make_synthetic_rf_nvram()
        patched, info = rng.fixed_gain(data, -50, edge=-40, edge_level=-70)
        self.assertEqual(info["row"], 15)
        self.assertEqual(info["edge_row"], 20)
        self.assertEqual(info["base_a"], 0x10 + 15)
        self.assertEqual(info["edge_a"], 0x10 + 5)
        self.assertEqual(info["base_b"], 0x20 + 15)
        self.assertEqual(info["edge_b"], 0x20 + 5)
        for group, off in rng.ladder_offsets():
            words = struct.unpack_from(f"<{rng.LADDER_ROWS}I", patched, off)
            base = 0x10 if group == "A" else 0x20
            self.assertEqual(list(words[:20]), [base + 15] * 20)
            self.assertEqual(list(words[20:]), [base + 5] * 25)

    def test_rejects_invalid_levels_and_partial_edge(self) -> None:
        data = _make_synthetic_rf_nvram()
        for kwargs in (
            {"level": -49},
            {"level": 10},
            {"level": -82},
            {"level": -50, "edge": -40},
            {"level": -50, "edge": -39, "edge_level": -70},
            {"level": -50, "edge": -40, "edge_level": -71},
        ):
            with self.subTest(kwargs=kwargs):
                with self.assertRaises(ValueError):
                    rng.fixed_gain(data, **kwargs)

    def test_cli_writes_output(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            src = tmp / "stock.bin"
            dst = tmp / "fixed.bin"
            src.write_bytes(_make_synthetic_rf_nvram())
            res = subprocess.run(
                [sys.executable, str(_THIS_DIR / "pigeon_rf_nvram_gain.py"),
                 str(src), str(dst), "--level", "-50", "--edge", "-40", "--edge-level", "-70"],
                text=True, capture_output=True,
            )
            self.assertEqual(res.returncode, 0, res.stderr + res.stdout)
            self.assertIn("36 ladders (6 A + 30 B)", res.stdout)
            self.assertEqual(res.stdout.count("wrote "), 1)
            self.assertEqual(dst.read_bytes(), rng.fixed_gain(src.read_bytes(), -50, -40, -70)[0])


if __name__ == "__main__":
    unittest.main()
