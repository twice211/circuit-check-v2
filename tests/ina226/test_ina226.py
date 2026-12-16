"""Synthetic tests only. Do not open a serial port or contact a device."""
import csv
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PHASE1 = HERE.parents[1] / "firmware" / "phase1"
APP = PHASE1 / "User" / "ina226"
HEADERS = ("SYSTEM/sys/sys.h", "SYSTEM/usart/usart.h", "SYSTEM/delay/delay.h", "BSP/LCD/lcd.h")


def compile_test(out, source, *flags):
    exe = out / "test"
    subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2",
                    "-I", out, "-I", APP, *flags, HERE / source, APP / "ina226.c", "-o", exe],
                   check=True, timeout=30)
    return exe


def run_test(exe, *args):
    result = subprocess.run([exe, *map(str, args)], check=True, capture_output=True, text=True, timeout=5)
    assert "SYNTHETIC" in result.stderr
    rows = list(csv.DictReader(result.stdout.splitlines()))
    for row in rows:
        assert len(row) == 19 and None not in row and None not in row.values()
        if row["status"] not in {"R100_EST", "OHM_EST"}:
            assert not row["est_ua"] and not row["est_uw"] and not row["direction"]
            if row["status"] != "RAW_ONLY":
                assert not row["bus_mv"] and not row["shunt_uv"] and not row["alarm_bits"]
    return rows


class Ina226(unittest.TestCase):
    def test_scale_sign_range_retry_and_csv(self):
        with tempfile.TemporaryDirectory() as folder:
            rows = run_test(compile_test(Path(folder), "core_test.c"))
        self.assertEqual(len(rows), 13)
        self.assertEqual(rows[0]["bus_mv"], "3301.25")
        self.assertEqual(rows[2]["est_uw"], "-33013")
        self.assertEqual(rows[3]["shunt_uv"], "-2.5")
        self.assertEqual(rows[5]["manufacturer"], "0xFFFF")
        self.assertFalse(rows[5]["die"])
        self.assertFalse(rows[11]["flags"])
        self.assertEqual(rows[12]["status"], "R100_EST")

    def test_entry_lock_read_release_and_erase(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            for name in HEADERS:
                path = out / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            for identify, nominal, addr, pb67 in (
                    (1, 0, 64, 0), (0, 0, 79, 0), (0, 1, 64, 0),
                    (1, 0, 64, 1), (1, 0, 73, 1)):
                exe = compile_test(out, "mock_board.c",
                                   f"-DINA_ADDRESS={addr}", f"-DINA_ID_ONLY_BUILD={identify}",
                                   f"-DINA_NOMINAL_R100={nominal}", f"-DINA_SHUNT_UOHM={100000*nominal}",
                                   f"-DINA_LIMIT_MA={10*nominal}", "-DINA_POLARITY_CHECKED=0",
                                   f"-DINA_USE_PB67={pb67}")
                ok = "R100_EST" if nominal else "RAW_ONLY"
                for size in [(320, 240), (480, 272), (800, 480)]:
                    for idx, status in enumerate(["", "LINE_LOW", "I2C_INIT", "NACK", "BUSY",
                                                  "TIMEOUT", "TIMEOUT", "IO_ERROR", "BAD_ID", "LINE_LOW", "LOCKED"]):
                        rows = run_test(exe, *size, idx)
                        expected = [] if idx == 10 else [status] if idx else (["ID_OK"] if identify else [ok, "TIMEOUT"])
                        self.assertEqual([r["status"] for r in rows], ["LOCKED", *expected])
                        self.assertTrue(all(r["addr7"] == f"0x{addr:02X}" for r in rows))

    def test_cli_rejects_unsafe_config(self):
        for flags in ("--ina-address 0x80", "--ina-address 0x3f", "--limit-ma 10",
                      "--direction-tested", "--shunt-uohm 0", "--shunt-uohm 1000001",
                      "--ina-id-only --ina-r100", "--ina-r100 --shunt-uohm 10000",
                      "--ina-r100 --limit-ma 101", "--ina-id-only --limit-ma 1",
                      "--shunt-uohm 1000000 --limit-ma 71", "--samples 32", "--csv",
                      "--vref-mv 3300", "--mode normal --ina-id-only", "--ina-pins pd67",
                      "--ina-pins auto", "--mode normal --ina-pins pb89"):
            result = subprocess.run([sys.executable, PHASE1 / "gcc" / "build.py",
                                     "--mode", "ina226", *flags.split()],
                                    capture_output=True, text=True, timeout=5)
            self.assertEqual(result.returncode, 2, flags)
            self.assertIn("error:", result.stderr)
