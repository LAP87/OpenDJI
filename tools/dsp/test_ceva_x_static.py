"""Host tests for tools/dsp/ceva_x_static.py.

Run from the repository root:

    python3 -m unittest discover -s tools/dsp -p 'test_*.py' -v

Synthetic tests need no external SDK. Real-image integration tests run only
when ``CEVAX_SDK``, ``OPENDJI_SAFE_ROOT`` and (for the N3 za530_lite image)
``OPENDJI_ARCHIVE_ARTIFACTS`` are set and the files are present.
"""
from __future__ import annotations

import os
import struct
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ceva_x_static as cx  # noqa: E402


class StubBackend:
    def __init__(self, table=None, fixed_set=()):
        self.table = table or {}
        self.fixed_set = set(fixed_set)

    def decode(self, cells, i=0, pc=0):
        for n in (4, 3, 2, 1):
            key = tuple(cells[i : i + n])
            value = self.table.get(key)
            if value is not None:
                return value, n
        return ".cells %04X" % cells[i], 1


class HelperTests(unittest.TestCase):
    def test_line_reversal(self):
        memory = list(range(1, 9))
        blob = struct.pack("<8H", *memory)
        self.assertEqual(cx.logical_cells(blob), list(reversed(memory)))

    def test_extension_families_and_cells(self):
        self.assertTrue(cx.is_three_cell_extension_family("VB.vadd16{8op} vi1[0],vi2[0],vi0[0]"))
        self.assertTrue(cx.is_three_cell_extension_family("|| LS0.vstdw{8dw} vi8[0],(r0)"))
        self.assertFalse(cx.is_three_cell_extension_family("LS0.ld{dw} (r0),a1"))
        self.assertTrue(cx.matches_three_cell_extension("VB.vxor{8op} vi0[0],vi1[0],vi2[0]", 0x3808))
        self.assertFalse(cx.matches_three_cell_extension("VB.vxor{8op} vi0[0],vi1[0],vi2[0]", 0x3801))
        for cell in (0x3E00, 0x3E01, 0x3E02, 0x3E03):
            self.assertTrue(cx.matches_three_cell_extension("LS0.vstdw{8dw} vi8[0],(r0)", cell))
        self.assertFalse(cx.matches_three_cell_extension("LS0.vstdw{8dw} vi8[0],(r0)", 0x3E04))

    def test_parallel_vector_requires_absent_extension_cell(self):
        # FFE4 403E: clearing bit 14 decodes as 2-cell VB.vadd16. The next cell
        # E751 is not the documented 0x3808 extension, so promote 2-cell.
        cells = [0xFFE4, 0x403E, 0xE751, 0x4020, 0x3CA0, 0x3CA0, 0x3CA0, 0x3CA0]
        backend = StubBackend(
            table={
                (0xBFE4, 0x403E): "VB.vadd16{8op} vi1[0],vi2[0],vi0[0]",
            }
        )
        _, starts, _ = cx.slot_layout(cells)
        match = cx.match_parallel_vector_form(cells, 0, 0, backend, starts)
        self.assertEqual(match, ("|| VB.vadd16{8op} vi1[0],vi2[0],vi0[0]", 2))

        # If 3808 follows, the 3-cell SDK form could apply and must not be
        # reclassified by this rule.
        cells3 = [0xFFE4, 0x403E, 0x3808, 0xE751, 0x3CA0, 0x3CA0, 0x3CA0, 0x3CA0]
        _, starts3, _ = cx.slot_layout(cells3)
        self.assertIsNone(cx.match_parallel_vector_form(cells3, 0, 0, backend, starts3))

        # Same for vstdw extension cells 3E00..3E03.
        cells_vst = [0xC7C1, 0x4000, 0x3E01, 0x0276, 0x3CA0, 0x3CA0, 0x3CA0, 0x3CA0]
        backend_vst = StubBackend(
            table={(0x87C1, 0x4000): "LS0.vstdw{8dw} vi8[0],(r0)"}
        )
        _, starts_vst, _ = cx.slot_layout(cells_vst)
        self.assertIsNone(cx.match_parallel_vector_form(cells_vst, 0, 0, backend_vst, starts_vst))

    def test_parallel_vector_decode_stream_and_rules_tiers(self):
        cells = [0xFFE4, 0x403E, 0xE751, 0x4020, 0x3CA0, 0x3CA0, 0x3CA0, 0x3CA0]
        backend = StubBackend(
            table={
                (0xBFE4, 0x403E): "VB.vadd16{8op} vi1[0],vi2[0],vi0[0]",
                (0x3CA0,): "nop",
            }
        )
        audit = cx.decode_stream(cells, 0, backend, rules="audit")
        self.assertEqual(audit[0][3], "parallel_vector_form")
        self.assertEqual(audit[0][2], "|| VB.vadd16{8op} vi1[0],vi2[0],vi0[0]")
        self.assertEqual(list(audit[0][1]), [0xFFE4, 0x403E])
        deep2 = cx.decode_stream(cells, 0, backend, rules="deep2")
        self.assertEqual([entry[3] for entry in deep2[:2]], ["unknown", "unknown"])

    def test_parallel_fixed_and_packet_metadata(self):
        cells = [0xC7C1, 0x4000, 0x3D0C, 0x3CA0, 0x0000]
        # C7C1 needs the vstdw stub to clear bit 14; reuse a fixed entry check.
        backend_vst = StubBackend(
            table={
                (0x87C1, 0x4000): "LS0.vstdw{8dw} vi8[0],(r0)",
                (0x3CA0,): "nop",
            },
            fixed_set={(0x87C1, 0x4000)},
        )
        entries = cx.decode_stream(cells, 0, backend_vst, rules="audit")
        self.assertEqual(entries[0][3], "parallel_fixed")
        self.assertEqual(entries[1][3], "packet_header")
        self.assertEqual(entries[1][2], ".packet slots=6,cross=0")

    def test_container_parser(self):
        payload = struct.pack("<4H", 0x3CA0, 0x3CA0, 0x3CA0, 0x3CA0)
        blob = (
            struct.pack("<8I", 1, len(payload), 0, 0, 0, 0, 0, 0)
            + payload
            + struct.pack("<8I", 0, 0, 0, 0, 0, 0, 0, 0)
        )
        records, consumed, errors = cx.parse_record_container(blob)
        self.assertEqual(errors, [])
        self.assertEqual(consumed, len(blob))
        self.assertEqual([record["type"] for record in records], [1, 0])
        self.assertEqual(records[0]["payload"], payload)


_SDK = Path(os.environ["CEVAX_SDK"]) if os.environ.get("CEVAX_SDK") else None
_SAFE = Path(os.environ["OPENDJI_SAFE_ROOT"]) if os.environ.get("OPENDJI_SAFE_ROOT") else None
_ARCHIVE = (
    Path(os.environ["OPENDJI_ARCHIVE_ARTIFACTS"])
    if os.environ.get("OPENDJI_ARCHIVE_ARTIFACTS")
    else None
)


@unittest.skipUnless(
    _SDK is not None and _SAFE is not None and _ARCHIVE is not None,
    "set CEVAX_SDK, OPENDJI_SAFE_ROOT and OPENDJI_ARCHIVE_ARTIFACTS for integration tests",
)
class IntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.backend = cx.load_backend(str(_SDK))
        cls.variants = {
            "za530_lite": _ARCHIVE / "sparrow2-plaintext" / "dsp_bllk.bin",
            "root": _SAFE / "zv300/gap_run/plaintext/p5/root/dsp_BLLK.bin",
            "wa020": _SAFE / "zv300/gap_run/plaintext/p5/wa020/dsp_BLLK.bin",
            "wa520": _SAFE / "zv300/gap_run/plaintext/p5/wa520/dsp_BLLK.bin",
            "wa521": _SAFE / "zv300/gap_run/plaintext/p5/wa521/dsp_BLLK.bin",
            "wa530": _SAFE / "zv300/gap_run/plaintext/p5/wa530/dsp_BLLK.bin",
            "za530_pro": _SAFE / "zv300/gap_run/plaintext/p5/za530_pro/dsp_BLLK.bin",
        }

    def test_n3_aggregate_counts(self):
        if not all(path.is_file() for path in self.variants.values()):
            self.skipTest("N3 variant plaintexts not present under the configured roots")
        totals = {
            "cells": 0,
            "recognized_instruction_entries": 0,
            "recognized_instruction_cells": 0,
            "metadata_cells": 0,
            "unknown_cells": 0,
            "parallel_vector_form": 0,
            "sdk_entries": 0,
        }
        for name, path in self.variants.items():
            blob = path.read_bytes()
            stats, _ = cx.decode_container(blob, self.backend, rules="audit")
            old_stats, _ = cx.decode_container(blob, self.backend, rules="deep2")
            for key in (
                "cells",
                "recognized_instruction_entries",
                "recognized_instruction_cells",
                "metadata_cells",
                "unknown_cells",
            ):
                totals[key] += stats[key]
            totals["parallel_vector_form"] += stats["tags"].get("parallel_vector_form", 0)
            totals["sdk_entries"] += stats["tags"].get("sdk", 0)
            self.assertEqual(stats["tags"].get("parallel_vector_form"), 8, name)
            self.assertEqual(stats["tags"].get("sdk", 0), old_stats["tags"].get("sdk", 0) - 1, name)
            self.assertEqual(
                stats["recognized_instruction_entries"],
                old_stats["recognized_instruction_entries"] + 7,
                name,
            )
        self.assertEqual(totals["cells"], 592688)
        self.assertEqual(totals["recognized_instruction_entries"], 146894)
        self.assertEqual(totals["recognized_instruction_cells"], 248232)
        self.assertEqual(totals["metadata_cells"], 11007)
        self.assertEqual(totals["unknown_cells"], 333449)
        self.assertEqual(totals["parallel_vector_form"], 56)
        self.assertEqual(totals["sdk_entries"], 141989)


if __name__ == "__main__":
    unittest.main()
