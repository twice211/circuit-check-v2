"""Synthetic UART frames, not STM32 test results."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tools import analyze_phase1 as adc

HEADER = ",".join(adc.DIAG)
OLD_HEADER = ",".join(adc.LEGACY)
SCRIPT = Path(__file__).resolve().parents[1] / "tools/analyze_phase1.py"


def line(seq=1, tick=0, pa5=10, pa4=1350, mode="DUAL", n=10, vref=3300,
         discard5=10, status5="OK", status4="OK", legacy=False, **bad):
    """Emit synthetic vectors or constant-code groups with firmware integer math."""
    row = dict(seq=seq, tick_ms=tick, mode=mode, samples=n, vref_mv=vref,
               connection="UNCONFIRMED", source="REAL_ADC")
    states = (status4 if mode != "PA5_ONLY" else "SKIPPED",
              status5 if mode != "PA4_ONLY" else "SKIPPED")
    row["pa4_status"], row["pa5_status"] = states
    row["adc_status"] = next((s for s in ("TIMEOUT", "ERROR") if s in states), "OK")
    if row["adc_status"] == "OK":
        for pin, codes, discard in (("pa5", pa5, discard5), ("pa4", pa4, 1350)):
            if row[pin + "_status"] == "SKIPPED":
                continue
            if isinstance(codes, int):
                codes = [codes] * n
            row[pin + "_raw"] = sum(codes) // n
            row[pin + "_mv"] = row[pin + "_raw"] * vref // 4096
            row[pin + "_min"], row[pin + "_max"] = min(codes), max(codes)
            row[pin + "_discard"] = discard
            row[pin + "_codes"] = ";".join(map(str, codes))
        if mode == "DUAL":
            row["delta_mv"] = f"{row['pa5_mv'] - row['pa4_mv']:+d}"
    row.update(bad)
    return ",".join(str(row.get(field, "")) for field in (adc.LEGACY if legacy else adc.DIAG))


class DecodeTests(unittest.TestCase):
    def test_legacy_no_clock_including_error(self):
        # Literal prior CSV schema (CRLF, +delta, empty TIMEOUT fields).
        data = [OLD_HEADER, "21,0,2048,0,1650,+1650,3300,10,OK,UNCONFIRMED,REAL_ADC\r\n",
                "22,,,,,,3300,10,TIMEOUT,UNCONFIRMED,REAL_ADC\r\n"]
        result = adc.analyze(data)
        self.assertEqual(result["stats_mv"]["delta"]["mean"], 1650)
        self.assertEqual(result["statuses"], {"OK": 1, "TIMEOUT": 1})
        self.assertIsNone(result["longest_ok_ms"])
        self.assertIsNone(result["dual_clean_600s"])
        self.assertTrue(result["flagged"])
        self.assertTrue(adc.analyze(data[:2], require_600s=True)["flagged"])

    def test_single_blanks_not_zero(self):
        report = adc.analyze([line(mode="PA5_ONLY", n=32, vref=3250)], "pa5")
        self.assertEqual(set(report["stats_mv"]), {"pa5"})
        self.assertTrue(report["headerless"])
        self.assertFalse(report["flagged"])
        self.assertFalse(report["dual_clean_600s"])
        self.assertEqual(set(adc.analyze([line(mode="PA4_ONLY")])["stats_mv"]), {"pa4"})
        with self.assertRaisesRegex(ValueError, "not sampled"):
            adc.analyze([line(mode="PA5_ONLY")], "both")

    def test_status_precedence_and_no_stale_values(self):
        failed = line(status4="ERROR", status5="TIMEOUT")
        result = adc.analyze([HEADER, failed], "pa5")
        self.assertEqual(result["statuses"], {"TIMEOUT": 1})
        self.assertEqual(result["channel_failures"], {"pa4_ERROR": 1, "pa5_TIMEOUT": 1})
        self.assertIsNone(result["stats_mv"]["pa5"])
        self.assertTrue(result["flagged"])
        self.assertNotIn("peak", result["unplugged"]["pa5"])

    def test_malformed_rows_are_flagged_and_excluded(self):
        for bad in [{"pa5_raw": "nan"}, {"pa4_codes": "1;2"}, {"pa4_raw": "4096"},
                    {"pa5_max": 42}, {"pa5_min": -1}, {"pa5_discard": 4096},
                    {"pa5_codes": ";".join(["2"] * 10)}, {"pa4_mv": 0}, {"delta_mv": 99},
                    {"pa5_status": "INVALID"}, {"status4": "TIMEOUT", "pa4_mv": 0},
                    {"status4": "TIMEOUT", "adc_status": "ERROR"}, {"adc_status": "ERROR"},
                    {"connection": "CONNECTED"}, {"source": "SIM"}, {"tick_ms": 1 << 32},
                    {"samples": 16}, {"vref_mv": 1700}, {"mode": "PA4_ONLY", "pa5_mv": 0},
                    {"mode": "PA5_ONLY", "delta_mv": "0"}]:
            with self.subTest(bad=bad):
                report = adc.analyze([HEADER, line(), line(2, 100, **bad)])
                self.assertEqual(report["anomalies"]["invalid_rows"], 1)
                self.assertEqual(report["first_errors"][0]["line"], 3)
                self.assertEqual(report["statuses"], {"OK": 1})
                self.assertTrue(report["flagged"])

    def test_non_csv_and_mixed_configs(self):
        for rows in [[], [HEADER], ["not a CSV"], ["PA5 raw=15 mv=12 | PA4 raw=14 mv=11"]]:
            with self.assertRaises(ValueError):
                adc.analyze(rows)
        for different in [line(2, 100, n=32), line(2, 100, vref=3290), line(mode="PA5_ONLY")]:
            with self.assertRaisesRegex(ValueError, "split files"):
                adc.analyze([HEADER, line(), different])


class DiagnosticTests(unittest.TestCase):
    def test_threshold_equality_discard_and_hidden_spike(self):
        data = ["LCD ID:5310", HEADER, line(pa5=63, discard5=4095),
                line(2, 100, pa5=[600] + [0] * 9), line(3, 200, pa5=424)]
        result = adc.analyze(data, "pa5")
        self.assertEqual(result["stats_mv"]["pa5"],
                         {"min": 48, "max": 341, "mean": 146.333, "median": 50,
                          "mad": 2, "pp": 293})
        hit = result["unplugged"]["pa5"]
        self.assertEqual(hit["frames_over"], 1)  # 50 mV is in range
        self.assertEqual(hit["first_lines"], [5])
        self.assertEqual(hit["peak"]["seq"], 3)
        self.assertEqual(hit["retained_over"], 11)
        self.assertEqual(hit["retained_over_by_position"], [2] + [1] * 9)
        self.assertEqual(hit["discarded_over"], 1)
        self.assertEqual(hit["discard_only_frames"], 1)
        self.assertEqual(hit["hidden_frames"], 1)
        self.assertEqual(hit["retained_peak_line"], 4)
        self.assertEqual(hit["discard_peak_line"], 3)
        self.assertTrue(result["flagged"])
        self.assertFalse(adc.analyze(data[:-1], "pa5")["flagged"])
        self.assertFalse(adc.analyze(data)["flagged"])  # no assumed disconnection
        self.assertEqual(adc.analyze(data, "both")["unplugged"]["pa4"]["frames_over"], 3)

    def test_rollovers_and_discontinuities(self):
        result = adc.analyze([HEADER, line(4294967295, 4294967246), line(0, 50), line(1, 150)])
        self.assertEqual(result["longest_ok_ms"], 200)
        self.assertFalse(result["flagged"])
        rows = [HEADER, line(7), line(8, 100), line(10, 300), line(10, 400),
                line(1, 10), line(2, 110), line(3, 710000), line(4, 710000)]
        result = adc.analyze(rows)
        self.assertEqual(result["anomalies"], {"missing_seq": 1, "duplicates": 1,
                                               "backward_or_restart": 1, "time_breaks": 3})
        self.assertEqual(result["longest_ok_ms"], 100)
        self.assertEqual(result["first_errors"][0], {"line": 4, "reason": "seq gap: 1"})

    def test_never_join_across_invalid_status_restart_or_noise(self):
        for issue in ["abc", HEADER, "1,2", '1,"unterminated', line(3, 250, status5="ERROR")]:
            with self.subTest(issue=issue):
                report = adc.analyze([HEADER, line(), line(2, 100), issue, line(3, 300), line(4, 400)])
                self.assertTrue(report["flagged"])
                self.assertEqual(report["longest_ok_ms"], 100)

    def test_synthetic_ten_minutes_is_not_hardware_acceptance(self):
        rows = [line(i, i * 120) for i in range(5001)]
        self.assertTrue(adc.analyze(rows[:-1], require_600s=True)["flagged"])
        report = adc.analyze(rows, require_600s=True)
        self.assertTrue(report["dual_clean_600s"])
        self.assertEqual(report["longest_ok_ms"], 600000)
        self.assertIn("no hardware acceptance", report["scope"])
        report = adc.analyze(rows + [line(5001, 600120, status4="ERROR")])
        self.assertFalse(report["dual_clean_600s"])
        self.assertEqual(report["longest_ok_ms"], 600000)

    def test_cli_json_bom_crlf_and_exit_codes(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "synthetic.csv"
            path.write_bytes(("\ufeff" + HEADER + "\r\n" + line(pa5=424) + "\r\n").encode())

            def run(*args):
                return subprocess.run([sys.executable, str(SCRIPT), str(path), *args],
                                      capture_output=True, encoding="utf-8", check=False)
            self.assertEqual(run().returncode, 0)
            result = run("--json", "--unplugged", "pa5")
            self.assertEqual(result.returncode, 1)
            self.assertEqual(json.loads(result.stdout)["stats_mv"]["pa5"]["max"], 341)
            self.assertEqual(run("--threshold-mv", "400").returncode, 2)
            self.assertEqual(run("--unplugged", "pa5", "--threshold-mv", "-1").returncode, 2)
            self.assertEqual(run("--unplugged", "pa5", "--threshold-mv", "341").returncode, 0)


if __name__ == "__main__":
    unittest.main()
