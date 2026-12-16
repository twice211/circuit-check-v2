"""Synthetic HAL only; no serial port or network access."""
import csv
import json
from pathlib import Path
import subprocess
import sys
import unittest

if __package__:
    from . import test_entry
else:
    import test_entry

FLAGS = ("-DPROBE_DIAG_MODE=6",)
KEYS = set("device_id firmware_version source mode seq tick_ms vref_mv pa4_mv "
           "pa5_mv delta_mv valid adc_status alarm".split())


class Telemetry(unittest.TestCase):
    def test_wire_matches_actual_fixture_adc_and_filter(self):
        # Build actual main + panel, exercising 3 LCD sizes per configuration.
        runner = test_entry.FirmwareEntry()
        for n, vref in ((10, 3300), (32, 3210)):
            cfg = (f"-DPROBE_SAMPLES={n}U", f"-DPROBE_VREF_MV={vref}U")
            with self.subTest(n=n, vref=vref):
                lines = runner.run_board(*FLAGS, *cfg)
                csv_lines = runner.run_board("-DPROBE_DIAG_MODE=4", *cfg)
                frames = list(csv.DictReader(csv_lines))
                self.assertEqual((len(lines), len(frames)), (27, 27))
                for line, sample in zip(lines, frames):
                    self.assertLess(len(line) + 2, 288)
                    frame = json.loads(line)
                    self.assertEqual(set(frame), KEYS)
                    self.assertEqual(frame["source"], "REAL_ADC")  # mock HAL, real application
                    self.assertEqual(frame["device_id"], "cc-f407-01")
                    self.assertEqual(frame["firmware_version"], "2.0-s1")
                    self.assertEqual(frame["mode"], "DUAL")
                    for field in ("seq", "tick_ms", "vref_mv", "pa4_mv", "pa5_mv", "delta_mv"):
                        self.assertEqual(frame[field], int(sample[field]) if sample[field] else None)
                    ok = sample["adc_status"] == "OK"
                    self.assertIs(frame["valid"], ok)
                    self.assertEqual(frame["adc_status"], sample["adc_status"])
                    self.assertEqual(frame["alarm"], sample["fixture_state"] if ok else "ADC_ERROR")

    def test_busy_and_error_no_overwrite_no_stall(self):
        lines = test_entry.FirmwareEntry().run_board(*FLAGS, "-DMOCK_TX_STALLED")
        # TX holds frame 1 over frames 2..4. Frames 7 and 8 inject HAL_BUSY/ERROR.
        actual = [json.loads(line) for line in lines]
        self.assertEqual([r["seq"] for r in actual],
                         [i for i in range(1, 28) if i not in (2, 3, 4, 7, 8)])
        self.assertEqual(actual[0]["delta_mv"], -1047)
        self.assertEqual(actual[-1]["alarm"], "NORMAL")

    def test_uint32_rollover_and_nulls(self):
        frames = [json.loads(line) for line in test_entry.FirmwareEntry().run_board(
            *FLAGS, "-DMOCK_TX_LIMITS", "-DPROBE_VREF_MV=3600U")]
        self.assertEqual([r["seq"] for r in frames], [2**32 - 1, 0, 1])
        self.assertEqual([r["tick_ms"] for r in frames], [2**32 - 1, 0, 100])
        self.assertEqual([r["delta_mv"] for r in frames], [-3599, 3599, None])
        self.assertIsNone(frames[2]["pa4_mv"])
        self.assertIsNone(frames[2]["pa5_mv"])
        self.assertEqual(frames[2]["alarm"], "ADC_ERROR")

    def test_incompatible_csv_flag_rejected(self):
        script = Path(test_entry.USER).parent / "gcc" / "build.py"
        result = subprocess.run([sys.executable, script, "--mode", "telemetry", "--csv"],
                                text=True, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 2)
        self.assertIn("telemetry uses NDJSON", result.stderr)


if __name__ == "__main__":
    unittest.main()
