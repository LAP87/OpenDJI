#!/usr/bin/env python3
"""Host tests for the Pigeon `IM*H` reader (no vendor images, no device)."""
from __future__ import annotations

import contextlib
import io
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pigeon_unpack as pu  # noqa: E402

try:
    import cryptography  # noqa: F401

    HAS_AES = True
except ImportError:
    try:
        import Crypto  # noqa: F401

        HAS_AES = True
    except ImportError:
        HAS_AES = False

KEY = bytes.fromhex("00112233445566778899aabbccddeeff")
CONTENT_KEY = bytes.fromhex("ffeeddccbbaa99887766554433221100")


def _ecb_encrypt(key: bytes, data: bytes) -> bytes:
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

        enc = Cipher(algorithms.AES(key), modes.ECB()).encryptor()
        return enc.update(data) + enc.finalize()
    except ImportError:
        from Crypto.Cipher import AES

        return AES.new(key, AES.MODE_ECB).encrypt(data)


def build_container(chunks: list[tuple[str, bytes]], *, bad_cksum: bool = False) -> bytes:
    header_size = pu.HEADER_SIZE + pu.CHUNK_HEADER_SIZE * len(chunks)
    plain_stream = bytearray()
    table = bytearray()
    for i, (cid, pt) in enumerate(chunks):
        off = len(plain_stream)
        plain_stream += pt
        pad = (pu.CHUNK_PAD - len(pt) % pu.CHUNK_PAD) % pu.CHUNK_PAD
        plain_stream += b"\0" * pad
        table += struct.pack("<4sIIIQ", cid.encode(), off, len(pt), 0, 0x1000 + i * 0x100) + b"\0" * 8
    payload = pu._aes_ctr_decrypt(CONTENT_KEY, bytes(plain_stream))
    header = bytearray(pu.HEADER_SIZE)
    header[0:4] = pu.MAGIC
    struct.pack_into("<III", header, 4, 2, header_size + 256 + len(payload), 0)
    struct.pack_into("<IIII", header, 16, header_size, 256, len(payload), header_size + 256 + len(payload))
    header[32:36] = bytes([0, 0, 0, 0])
    struct.pack_into("<I", header, 36, 3)
    header[40:44] = b"PRAK"
    header[44:48] = b"TBIE"
    header[48:64] = _ecb_encrypt(KEY, CONTENT_KEY)
    header[64:96] = b"synthetic".ljust(32, b"\0")
    header[96:100] = b"TEST"
    struct.pack_into("<III", header, 100, 1, 0, 0)
    cksum = sum(pu._sum32(pt) for _, pt in chunks) & 0xFFFFFFFF
    if bad_cksum:
        cksum ^= 0xFFFFFFFF
    struct.pack_into("<II", header, 152, cksum, len(chunks))
    return bytes(header) + bytes(table) + b"\0" * 256 + payload


@unittest.skipUnless(HAS_AES, "AES backend not installed")
class PigeonReaderTests(unittest.TestCase):
    def test_selftest(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(pu.main(["selftest"]), 0)

    def test_continuous_stream(self):
        chunks = [("AAAA", b"hello " * 10), ("BBBB", b"world!" * 7)]
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "synthetic.img"
            p.write_bytes(build_container(chunks))
            c = pu.parse_container(p)
            self.assertEqual([x.id for x in c.chunks], ["AAAA", "BBBB"])
            plain = pu.decrypt_container(c, KEY)
            self.assertEqual(plain, {cid: pt for cid, pt in chunks})

    def test_bootarea_wrapper(self):
        blob = build_container([("BLLK", b"lk" * 100), ("BLFA", b"fa" * 20)])
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "bootarea.img"
            p.write_bytes(b"\0" * 0x400 + blob)
            c = pu.parse_container(p)
            self.assertEqual(c.base_offset, 0x400)
            self.assertEqual([x.id for x in c.chunks], ["BLLK", "BLFA"])
            plain = pu.decrypt_container(c, KEY)
            self.assertEqual(plain["BLLK"], b"lk" * 100)
            self.assertEqual(plain["BLFA"], b"fa" * 20)

    def test_plain_cksum_mismatch_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "bad.img"
            p.write_bytes(build_container([("AAAA", b"hello")], bad_cksum=True))
            c = pu.parse_container(p)
            with self.assertRaises(ValueError):
                pu.decrypt_container(c, KEY)

    def test_list_is_keyless(self):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "synthetic.img"
            p.write_bytes(build_container([("AAAA", b"hello")]))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(pu.main(["list", str(p)]), 0)
            self.assertIn("AAAA", out.getvalue())
            self.assertIn("PRAK", out.getvalue())


if __name__ == "__main__":
    unittest.main()
