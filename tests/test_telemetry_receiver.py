"""Offline receiver contract tests. Every vector is synthetic, including REAL_ADC literals."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tools import telemetry_receiver as rx
from tools.telemetry_report import render


def wire(seq=1, red=2187, **updates):
    f = dict(device_id="cc-f407-01", firmware_version="2.0-s1", source="MOCK_ADC",
             mode="DUAL", seq=seq, tick_ms=seq * 120, vref_mv=3300, pa4_mv=1071, pa5_mv=red,
             delta_mv=red - 1071 if red is not None else None, valid=True, adc_status="OK",
             alarm="RETEST")
    if red is None:
        f.update(pa4_mv=None, valid=False, adc_status="TIMEOUT", alarm="ADC_ERROR")
    return json.dumps({**f, **updates})


def session(values, **opts):
    return rx.read_session((wire(n, mv) for n, mv in enumerate(values, 1)), "synthetic", **opts)


def csv_lines(fixture=False):
    header = rx.FIXTURE if fixture else rx.adc.DIAG
    row = dict(seq="42", tick_ms="500", mode="DUAL", source="REAL_ADC", adc_status="OK",
               connection="UNCONFIRMED", samples="10", vref_mv="3300", delta_mv="-825",
               fixture_state="RETEST")
    for pin, code in (("pa4", 1024), ("pa5", 0)):
        for field in ("raw", "discard", "min", "max"):
            row[pin + "_" + field] = str(code)
        row[pin + "_status"] = "OK"
        row[pin + "_mv"] = str(code * 3300 // 4096)
        row[pin + "_codes"] = ";".join([str(code)] * 10)
    return [",".join(header), ",".join(row[k] for k in header)]


class TestReceiver(unittest.TestCase):
    def test_schema(self):
        bad = [dict(seq=True), dict(seq=1.0), dict(tick_ms=-1), dict(vref_mv=3601), dict(valid=1),
               dict(red=3300), dict(red=-1), dict(pa4_mv=float("nan")), dict(delta_mv=float("inf")),
               dict(delta_mv=0), dict(delta_mv=1116.0), dict(alarm="SUSPECT_OPEN"),
               dict(adc_status="ERROR"), dict(mode="PA5_ONLY"), dict(source="OTHER"),
               dict(device_id="<script>"), dict(firmware_version=""), dict(extra="not allowed")]
        for fields in bad:
            with self.subTest(fields=fields), self.assertRaises(ValueError):
                rx.decode_json(wire(**fields))
        for raw in ['{}', '[]', "oops", wire()[:-1] + ',"seq":1}', '['*1024+']'*1024]:
            with self.assertRaises(ValueError):
                rx.decode_json(raw)

    def test_invalid_means_null_not_zero(self):
        for update in (dict(pa4_mv=0), dict(pa5_mv=0), dict(delta_mv=0), dict(adc_status="OK"),
                       dict(alarm="RETEST"), dict(valid=True)):
            with self.subTest(update=update), self.assertRaises(ValueError):
                rx.decode_json(wire(red=None, **update))
        r = session([2187, None])
        self.assertFalse(r["latest"]["valid"])
        self.assertEqual(r["errors"], 1)
        self.assertIsNone(r["latest"]["pa5_mv"])
        self.assertIn("采样失败", render(r))
        self.assertIn("—", render(r))

    def test_class_boundary(self):
        rx.decode_json(wire(red=50, alarm="SUSPECT_OPEN"))
        rx.decode_json(wire(red=2450, alarm="NORMAL"))
        rx.decode_json(wire(red=3299))
        for red, state in ((51, "SUSPECT_OPEN"), (2451, "NORMAL"), (1899, "NORMAL")):
            with self.assertRaises(ValueError):
                rx.decode_json(wire(red=red, alarm=state))

    def test_continuity(self):
        for raw in [wire(1), wire(3), wire(0), wire(2, tick_ms=120), wire(2, tick_ms=1121),
                    wire(2, device_id="other"), wire(2, source="REAL_ADC"),
                    wire(2, firmware_version="2.0-s2"), wire(2, vref_mv=3350)]:
            with self.assertRaisesRegex(ValueError, "line 2:"):
                rx.read_session([wire(), raw], "synthetic")
        wrapped = [wire(rx.adc.MASK, tick_ms=rx.adc.MASK - 5), wire(0, tick_ms=4)]
        self.assertEqual(rx.read_session(wrapped, "synthetic")["elapsed_ms"], 10)

    def test_origin(self):
        with self.assertRaises(ValueError):
            rx.read_session([wire()], "recorded")
        output = render(rx.read_session([wire(source="REAL_ADC")], "synthetic"))
        self.assertIn("合成输入，非实测", output)
        self.assertIn("非实时上云", output)
        self.assertNotIn("<script", output)
        self.assertNotIn("http", output.replace("http-equiv", ""))
        self.assertIn("default-src 'none'", output)
        self.assertEqual(output.count("<svg"), 1)

    def test_threshold_confirmation_and_error_recovery(self):
        r = session([0, 50, None, 50, 50, 50, 99, 100, None, 100, 100, 100])
        self.assertFalse(r["low_active"])
        self.assertEqual([(e["event"], e["seq"]) for e in r["events"]],
                         [("ADC_FAIL", 3), ("ADC_RESUME", 4), ("START", 6), ("ADC_FAIL", 9),
                          ("ADC_RESUME", 10), ("CLEAR", 12)])
        self.assertTrue(session([1, 0, 0, None, None])["low_active"])
        self.assertTrue(session([10, 10, 90, 90, 95], low=15, recover=95, confirm=2)["low_active"])
        self.assertFalse(session([0, 0, 51, 0, 0])["low_active"])

    def test_bounded_storage(self):
        r = session([0, 2200] * 75, history=4, confirm=1)
        self.assertEqual(r["transitions"], 150)
        self.assertEqual(len(r["events"]), 64)
        self.assertEqual([f["seq"] for f in r["history"]], [147, 148, 149, 150])
        self.assertEqual(r["latest"]["seq"], 150)
        self.assertEqual(r["elapsed_ms"], 149 * 120)

    def test_csv_preserves_missing_data_and_checks_codes(self):
        for fixture in (True, False):
            data = csv_lines(fixture)
            r = rx.read_session(data, "synthetic", "dual")
            self.assertEqual(r["latest"]["alarm"], "RETEST" if fixture else None)
            self.assertEqual(r["latest"]["delta_mv"], -825)
            self.assertIsNone(r["latest"]["device_id"])
            with self.assertRaises(ValueError):
                rx.read_session([data[0], data[1].replace("1024;1024", "0;1024")], "synthetic", "dual")
        with self.assertRaises(ValueError):
            rx.read_session(csv_lines()[1:], "synthetic", "dual")

    def test_empty_and_config(self):
        for settings in [dict(history=0), dict(history=4097), dict(confirm=0), dict(low=-1),
                         dict(low=100, recover=100), dict(recover=3300)]:
            with self.assertRaises(ValueError):
                session([100], **settings)
        for inputs in ([], ["LCD ID:9109\n"], [" " * 3000]):
            with self.assertRaises(ValueError):
                rx.read_session(inputs, "synthetic")

    def test_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "合成测试.ndjson"
            out = p.with_suffix(".html")
            p.write_bytes(("\ufeffLCD ID:1234\r\n" + wire() + "\r\n").encode("utf-8"))
            cmd = [sys.executable, rx.__file__, str(p), "--origin", "synthetic",
                   "--html", str(out), "--json"]
            result = subprocess.run(cmd, capture_output=True, check=True, timeout=10)
            self.assertEqual(json.loads(result.stdout)["latest"]["seq"], 1)
            self.assertIn("合成输入", out.read_text(encoding="utf-8"))
            self.assertEqual(subprocess.run(cmd, capture_output=True, timeout=10).returncode, 2)
            p.write_text(wire(red=None), encoding="utf-8")
            self.assertEqual(subprocess.run(cmd[:-3], capture_output=True, timeout=10).returncode, 1)


if __name__ == "__main__":
    unittest.main()
