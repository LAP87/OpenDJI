import struct
import unittest

import g2_headtrack as ht


class DussEventTests(unittest.TestCase):
    def test_header_layout_and_roundtrip(self):
        ev = ht.build_glass_imu_status_event(12, -34, 1, seq=0x1234, attrib=0x40)
        raw = ev.to_bytes()
        self.assertEqual(len(raw), ht.DUSS_HEADER_SIZE + 5)
        # msg_id at +0, dst_machine +4, dst_host +6, attrib +8, seq +0x0c, len +0x10.
        self.assertEqual(struct.unpack_from("<I", raw, 0)[0], 0x00150002)
        self.assertEqual(struct.unpack_from("<H", raw, 4)[0], 0)
        self.assertEqual(struct.unpack_from("<H", raw, 6)[0], 0x1C01)
        self.assertEqual(struct.unpack_from("<H", raw, 8)[0], 0x40)
        self.assertEqual(struct.unpack_from("<H", raw, 0x0C)[0], 0x1234)
        self.assertEqual(struct.unpack_from("<I", raw, 0x10)[0], 5)
        self.assertEqual(ev, ht.DussEvent.from_bytes(raw))

    def test_rejects_truncated_and_length_mismatch(self):
        with self.assertRaises(ht.DecodeError):
            ht.DussEvent.from_bytes(b"\x00" * 10)
        ev = ht.build_glass_imu_status_event(1, 2, 1).to_bytes()
        with self.assertRaises(ht.DecodeError):
            ht.DussEvent.from_bytes(ev[:-1])
        with self.assertRaises(ht.DecodeError):
            ht.DussEvent.from_bytes(ev + b"\x00")


class PayloadTests(unittest.TestCase):
    def test_imu_status_signed_values(self):
        status = ht.GlassImuStatus(yaw=-123, pitch=456, mode=2)
        raw = status.to_bytes()
        self.assertEqual(len(raw), 5)
        # Little-endian int16 yaw, int16 pitch, uint8 mode.
        self.assertEqual(raw, struct.pack("<hhB", -123, 456, 2))
        self.assertEqual(ht.GlassImuStatus.from_bytes(raw), status)
        self.assertTrue(status.mode_valid)

    def test_imu_status_mode_validation(self):
        self.assertFalse(ht.GlassImuStatus(0, 0, 0).mode_valid)
        self.assertFalse(ht.GlassImuStatus(0, 0, 3).mode_valid)
        self.assertTrue(ht.GlassImuStatus(0, 0, 1).mode_valid)
        self.assertTrue(ht.GlassImuStatus(0, 0, 2).mode_valid)

    def test_imu_status_range_checks(self):
        with self.assertRaises(ValueError):
            ht.GlassImuStatus(0x8000, 0, 1).to_bytes()
        with self.assertRaises(ValueError):
            ht.GlassImuStatus(0, -0x8001, 1).to_bytes()

    def test_condition_payload(self):
        ev = ht.build_head_track_condition(True)
        self.assertEqual(ev.msg_id, 0x00150008)
        self.assertEqual(ev.dst_host, 0x1902)
        self.assertEqual(ev.attrib, 0x0040)
        self.assertEqual(ev.payload, b"\x02\x01")
        off = ht.build_head_track_condition(False)
        self.assertEqual(off.payload, b"\x02\x00")
        # With a seq the message carries 0x40 | 0x1000.
        seq = ht.build_head_track_condition(True, seq=7)
        self.assertEqual(seq.attrib, 0x1040)
        self.assertEqual(seq.seq, 7)


class StaticForwardingTests(unittest.TestCase):
    def test_forward_matches_sys_imu_ctrl_sched_task(self):
        ev = ht.build_glass_imu_status_event(10, -20, 1)
        out = ht.forward_glass_imu_status(ev)
        self.assertIsNotNone(out)
        self.assertEqual(out.msg_id, 0x0004000A)
        self.assertEqual(out.dst_host, 0x0400)
        self.assertEqual(out.attrib, 0)
        self.assertEqual(len(out.payload), 12)
        self.assertEqual(out.payload[0:4], b"\x00\x00\x00\x00")
        self.assertEqual(struct.unpack_from("<h", out.payload, 4)[0], -20)
        self.assertEqual(struct.unpack_from("<H", out.payload, 6)[0], 0x0014)
        self.assertEqual(out.payload[8], 0x92)
        self.assertEqual(out.payload[9], 2)
        self.assertEqual(struct.unpack_from("<H", out.payload, 10)[0], 0x0006)

    def test_forward_ignores_invalid_mode_and_other_messages(self):
        self.assertIsNone(ht.forward_glass_imu_status(ht.build_glass_imu_status_event(0, 0, 3)))
        self.assertIsNone(ht.forward_glass_imu_status(ht.build_head_track_condition(True)))

    def test_mode_byte_edge(self):
        # Static code: mode & 0x1f; accepted modes 1/2 -> 0x92, anything else -> 0x02.
        self.assertEqual(ht.build_gimbal_angle_event(1, 2).payload[8], 0x92)
        self.assertEqual(ht.build_gimbal_angle_event(1, 5).payload[8], 0x02)

    def test_describe_event(self):
        ev = ht.build_glass_imu_status_event(-5, 7, 2)
        d = ht.describe_event(ev)
        self.assertEqual(d["cmd_set"], "0x15")
        self.assertEqual(d["cmd_id"], "0x0002")
        self.assertEqual(d["glass_imu_status"], {"yaw": -5, "pitch": 7, "mode": 2, "mode_valid": True})


if __name__ == "__main__":
    unittest.main()
