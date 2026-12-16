"""Compile main.c + adc_ui.c on the host. Synthetic HAL data, not hardware."""
import csv
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools import analyze_phase1, fixture_replay

HERE = Path(__file__).resolve().parent
USER = HERE.parents[1] / "firmware" / "phase1" / "User"
HEADERS = ("SYSTEM/sys/sys.h", "SYSTEM/usart/usart.h", "SYSTEM/delay/delay.h",
           "BSP/LED/led.h", "BSP/LCD/lcd.h", "BSP/ADC/adc.h")


class FirmwareEntry(unittest.TestCase):
    def run_board(self, *flags):
        with tempfile.TemporaryDirectory() as folder:
            # mock_board.c defines the HAL/BSP symbols, not the ADC or UI logic.
            for header in HEADERS:
                path = Path(folder) / header
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            exe = Path(folder) / "sim"
            subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", folder, "-I", USER, *flags, HERE / "mock_board.c", "-o", exe],
                           check=True, timeout=30)
            snapshots = []
            for w, h in [(320, 240), (480, 272), (800, 480)]:
                result = subprocess.run([exe, str(w), str(h)], check=True,
                                        capture_output=True, text=True, timeout=5)
                self.assertIn("SYNTHETIC", result.stderr)
                snapshots.append(result.stdout.splitlines())
                if snapshots[-1][0].endswith(",fixture_state"):
                    rows = list(csv.DictReader(snapshots[-1]))
                    paints = [f"BADGE {row['seq']} {row['fixture_state']}"
                              for i, row in enumerate(rows)
                              if not i or row["fixture_state"] != rows[i-1]["fixture_state"]]
                    self.assertEqual([s for s in result.stderr.splitlines() if s.startswith("BADGE ")],
                                     paints)
            self.assertEqual(snapshots[0], snapshots[1])
            self.assertEqual(snapshots[0], snapshots[2])
            return snapshots[0]

    def check_csv(self, lines, mode, samples, vref):
        report = analyze_phase1.analyze(lines)
        self.assertEqual(report["statuses"], {"OK": 4, "TIMEOUT": 1, "ERROR": 4})
        self.assertEqual(report["anomalies"], {})
        self.assertEqual((report["mode"], report["samples"], report["vref_mv"]),
                         (mode, samples, vref))
        self.assertTrue(report["flagged"])  # faults injected on purpose
        rows = list(csv.DictReader(lines))
        self.assertEqual([int(r["seq"]) for r in rows], list(range(1, 10)))
        self.assertEqual([r["adc_status"] for r in rows[1:6]], ["TIMEOUT"] + ["ERROR"] * 4)
        for row in rows[1:6]:
            for field in ("pa4_raw", "pa5_raw", "pa4_mv", "pa5_mv", "delta_mv"):
                self.assertEqual(row[field], "")
        if mode == "DUAL":
            self.assertLess(int(rows[0]["delta_mv"]), 0)
            self.assertEqual(rows[6]["delta_mv"], f"+{vref-1}")
            self.assertEqual(rows[7]["delta_mv"], "+0")
        else:
            self.assertTrue(all(not row["delta_mv"] for row in rows))
        if mode != "PA4_ONLY":
            self.assertEqual(int(rows[0]["pa5_raw"]), (samples + 1) // 2)
            self.assertEqual(int(rows[8]["pa5_raw"]), (4000 + 10*(samples-1)) // samples)
        return rows

    def test_unchanged_default_text(self):
        lines = self.run_board()
        self.assertEqual(len(lines), 9)
        self.assertEqual(lines[0], "PA5 raw=5 mv=4 | PA4 raw=1305 mv=1051 | delta_mv=-1047"
                         " | seq=1 vref_mv=3300 n=10 adc=OK connection=UNCONFIRMED source=REAL_ADC")
        self.assertIn("INVALID ADC", lines[1])
        self.assertIn("adc=TIMEOUT", lines[1])
        self.assertIn("delta_mv=+0", lines[7])

    def test_legacy_csv(self):
        lines = self.run_board("-DPROBE_CSV=1")
        self.assertEqual(lines[0].split(","), analyze_phase1.LEGACY)
        self.check_csv(lines, "DUAL", 10, 3300)

    def test_fixture_status_lcd_and_recovery(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = fixture_replay.build_classifier(folder)
            for n, vref in ((10, 3300), (32, 3210)):
                with self.subTest(n=n, vref=vref):
                    lines = self.run_board("-DPROBE_DIAG_MODE=4", f"-DPROBE_SAMPLES={n}U",
                                           f"-DPROBE_VREF_MV={vref}U")
                    self.assertEqual(lines[0].split(","), fixture_replay.FIXTURE)
                    self.check_csv([s.rsplit(",", 1)[0] for s in lines[:10]], "DUAL", n, vref)
                    rows = list(csv.DictReader(lines))
                    labels = {12: "NORMAL", 16: "NORMAL", 19: "SUSPECT_OPEN",
                              23: "SUSPECT_OPEN", 27: "NORMAL"}
                    self.assertEqual([r["fixture_state"] for r in rows],
                                     [labels.get(i, "RETEST") for i in range(1, 28)])
                    self.assertEqual(rows[12]["pa5_status"], "TIMEOUT")
                    self.assertEqual(rows[19]["pa4_status"], "ERROR")
                    self.assertEqual(rows[23]["pa4_mv"], "0")
                    report = fixture_replay.replay(exe, lines)
                    self.assertEqual(report["adc_errors"], 7)
                    self.assertEqual((report["compared"], report["mismatches"]), (27, 0))

    def test_diagnostic_modes(self):
        for num, mode in enumerate(("DUAL", "PA5_ONLY", "PA4_ONLY"), 1):
            for n, vref in ((10, 3300), (32, 3210)):
                with self.subTest(mode=mode, n=n, vref=vref):
                    lines = self.run_board(f"-DPROBE_DIAG_MODE={num}", f"-DPROBE_SAMPLES={n}U",
                                           f"-DPROBE_VREF_MV={vref}U")
                    self.assertEqual(lines[0].split(","), analyze_phase1.DIAG)
                    rows = self.check_csv(lines, mode, n, vref)
                    self.assertEqual([int(r["tick_ms"]) for r in rows],
                                     [1000 + i*137 for i in range(9)])
                    if mode != "PA4_ONLY":
                        self.assertEqual(rows[0]["pa5_discard"], "4095")
                        self.assertEqual(rows[0]["pa5_codes"], ";".join(map(str, range(1, n+1))))
                        self.assertEqual(rows[8]["pa5_max"], "4000")
                        self.assertEqual(rows[8]["pa5_min"], "10")
                        self.assertEqual(rows[1]["pa5_status"], "TIMEOUT")
                    if mode != "PA5_ONLY":
                        self.assertEqual(rows[0]["pa4_discard"], "0")
                        self.assertEqual(rows[2]["pa4_status"], "ERROR")
