import unittest

import numpy as np

from n3_lanes import audit


class TestLanes(unittest.TestCase):
    def test_formats(self):
        rng = np.random.default_rng(42)
        quad = rng.integers(-80, 80, (4096, 4, 2), dtype=np.int8)
        self.assertTrue(audit(quad.tobytes(), "iq8x4")["four_varying_lanes_candidate"])
        quad[:, :2] = 0
        self.assertFalse(audit(quad.tobytes(), "iq8x4")["four_varying_lanes_candidate"])
        dual = rng.integers(-120, 120, (1024, 2, 2), dtype="<i2")
        self.assertEqual(audit(dual.tobytes(), "iq16x2")["samples"], 1024)
        buf = quad.tobytes() + dual.tobytes()
        report = audit(buf, "iq8x4")
        self.assertFalse(report["four_varying_lanes_candidate"])
        self.assertEqual(report["possible_iq16_ranges"], [[4096, 5120]])

    def test_duplicate_and_invalid(self):
        data = np.tile(np.arange(1024, dtype=np.int8)[:, None], (1, 8))
        self.assertFalse(audit(data.tobytes(), "iq8x4")["four_varying_lanes_candidate"])
        for buf in (b"", b"bad"):
            with self.assertRaises(ValueError):
                audit(buf, "iq8x4")


if __name__ == "__main__":
    unittest.main()
