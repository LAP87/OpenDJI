"""Verify the chart PNG and feed its pixels to the real placement checker."""

import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import g2_placement_chart as chart


class TestPlacementChart(unittest.TestCase):
    def test_png(self):
        png = chart.chart_png()
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        offset = 8
        chunks = {}
        while offset < len(png):
            size, kind = struct.unpack_from(">I4s", png, offset)
            data = png[offset + 8:offset + 8 + size]
            offset += 12 + size
            self.assertEqual(png[offset - 4:offset], struct.pack(">I", zlib.crc32(kind + data)))
            chunks[kind] = data
        self.assertEqual(list(chunks), [b"IHDR", b"IDAT", b"IEND"])
        self.assertEqual(struct.unpack(">IIBBBBB", chunks[b"IHDR"]), (1920, 1080, 8, 0, 0, 0, 0))
        rows = zlib.decompress(chunks[b"IDAT"])
        self.assertEqual(len(rows), 1080 * 1921)
        for y in range(1080):
            row = chart.chart_row(y)
            self.assertEqual(rows[y * 1921:(y + 1) * 1921], b"\0" + row)
            # Keep the target above g2_canvas_mon's dark and mean thresholds.
            self.assertGreaterEqual(min(row), 24)
            self.assertGreaterEqual(sum(row), 118 * 1920)

    @unittest.skipUnless(shutil.which("cc"), "host C compiler required")
    def test_placement(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "placement"
            subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            str(HERE / "test_g2_placement_chart.c"), "-o", str(exe)], check=True)
            rows = [chart.chart_row(y) for y in range(1080)]
            subprocess.run([str(exe)], input=b"".join(rows), check=True)
            # A centered 90% crop mixes adjacent columns in the monitor bins.
            xs = [96 + x * 9 // 10 for x in range(1920)]
            cropped = [bytes(row[x] for x in xs) for row in rows]
            pixels = b"".join(cropped[54 + y * 9 // 10] for y in range(1080))
            subprocess.run([str(exe)], input=pixels, check=True)


if __name__ == "__main__":
    unittest.main()
