#!/usr/bin/env python3
"""Generate a static grayscale target for the G2 canvas placement check.

Print in landscape or display full-screen. Fill the camera view with the
pattern, keep it still and check disp_valid_min on the live receiver.
"""

import argparse
import math
import struct
import zlib
from pathlib import Path

WIDTH, HEIGHT = 1920, 1080


def chart_row(y: int) -> bytes:
    # Each 120-pixel column maps to one 40-pixel monitor bin at 640x360.
    # Vary both period and phase so a shift cannot match a repeated stripe.
    # Opposite halves have complementary levels to keep every row bright.
    t = y / 3
    levels = [
        round(61 * math.sin((0.18 + 0.027 * i) * t + 2.4 * i)
              + 26 * math.cos((0.13 - 0.009 * i) * t - i))
        for i in range(8)
    ]
    row = bytearray()
    for sign in (1, -1):
        for level in levels:
            row.extend(bytes([148 + sign * level]) * (WIDTH // 16))

    # Four corner brackets and a central cross for framing and focus.
    margin = min(y, HEIGHT - 1 - y)
    if 24 <= margin < 96:
        end = 96 if margin < 33 else 33
        row[24:end] = row[WIDTH - end:WIDTH - 24] = bytes([255]) * (end - 24)
    dy = abs(y - HEIGHT // 2)
    if dy <= 48:
        for radius, level in ((6, 32), (3, 255)):
            half = 48 if dy <= radius else radius
            row[WIDTH // 2 - half:WIDTH // 2 + half] = bytes([level]) * (2 * half)
    return bytes(row)


def chunk(kind: bytes, data: bytes) -> bytes:
    return (struct.pack(">I", len(data)) + kind + data
            + struct.pack(">I", zlib.crc32(kind + data)))


def chart_png() -> bytes:
    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 0, 0, 0, 0)
    rows = b"".join(b"\0" + chart_row(y) for y in range(HEIGHT))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="destination PNG file")
    args = parser.parse_args()
    args.output.write_bytes(chart_png())


if __name__ == "__main__":
    main()
