"""Synthetic drivers only. No serial, board, network or modem access."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

if __package__:
    from . import test_entry
else:
    import test_entry


def standalone_host(filename):
    with tempfile.TemporaryDirectory() as folder:
        exe=Path(folder)/"test"
        subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", test_entry.USER, test_entry.HERE/filename, "-o", exe],
                       check=True, timeout=30)
        subprocess.run([exe], check=True, timeout=10, capture_output=True)


class LocalTouch(unittest.TestCase):
    def test_tap_release_edges_and_wrap(self):
        standalone_host("local_touch_tap_host.c")

    def test_fixed_wire_no_unready_clear_or_wrong_pid_write(self):
        standalone_host("local_touch_wire_host.c")

    def test_full_application_at_5510_and_fail_closed(self):
        expected = [json.loads(s) for s in test_entry.FirmwareEntry().run_board("-DPROBE_DIAG_MODE=6")]
        for row in expected:
            row["firmware_version"] = "2.0-s2"
            del row["tick_ms"]
        with tempfile.TemporaryDirectory() as folder:
            for header in (*test_entry.HEADERS, "stm32f4xx_hal.h"):
                p = Path(folder) / header
                p.parent.mkdir(parents=True, exist_ok=True)
                p.touch()
            exe = Path(folder) / "test"
            subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", folder, "-I", test_entry.USER,
                            "-I", test_entry.USER.parent/"Drivers", "-DPROBE_DIAG_MODE=13",
                            "-DCC_LOCAL_STOCK5510_GT911_5D=1", test_entry.HERE/"mock_board.c", "-o", exe],
                           check=True, timeout=30)
            for scenario in range(7):
                with self.subTest(scenario=scenario):
                    wh=("480","272") if scenario==5 else ("800","480")
                    proc = subprocess.run([exe, *wh, str(scenario)], capture_output=True, timeout=10)
                    self.assertEqual(proc.returncode,0,proc.stderr.decode())
                    self.assertEqual(len(proc.stdout.split(b"\r\n")),len(expected)+1)
                    rows=[json.loads(line) for line in proc.stdout.splitlines()]
                    ticks=[row.pop("tick_ms") for row in rows]
                    self.assertEqual(rows,expected)
                    self.assertTrue(all(100<=(curr-prev)%2**32<=107 for prev,curr in zip(ticks,ticks[1:])))

    def test_build_requires_explicit_profile(self):
        script = test_entry.USER.parent/"gcc/build.py"
        for args in (["--mode","local-touch"], ["--mode","local","--touch-profile",
                     "stock-5510-gt911-5d-local"], ["--mode","local-touch","--touch-profile",
                     "stock-5510-gt911-5d-local","--csv"]):
            proc=subprocess.run([sys.executable,script,*args],capture_output=True,text=True,timeout=10)
            self.assertEqual(proc.returncode,2)
            self.assertRegex(proc.stderr,"local-touch (requires|uses NDJSON)")

    def test_hex_guard_beyond_sector_three(self):
        path=test_entry.USER.parent/"gcc/check_flash_hex.py"
        spec=importlib.util.spec_from_file_location("check_flash_hex",path)
        module=importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        def rec(kind,payload,offset=0):
            data=bytes([len(payload)])+offset.to_bytes(2,"big")+bytes([kind])+payload
            return ":"+(data+bytes([-sum(data)&255])).hex()
        head=rec(4,b"\x08\x00")
        vector=rec(0,b"\0\0\x02\x20\x01\0\0\x08")
        close=rec(0,b"\x7f",65535)
        beyond=rec(4,b"\x08\x01")+"\n"+rec(0,b"\x7f")
        eof=rec(1,b"")
        with tempfile.TemporaryDirectory() as folder:
            hx=Path(folder)/"touch.hex"
            hx.write_text("\n".join([head,vector,close,eof]))
            self.assertEqual(module.verify_local_touch_hex(hx),65536)
            for test in ([head,vector,beyond,eof],[head,vector,close],
                         [head,vector,vector,eof],[head,vector,close[:-2]+"13",eof]):
                hx.write_text("\n".join(test))
                with self.assertRaises(ValueError):
                    module.verify_local_touch_hex(hx)
