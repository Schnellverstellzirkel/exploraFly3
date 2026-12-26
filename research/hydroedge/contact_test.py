"""Numerical tests for below-water geometry using synthetic survey grids."""

import unittest
import numpy as np
from contact import ZERO, deepen


class Contacts(unittest.TestCase):
    def test_isolated_and_constant(self):
        for code in (ZERO - 9, ZERO - 8, ZERO, ZERO + 1):
            raw = np.full((32, 48), code, dtype=np.uint16)
            np.testing.assert_array_equal(deepen(raw, -.55), raw)
        raw = np.full((40, 48), ZERO + 40, dtype=np.uint16)
        raw[6:20, 6:20] = ZERO - 9
        np.testing.assert_array_equal(deepen(raw, -.55), raw)
        with self.assertRaises(ValueError):
            deepen(raw, .5)

    def test_narrow_waterway(self):
        raw = np.full((80, 120), ZERO + 64, dtype=np.uint16)
        raw[20:60, 12:48] = ZERO - 9
        raw[20:60, 72:108] = ZERO - 9
        raw[35, 44:76] = ZERO - 9
        raw[40, 32] = ZERO + 3
        raw[46, 22] = ZERO
        updated = deepen(raw, -.55)
        self.assertTrue(np.all(updated[35, 12:108] < ZERO))
        self.assertGreater(updated[40, 32], ZERO)
        self.assertEqual(updated[40, 32], raw[40, 32])
        np.testing.assert_array_equal(updated > ZERO, raw > ZERO)
        np.testing.assert_array_equal(updated[raw > ZERO], raw[raw > ZERO])

    def test_ramps(self):
        for grade in (.002, .01, .1, .3, 1., 3., 9.):
            with self.subTest(grade=grade):
                self.check_ramp(grade)

    def check_ramp(self, grade):
        # The true planar continuation is known to this oracle. Hide its
        # submerged part and keep dry measurements at game precision.
        y, x = np.indices((128, 128), dtype=float) - 64
        keep = np.hypot(x, y) < 52
        errors = {step: [[], []] for step in (1, 2, 4, 8)}
        for phi in np.arange(24) * (np.pi / 12):
            d = x * np.cos(phi) + y * np.sin(phi) + .37
            measured = np.clip(np.rint(16 * 10 * grade * d), 1, 65535 - ZERO)
            raw = (ZERO + np.where((d <= 0) & keep, -9, measured)).astype(np.uint16)
            for k, field in enumerate((raw, deepen(raw, -.55))):
                for step in errors:
                    z = field[::step, ::step].astype(float) - ZERO
                    for axis in (0, 1):
                        i, j = np.nonzero(np.diff(z > 0, axis=axis))
                        u = i * step
                        v = j * step
                        t = z[i, j] / (z[i, j] - z[i + (axis == 0), j + (axis == 1)])
                        cut = d[u, v] + t * (d[u + step * (axis == 0), v + step * (axis == 1)]
                                            - d[u, v])
                        inside = np.hypot(x[u, v], y[u, v]) < 30
                        errors[step][k].extend(abs(10 * cut[inside]))
        for step, (before, after) in errors.items():
            a, b = [np.percentile(series, 90) for series in (before, after)]
            print(f"{grade:.1%} grade, {step * 10} m lattice, "
                  f"absolute cut error p90 {a:.3f} → {b:.3f} m")
            self.assertLess(b, a)
            # At the two extremes the vertical quantization and depth
            # cap respectively preclude an accurate planar continuation.
            if .01 <= grade <= 1:
                self.assertLess(b, 5.0)


if __name__ == "__main__":
    unittest.main()
