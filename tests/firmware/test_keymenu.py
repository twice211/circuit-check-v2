"""Native, synthetic board tests: no serial, hardware, or touch accesses."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[1] / "firmware"
PHASE1 = PROJECT / "phase1"


class KeyMenuTest(unittest.TestCase):
    def test_original_key_bsp(self):
        key = PROJECT / "ec200u-demo/Drivers/BSP/KEY"
        header = (key / "key.h").read_text(encoding="gb18030")
        pins = (key / "key.c").read_text(encoding="gb18030")
        for n, pin in enumerate((4, 3, 2)):
            self.assertRegex(header, rf"KEY{n}_GPIO_PORT\s+GPIOE\b")
            self.assertRegex(header, rf"KEY{n}_GPIO_PIN\s+GPIO_PIN_{pin}\b")
            self.assertIn(f"KEY{n} == 0", pins)
        self.assertGreaterEqual(pins.count("gpio_init_struct.Pull = GPIO_PULLUP;"), 3)

    def test_keys_locked_menu_and_lcd(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in ("SYSTEM/sys/sys.h", "SYSTEM/usart/usart.h",
                         "SYSTEM/delay/delay.h", "BSP/LCD/lcd.h"):
                path = Path(folder) / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            exe = Path(folder) / "test"
            subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-DPROBE_DIAG_MODE=8", "-I", folder, "-I", PHASE1 / "User",
                            "-I", PHASE1 / "Drivers", HERE / "keymenu_host.c", "-o", exe],
                           check=True, timeout=30)
            for w, h in ((320, 240), (480, 272), (480, 320), (800, 480), (240, 320)):
                with self.subTest(width=w, height=h):
                    env = os.environ.copy()
                    env.pop("KEYMENU_RGB565", None)
                    frame = Path(folder) / f"{w}x{h}.bin"
                    env["KEYMENU_RGB565"] = str(frame)
                    p = subprocess.run([exe, str(w), str(h)], env=env, check=True,
                                       capture_output=True, text=True, timeout=5)
                    status = "DRAWN" if w >= 320 else "UNSUPPORTED_SIZE"
                    self.assertEqual(p.stdout, f"KEYMENU lcd=0xABCD size={w}x{h} ui={status} "
                                     "touch=OFF measure=LOCKED 4g=OFF\n")
                    self.assertEqual(frame.exists(), w >= 320)
                    if frame.exists():
                        self.assertEqual(frame.stat().st_size, 2*w*h)

    def test_adc_options_rejected(self):
        for opts in (["--csv"], ["--samples", "10"], ["--vref-mv", "3300"]):
            proc = subprocess.run(["python3", PHASE1 / "gcc/build.py", "--mode", "keymenu", *opts],
                                  capture_output=True, text=True, timeout=5)
            self.assertEqual(proc.returncode, 2)
            self.assertIn("keymenu never samples ADC", proc.stderr)
