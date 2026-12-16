"""Offline STM32 target. Mock HAL only, including the 1 ms interrupt source."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile
import unittest

if __package__:
    from . import test_entry
else:
    import test_entry


class LocalAcceptance(unittest.TestCase):
    def compare(self, *flags):
        expected = [json.loads(s) for s in test_entry.FirmwareEntry().run_board(
            "-DPROBE_DIAG_MODE=6", *flags)]
        for frame in expected:
            frame["firmware_version"] = "2.0-s2"
            frame["tick_ms"] = ((2**32 - 276) + (frame["seq"] - 1) * 100) % 2**32
        with tempfile.TemporaryDirectory() as folder:
            for header in (*test_entry.HEADERS, "stm32f4xx_hal.h"):
                path = Path(folder) / header
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            exe = Path(folder) / "local"
            subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", folder, "-I", test_entry.USER,
                            "-I", test_entry.USER.parent / "Drivers", "-DPROBE_DIAG_MODE=9",
                            *flags, test_entry.HERE / "mock_board.c", "-o", exe],
                           check=True, timeout=30)
            for w, h in ((320, 240), (480, 272), (480, 320), (800, 480), (240, 320)):
                with self.subTest(width=w, height=h, flags=flags):
                    out = Path(folder) / f"{w}x{h}"
                    out.mkdir()
                    result = subprocess.run([exe, str(w), str(h)], check=True,
                                            capture_output=True, timeout=5,
                                            env={**os.environ, "LOCAL_RGB565_DIR": str(out)})
                    self.assertIn(b"SYNTHETIC", result.stderr)
                    self.assertEqual([json.loads(line) for line in result.stdout.splitlines()], expected)
                    self.assertEqual(len(result.stdout.split(b"\r\n")), len(expected)+1)
                    screens = {p.stem for p in out.iterdir()}
                    self.assertEqual(screens, {"normal", "timeout", "open", "menu", "locked"}
                                     if w >= 320 else set())
                    for p in out.iterdir():
                        self.assertEqual(p.stat().st_size, w*h*2)

    def test_sys_tick_adc_uart_menu(self):
        self.compare()

    def test_tx_stall_and_recovery(self):
        self.compare("-DMOCK_TX_STALLED")

    def test_32_samples_and_alt_reference(self):
        self.compare("-DPROBE_SAMPLES=32U", "-DPROBE_VREF_MV=3210U")

    def test_reject_csv(self):
        script = test_entry.USER.parent / "gcc" / "build.py"
        result = subprocess.run([sys.executable, script, "--mode", "local", "--csv"],
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 2)
        self.assertIn("local uses NDJSON", result.stderr)
