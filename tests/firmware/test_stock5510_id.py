"""No connected board, serial port or physical device used."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "firmware/phase1/gcc/build.py"
PROFILE = ["--touch-profile", "stock-5510-id-only"]


class Stock5510ID(unittest.TestCase):
    def test_explicit_profile_required_and_no_adc_options(self):
        mode = ["--mode", "stock5510-id"]
        for args in (mode, PROFILE, mode + PROFILE + ["--csv"], mode + PROFILE + ["--vref-mv", "3300"]):
            with self.subTest(args=args):
                p = subprocess.run([sys.executable, BUILD, *args], capture_output=True)
                self.assertEqual(p.returncode, 2, p.stderr)
                self.assertIn(b"stock5510-id", p.stderr)

    def test_exact_wire_and_key_gate(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "host"
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                            "-I", ROOT / "firmware/phase1/User",
                            ROOT / "tests/firmware/stock5510_id_host.c",
                            "-o", out], check=True)
            self.assertIn(b"passed", subprocess.check_output([out]))


if __name__ == "__main__":
    unittest.main()
