"""Synthetic host tests; no UART or hardware is accessed."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "firmware/phase1/gcc/build.py"


class TouchDiagnostic(unittest.TestCase):
    def test_explicit_profile_required(self):
        for args in (["--mode", "touchdiag"], ["--touch-profile", "explorer34-md0430v17-ct"],
                     ["--mode", "touchdiag", "--touch-profile", "explorer34-md0430v17-ct", "--csv"]):
            p = subprocess.run([sys.executable, BUILD, *args], capture_output=True)
            self.assertEqual(p.returncode, 2, p.stderr)
            self.assertIn(b"touchdiag", p.stderr)

    def test_trace_and_events(self):
        with tempfile.TemporaryDirectory() as d:
            host = Path(d) / "td"
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                            "-I", ROOT / "firmware/phase1/User",
                            ROOT / "tests/firmware/touchdiag_host.c", "-o", host], check=True)
            self.assertIn(b"passed", subprocess.check_output([host]))


if __name__ == "__main__":
    unittest.main()
