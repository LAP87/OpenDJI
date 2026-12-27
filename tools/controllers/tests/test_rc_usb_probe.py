"""Host-side tests for rc_usb_probe. No device or pyusb needed.

The fake device mimics pyusb's ``Device.read`` signature exactly:
``read(self, endpoint, size_or_buffer, timeout=None)`` with no ``**kwargs``.
A call with an invalid keyword — such as the old ``timeout_ms=250`` — therefore
raises ``TypeError`` at argument-binding time, exactly like real pyusb 1.x.
The probe's read loops catch ``Exception`` and continue, so that TypeError was
silently swallowed and every read mode reported device silence while capturing
zero data (review finding: rc-motion3-fpvctl.md section 2.1, cross-exam
x-rcprobe.md). These tests fail against that version and pass once the reads
use the correct ``timeout=`` keyword.
"""
import io
import os
import sys
import tempfile
import types
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(TOOLS, "controllers"))
sys.path.insert(0, os.path.join(TOOLS, "duml"))

import rc_usb_probe as probe  # noqa: E402
from duml.frame import Frame, encode  # noqa: E402

EP_IN = 0x81


class FakeDevice:
    """Signature-faithful pyusb Device.read double; records every call.

    Deliberately declares no ``**kwargs``: pyusb 1.x ``Device.read`` does not
    either, so an unexpected keyword raises TypeError before the body runs.
    Once the scripted chunks are exhausted, reads raise TimeoutError to
    simulate a pyusb read timeout (no more data from the device).
    """

    def __init__(self, chunks=()):
        self.chunks = list(chunks)
        self.read_calls = []

    def read(self, endpoint, size_or_buffer, timeout=None):
        self.read_calls.append(
            {"endpoint": endpoint, "size": size_or_buffer, "timeout": timeout}
        )
        if not self.chunks:
            raise TimeoutError("simulated pyusb read timeout")
        return self.chunks.pop(0)


def make_frame(cmd_set=0x00, cmd_id=0x01, payload=b""):
    return encode(
        Frame(
            sender=0x0D,
            receiver=0x0A,
            seq=0x1234,
            cmd_type=0x40,
            cmd_set=cmd_set,
            cmd_id=cmd_id,
            payload=payload,
        )
    )


class ReadForTests(unittest.TestCase):
    def test_captures_and_decodes_frames(self):
        dev = FakeDevice([make_frame(cmd_set=0x00, cmd_id=0x01)])
        frames = probe.read_for(dev, EP_IN, seconds=0.05, quiet=True)
        self.assertEqual(len(frames), 1)
        self.assertEqual((frames[0].cmd_set, frames[0].cmd_id), (0x00, 0x01))

    def test_reads_use_the_pyusb_timeout_kwarg(self):
        dev = FakeDevice([b"\x55\x01"])
        probe.read_for(dev, EP_IN, seconds=0.02, quiet=True)
        # With the old timeout_ms= kwarg the strict signature above rejects
        # the call at binding time, no call is recorded and this fails.
        self.assertTrue(dev.read_calls)
        for call in dev.read_calls:
            self.assertEqual(call["endpoint"], EP_IN)
            self.assertEqual(call["timeout"], 250)

    def test_writes_raw_chunks_to_sink(self):
        dev = FakeDevice([b"\xde\xad\xbe\xef"])
        sink = io.StringIO()
        probe.read_for(dev, EP_IN, seconds=0.02, sink=sink, quiet=True)
        self.assertIn("deadbeef", sink.getvalue())


class CmdRawTests(unittest.TestCase):
    def test_cmd_raw_writes_captured_bytes(self):
        payload = bytes(range(16))
        dev = FakeDevice([payload])
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "capture.bin")
            args = types.SimpleNamespace(
                pid=None, iface=None, timeout=1000, seconds=0.02, out=out
            )
            with mock.patch.object(
                probe, "open_device", return_value=(dev, 0, 0x02, EP_IN)
            ):
                rc = probe.cmd_raw(args)
            self.assertEqual(rc, 0)
            with open(out, "rb") as fh:
                self.assertEqual(fh.read(), payload)
            with open(os.path.join(tmp, "capture.jsonl"), encoding="utf-8") as fh:
                self.assertIn('"len": 16', fh.read())
        self.assertTrue(dev.read_calls)
        for call in dev.read_calls:
            self.assertEqual(call["timeout"], 250)


if __name__ == "__main__":
    unittest.main()
