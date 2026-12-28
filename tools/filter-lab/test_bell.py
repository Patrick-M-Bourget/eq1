"""Regression tests for the static Bell measurement harness."""

import unittest

import numpy as np

from filterlab import bell
from vst_bell import target, width


class BellTest(unittest.TestCase):
    def test_half_gain_crossings(self):
        frequencies = np.arange(24001)
        for g in (-12, 6):
            for q in (0.5, 1, 10):
                response = target(frequencies, 1000, q, g)
                self.assertAlmostEqual(width(response, 1000, g), q, places=3)

    def test_missing_upper_crossing(self):
        self.assertEqual(width(target(np.arange(24001), 16000, 1, 6), 16000, 6), "")

    def test_turn_and_reciprocity(self):
        for r in (0.35, 0.5, 0.8, 0.91):
            f = r * 24000
            for q in (0.025, 1, 40):
                up = bell(48000, f, 12, q)[0][0]
                down = bell(48000, f, -12, q)[0][0]
                w = np.pi * r
                for ratio in (0.99, 1.01):
                    self.assertLess(abs(up.response(w * ratio)), abs(up.response(w)))
                    self.assertAlmostEqual(
                        abs(up.response(w * ratio) * down.response(w * ratio)),
                        1,
                        places=8,
                    )

    def test_at_blend_boundaries(self):
        for r in (0.1, 0.35, 0.91, 0.98):
            for q in (0.025, 1, 40):
                low, high = (
                    bell(48000, (r + delta) * 24000, 12, q)[0][0]
                    for delta in (-1e-9, 1e-9)
                )
                for x, y in zip(vars(low).values(), vars(high).values(), strict=True):
                    self.assertLess(abs(x - y), 1e-5)
