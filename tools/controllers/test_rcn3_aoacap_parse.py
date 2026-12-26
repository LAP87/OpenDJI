import importlib.util
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "duml"))
from duml.frame import Frame as DumlFrame, encode  # noqa: E402

spec = importlib.util.spec_from_file_location(
    "rcn3_aoacap_parse", Path(__file__).with_name("rcn3_aoacap_parse.py"))
mod = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = mod
spec.loader.exec_module(mod)


def wrap(duml: bytes) -> bytes:
    return b"\x55\xcc\x49\x57" + len(duml).to_bytes(4, "little") + duml


def test_parse_old_new_and_coalesced():
    f1 = encode(DumlFrame(0x02, 0x0E, 0xD588, 0x00, 0x00, 0x00, b""))
    f2 = encode(DumlFrame(0x0E, 0xCE, 0x001D, 0x80, 0x07, 0x19, b"\x00SE\x00"))
    old = f"W 21 {wrap(f1).hex(' ')}\n"
    new = f"123456789 R 25 {wrap(f1).hex(' ')}\n"
    coalesced = f"999 W {len(wrap(f2))*2} {(wrap(f2)+wrap(f2)).hex(' ')}\n"
    stale = f"1000 W 10240 {wrap(f1).hex(' ')}\n"
    frames = mod.parse_lines(old + new + coalesced + stale)
    assert len(frames) == 5
    assert frames[0].ts is None and frames[0].route == (0x02, 0x0E, 0, 0, 0)
    assert frames[1].ts == 123456789
    assert frames[2].payload == b"\x00SE\x00"
    assert frames[3].payload == b"\x00SE\x00"
    assert frames[4].stale and frames[4].direction == "W"


def test_rejects_bad_crc():
    f = bytearray(encode(DumlFrame(0x06, 0x02, 0, 0, 6, 5, b"\x00")))
    f[-1] ^= 0xFF
    assert mod.parse_lines(f"W 21 {wrap(bytes(f)).hex(' ')}\n") == []
