"""Offline checks only. Run: python3 -m unittest discover -s models/phase1 -v"""

import math
import shutil
import unittest

import pa5_model as model


class Phase1ModelTest(unittest.TestCase):
    def test_ladder_kcl(self):
        for series in (0, 1000):
            for pull in (470_000, 1_000_000):
                red, black = model.loaded_probes(series, pull)
                x, a = (v * (1 + series / pull) for v in (red, black))
                self.assertAlmostEqual((3.3-x)/10_000, (x-a)/10_000 + red/pull)
                self.assertAlmostEqual((x-a)/10_000, a/10_000 + black/pull)

    def test_code_flooring_and_saturation(self):
        self.assertEqual(model.displayed_mv([0.0] * 10), 0)
        self.assertEqual(model.displayed_mv([3.3] * 10), 3299)
        # 63 LSB prints 50 mV; 64 prints 51 mV.
        for code, mv in ((63, 50), (64, 51)):
            self.assertEqual(model.displayed_mv([(code + 0.5)*3.3/4096] * 10), mv)

    def test_same_frame_different_waveforms(self):
        for codes in ([4095] + [17] * 9, [424] * 10):
            voltages = [(code + 0.5) * 3.3 / 4096 for code in codes]
            self.assertEqual(model.displayed_mv(voltages), 341)

    @unittest.skipUnless(shutil.which("ngspice"), "ngspice not on PATH")
    def test_switched_rc(self):
        traces = model.simulate()  # checks both DC cases against KCL
        for trace in traces.values():
            self.assertEqual(len(trace), 11)
            self.assertTrue(all(math.isfinite(v) for v in trace))
        for name in ("h5", "h25", "h100"):
            trace = traces[name]
            self.assertGreater(trace[0], trace[1])
            self.assertLess(max(trace[1:]), 0.050)
        self.assertGreater(model.displayed_mv(traces["hpulse"][1:]), 50)
        self.assertAlmostEqual(traces["h25"][0], traces["hpulse"][0], places=6)


if __name__ == "__main__":
    unittest.main()
