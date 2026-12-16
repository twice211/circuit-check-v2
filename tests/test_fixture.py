"""Only synthetic inputs. Test the production C implementation, not a Python port."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tools import fixture_replay as fixture

if __package__:
    from .test_analyze_phase1 import HEADER, line
else:
    from test_analyze_phase1 import HEADER, line

R, N, O = "RETEST", "NORMAL", "SUSPECT_OPEN"
NORMAL = (1, 2180, 1100)
LOW = (1, 20, 1100)


class FixtureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.exe = fixture.build_classifier(folder.name)

    def test_inclusive_edges_and_guard_bands(self):
        frames, expected = [], []
        for pa4 in (0, 899, 900, 1100, 1300, 1301, 3300):
            for pa5, label in ((0, O), (50, O), (51, R), (341, R), (1899, R),
                               (1900, N), (2450, N), (2451, R), (3300, R)):
                frames += [(0, pa5, pa4)] + [(1, pa5, pa4)] * 3
                expected += [R, R, R, label if 900 <= pa4 <= 1300 else R]
        self.assertEqual(fixture.classify(self.exe, frames), expected)

    def test_debounce_transitions_and_no_counter_wrap(self):
        frames = ([NORMAL, NORMAL, LOW, LOW] * 10 + [NORMAL] * 300 + [LOW] * 300 + [NORMAL] * 3)
        expected = [R] * 40 + [R, R] + [N] * 298 + [R, R] + [O] * 298 + [R, R, N]
        self.assertEqual(fixture.classify(self.exe, frames), expected)

    def test_rejection_or_adc_error_breaks_streak_and_clears_state(self):
        for good, label in ((NORMAL, N), (LOW, O)):
            for invalid in ((0, *good[1:]), (1, 341, 1100), (1, good[1], 899), (1, good[1], 1301)):
                with self.subTest(good=good, invalid=invalid):
                    frames = [good, good, invalid] + [good] * 3 + [invalid] + [good] * 3
                    self.assertEqual(fixture.classify(self.exe, frames),
                                     [R, R, R, R, R, label, R, R, R, label])

    def test_frame_mean_not_discard_or_peak(self):
        # One retained conversion and the discarded sample exceed 50 mV;
        # the retained mean is exactly 50 mV (63 codes) in each frame.
        rows = [line(i, i*125, pa5=[630] + [0]*9, discard5=4095) for i in range(1, 4)]
        self.assertEqual(fixture.replay(self.exe, rows)["replay"], {R: 2, O: 1})

    def test_replay_integrity_and_wrong_modes(self):
        for other in (line(2, 120, mode="PA5_ONLY"), line(2, 120, mode="PA4_ONLY"),
                      line(2, 120, legacy=True), line(2, 120, pa5_mv=5), line(2, 120, n=32),
                      line(2, 120, vref=3100), line(3, 250), line(1, 125), line(2, 1001),
                      line(2, 0), line(2, 125) + ",NORMAL", HEADER, "truncated"):
            with self.subTest(other=other), self.assertRaisesRegex(ValueError, "line 3:"):
                fixture.replay(self.exe, [HEADER, line(), other])
        with self.assertRaisesRegex(ValueError, "empty"):
            fixture.replay(self.exe, [HEADER])

    def test_fixture_suffix_error_recovery_and_clipped_history(self):
        header = HEADER + ",fixture_state"
        rows = [line(i, i*125, status4="ERROR" if i == 4 else "OK") + "," + label
                for i, label in enumerate((R, R, O, R, R, R, O), 1)]
        report = fixture.replay(self.exe, [header, *rows])
        self.assertEqual((report["adc_errors"], report["compared"], report["mismatches"]),
                         (1, 7, 0))
        clipped = fixture.replay(self.exe, rows[1:])
        self.assertEqual((clipped["compared"], clipped["mismatches"]), (4, 0))
        # A stale displayed diagnosis on the failed ADC frame must be detected.
        rows[3] = rows[3].replace(",RETEST", ",SUSPECT_OPEN")
        self.assertEqual(fixture.replay(self.exe, rows)["mismatches"], 1)

    def test_cli_reset_each_file_and_reject_invalid(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "synthetic.csv"
            def run(*paths):
                return subprocess.run([sys.executable, fixture.__file__, "--json", *paths],
                                      capture_output=True, text=True, timeout=15)

            lines = ["LCD ID:5310", HEADER, line(4294967295, 4294967246), line(0, 50), line(1, 175)]
            path.write_text("\r\n".join(lines), encoding="utf-8-sig")
            result = run(path, path)
            self.assertEqual(result.returncode, 0)
            reports = json.loads(result.stdout)
            self.assertEqual([r["replay"] for r in reports], [{R: 2, O: 1}] * 2)
            path.write_text(line(status5="TIMEOUT"), encoding="utf-8")
            self.assertEqual(run(path).returncode, 1)
            path.write_text(line() + ",NORMAL", encoding="utf-8")
            self.assertEqual(run(path).returncode, 1)
            path.write_text(line(mode="PA5_ONLY"), encoding="utf-8")
            self.assertEqual(run(path).returncode, 2)
