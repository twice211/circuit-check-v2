"""Independent P0 dedicated ohmmeter image. All stimuli and LCD calls are synthetic."""
import csv
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from . import test_entry
from tools import analyze_phase1, check_resistance

HERE = Path(__file__).resolve().parent
USER = test_entry.USER


class ResistanceTests(unittest.TestCase):
    def test_r1_bursts_and_full_entry(self):
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            for header in test_entry.HEADERS:
                (tmp/header).parent.mkdir(parents=True, exist_ok=True)
                (tmp/header).touch()
            flags = ["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2", "-I", USER]
            exe = tmp / "test"
            subprocess.run([*flags, HERE/"resistance_r1_host.c", "-o", exe], check=True)
            subprocess.run([exe], check=True, capture_output=True)
            for n in (10, 32):
                subprocess.run([*flags, "-I", tmp, "-DPROBE_DIAG_MODE=5", "-DPROBE_OHM_R1=1",
                                f"-DPROBE_SAMPLES={n}U", HERE/"mock_board.c", "-o", exe], check=True)
                p = subprocess.run([exe, "800", "480"], check=True, capture_output=True, text=True)
                self.assertIn("OHM R1", p.stderr)
                frames = p.stdout.splitlines()
                rows = list(csv.DictReader(frames))
                self.assertEqual(check_resistance.inspect(frames)["frames"], 38)
                self.assertTrue(all(r["mode"] == "RESISTANCE_R1" for r in rows))
                self.assertEqual(rows[11]["rx_ohm"], "10000")
                self.assertEqual(rows[26]["ohm_state"], "WAIT")
                self.assertEqual(rows[27]["ohm_state"], "INVALID")

    def test_every_code_pair_and_calibration_endpoints(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "testohm"
            for ref in (9900, 10000, 10100):
                subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2",
                                "-I", USER, f"-DPROBE_RREF_OHM={ref}U",
                                HERE / "resistance_host.c", "-o", exe], check=True, timeout=30)
                result = subprocess.run([exe], check=True, capture_output=True,
                                        text=True, timeout=20)
                self.assertIn("16777216 pairs", result.stdout)

    def test_reject_non_fixture_ranges(self):
        for args in ("--mode resistance --rref-ohm 4700", "--mode resistance --rref-ohm 10101",
                     "--mode resistance --vref-mv 1800", "--mode resistance --vref-mv 3451",
                     "--mode fixture --rref-ohm 10000"):
            cmd = [sys.executable, USER.parent / "gcc/build.py", *args.split()]
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=10)
            self.assertEqual(proc.returncode, 2)
            self.assertIn("error: ", proc.stderr)

    def test_adc_to_lcd_and_csv(self):
        with tempfile.TemporaryDirectory() as folder:
            for header in test_entry.HEADERS:
                path = Path(folder) / header
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            for ref, n, vref in ((10000, 10, 3300), (9945, 32, 3210)):
                exe = Path(folder) / "board"
                subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                                "-I", folder, "-I", USER, "-DPROBE_DIAG_MODE=5",
                                f"-DPROBE_RREF_OHM={ref}U", f"-DPROBE_SAMPLES={n}U",
                                f"-DPROBE_VREF_MV={vref}U", HERE / "mock_board.c", "-o", exe],
                               check=True, timeout=30)
                for w, h in ((320, 240), (480, 272), (800, 480)):
                    result = subprocess.run([exe, str(w), str(h)], check=True,
                                            capture_output=True, text=True, timeout=5)
                    self.assertIn("SYNTHETIC", result.stderr)
                    reader = csv.DictReader(result.stdout.splitlines())
                    self.assertEqual(reader.fieldnames,
                                     analyze_phase1.DIAG + ["rref_ohm", "rx_ohm", "ohm_state"])
                    rows = list(reader)
                    self.assertEqual(len(rows), 38)
                    report = check_resistance.inspect(result.stdout.splitlines())
                    self.assertEqual(report["states"]["NO_CONT?"], 4)
                    self.assertEqual(report["frames"], 38)
                    states = {12: "NO_CONT?", 16: "OPEN?", 19: "CONT?", 23: "OVER",
                              26: "GREY", 27: "UNSTABLE", 31: "NO_CONT?", 34: "NO_CONT?",
                              37: "NO_CONT?"}
                    states.update({i: "INVALID" for i in (*range(2, 10), 13, 20, 28, 38)})
                    if n == 32:  # Initial synthetic ramp spans 31 codes.
                        states[1] = "UNSTABLE"
                    paints = {}
                    for line in result.stderr.splitlines():
                        if line.startswith("OHM "):
                            _, frame, y, text = line.split(" ", 3)
                            paints[int(frame), int(y)] = text
                    prev = {}
                    for i, row in enumerate(rows, 1):
                        self.assertEqual(row["mode"], "RESISTANCE")
                        self.assertEqual(row["rref_ohm"], str(ref))
                        self.assertEqual(row["ohm_state"], states.get(i, "WAIT"), i)
                        _, f = analyze_phase1.decode(dict(row, mode="DUAL"))
                        self.assertEqual(f["seq"], i)
                        display = [row["ohm_state"], "-- ohm", "S PA4 -- / X PA5 -- mV"]
                        value = ""
                        if f["status"] == "OK":
                            s, x = f["pa4"], f["pa5"]
                            display[2] = f"S PA4 {s['mv']} / X PA5 {x['mv']} mV"
                            if i in (12, 31, 34, 37):
                                value = str(int(ref * x["raw"] / (s["raw"] - x["raw"]) + 0.5))
                                display[1] = "~ " + value + " ohm"
                        self.assertEqual(row["rx_ohm"], value, i)
                        for j, value in enumerate(display, 1):
                            y = h * j // 5
                            prev[y] = paints.get((i, y), prev.get(y))
                            self.assertEqual(prev[y], value, (i, y))
