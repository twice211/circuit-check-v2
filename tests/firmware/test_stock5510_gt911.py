"""Synthetic wire and board tests; no connected board or devices."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from .test_entry import HEADERS, HERE, USER

BUILD = HERE.parents[1] / "firmware/phase1/gcc/build.py"


class Stock5510GT911(unittest.TestCase):
    def test_draw_has_separate_explicit_profile(self):
        p = ["--touch-profile", "stock-5510-gt911-5d-draw"]
        for args in (p, ["--mode", "gt911-draw"], ["--mode", "gt911-draw", *p, "--csv"],
                     ["--mode", "gt911-draw", "--touch-profile", "stock-5510-id-only-5d"]):
            with self.subTest(args=args):
                r = subprocess.run([sys.executable, BUILD, *args], capture_output=True)
                self.assertEqual(r.returncode, 2, r.stderr)
                self.assertIn(b"gt911-draw", r.stderr)

    def compile_and_run(self, source, scenarios):
        with tempfile.TemporaryDirectory() as d:
            for n in HEADERS:
                p = Path(d) / n
                p.parent.mkdir(parents=True, exist_ok=True)
                p.touch()
            out = Path(d) / "host"
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                            "-fsanitize=undefined", "-I", USER, "-I", d,
                            HERE / source, "-o", out], check=True, timeout=10)
            for args, reason in scenarios:
                with self.subTest(args=args):
                    r = subprocess.run([out, *args], capture_output=True, check=True, timeout=5)
                    self.assertIn(b"passed", r.stdout)
                    self.assertIn(reason, r.stdout)

    def test_exact_wire_and_lift_transform(self):
        self.compile_and_run("stock5510_gt911_host.c", [((), b"wire/coords")])

    def test_main_lcd_key_idle_and_release(self):
        self.compile_and_run("stock5510_gt911_board.c",
                             [(("0",), b"GT911 NO ACK"), (("1",), b"LCD MISMATCH"),
                              (("2",), b"BUS NOT IDLE"), (("3",), b"board guard passed")])
