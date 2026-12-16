"""Offline synthetic records only; never serial I/O."""
import csv
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from tools import check_resistance as tool


def capture(s=1638, x=819, state="NO_CONT?", reading="10000", frames=32):
    buf = io.StringIO()
    writer = csv.writer(buf)
    writer.writerow(tool.HEADER)
    for i in range(1, frames + 1):
        sv, xv = (s * 3300 // 4096), (x * 3300 // 4096)
        writer.writerow([i, s, x, sv, xv, xv-sv, 3300, 10, "OK", "UNCONFIRMED", "REAL_ADC",
                         (4294967145+122*i) % 2**32, "RESISTANCE",
                         4095, s, s, ";".join([str(s)]*10), 0, x, x, ";".join([str(x)]*10),
                         "OK", "OK", 10000, "" if i < 3 else reading, "WAIT" if i < 3 else state])
    return buf.getvalue().splitlines()


class ResistanceLogTests(unittest.TestCase):
    def test_short_open_grey_over_and_steady_log(self):
        for s, x, case in ((1365, 0, "wire"), (2048, 2048, "open"),
                           (1379, 40, "grey"), (2020, 1964, "over")):
            data = capture(s, x, tool.CASES[case], "")
            report = tool.inspect(data, case=case)
            self.assertTrue(report["steady_log"])
            self.assertIsNone(report["rx_ohm"])
            self.assertFalse(tool.inspect(data[:-1], case=case)["steady_log"])
        self.assertFalse(tool.inspect(capture(), case="wire")["steady_log"])

    def test_reject_mismatched_values_and_corruption(self):
        src = capture()
        for bad in (src[1:], src[:3]+src[4:], src+src, [], src[:2]+[src[2].replace(",WAIT", ",0,CONT?")]+src[3:],
                    src[:3]+capture(2048, 2048, "OPEN?", "")[3:],
                    capture(reading="9999"), capture(state="CONT?", reading=""),
                    capture(2048, 2048, "OPEN?", "1"),
                    [r.replace("RESISTANCE", "DUAL") for r in src]):
            with self.assertRaises(ValueError):
                tool.inspect(bad)
        for ref in (0, float("nan"), float("inf"), 100001):
            with self.assertRaises(ValueError):
                tool.inspect(src, known=ref)

    def test_cli_crlf_and_bom(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/"10k.csv"
            path.write_bytes(("\r\n".join(capture())+"\r\n").encode("utf-8-sig"))
            cmd = [sys.executable, tool.__file__, path, "--known-ohm", "10000"]
            report = json.loads(subprocess.check_output(cmd, text=True, timeout=10))
            self.assertEqual(report["median_error_pct"], 0)
            self.assertTrue(report["steady_log"])
