#!/usr/bin/env python3
"""Validate one saved CircuitCheck UART session and generate an offline report.

No device access, sockets, network clients or third-party packages. The operator
must label the capture origin: REAL_ADC alone cannot prove a physical test.
"""
import argparse
import csv
import json
import re
from collections import deque
from pathlib import Path

if __package__:
    from . import analyze_phase1 as adc
else:
    import analyze_phase1 as adc

KEYS = set(("device_id firmware_version source mode seq tick_ms vref_mv "
            "pa4_mv pa5_mv delta_mv valid adc_status alarm").split())
VOLTAGES = ("pa4_mv", "pa5_mv", "delta_mv")
FIXTURE = adc.DIAG + ["fixture_state"]
ORIGINS = {"recorded": "历史回放 · 操作者标注为实板记录", "synthetic": "软件测试 · 合成输入，非实测"}
check = adc.check


def integer(value, low, high):
    return type(value) is int and low <= value <= high


def unique(pairs):
    obj = dict(pairs)
    check(len(obj) == len(pairs), "duplicate key")
    return obj


def decode_json(text):
    """Reject rather than coerce strings, floats, booleans or absent readings."""
    try:
        f = json.loads(text, object_pairs_hook=unique)
    except (ValueError, RecursionError) as exc:
        raise ValueError("invalid JSON or duplicate key") from exc
    check(type(f) is dict and f.keys() == KEYS, "unexpected fields")
    for key in ("device_id", "firmware_version"):
        check(isinstance(f[key], str) and re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.-]{0,31}", f[key]), key)
    check(f["mode"] == "DUAL" and f["source"] in ("REAL_ADC", "MOCK_ADC"), "mode/source")
    for key in ("seq", "tick_ms"):
        check(integer(f[key], 0, adc.MASK), key)
    check(integer(f["vref_mv"], 1800, 3600), "vref_mv")
    check(type(f["valid"]) is bool, "valid")
    if not f["valid"]:
        check(f["adc_status"] in ("TIMEOUT", "ERROR") and f["alarm"] == "ADC_ERROR"
              and all(f[k] is None for k in VOLTAGES), "failure must clear voltages")
        return f
    check(f["adc_status"] == "OK" and f["alarm"] in ("RETEST", "NORMAL", "SUSPECT_OPEN"),
          "adc_status/alarm")
    for pin in VOLTAGES[:2]:
        check(integer(f[pin], 0, 4095 * f["vref_mv"] // 4096), pin)
    check(type(f["delta_mv"]) is int and f["delta_mv"] == f["pa5_mv"] - f["pa4_mv"],
          "delta_mv mismatch")
    if f["alarm"] != "RETEST":
        check(900 <= f["pa4_mv"] <= 1300 and
              (1900 <= f["pa5_mv"] <= 2450 if f["alarm"] == "NORMAL" else f["pa5_mv"] <= 50),
              "fixture alarm disagrees with voltages")
    return f


def decode_csv(cells, header):
    """Validate with the original Phase 1 C integer rules. Never invent a device ID."""
    check(len(cells) == len(header), "CSV column count")
    row = dict(zip(header, cells))
    (mode, vref, samples), f = adc.decode(row)
    check(mode == "DUAL", "expected DUAL")
    alarm = row.get("fixture_state")
    check(alarm in (None, "NORMAL", "SUSPECT_OPEN", "RETEST"), "fixture_state")
    valid = f["status"] == "OK"
    check(valid or alarm in (None, "RETEST"), "invalid fixture_state on ADC failure")
    return dict(device_id=None, firmware_version=None, mode=mode, source=row["source"],
                seq=f["seq"], tick_ms=f["tick_ms"], vref_mv=vref, valid=valid,
                adc_status=f["status"], alarm=alarm, pa5_mv=f["pa5"]["mv"] if valid else None,
                pa4_mv=f["pa4"]["mv"] if valid else None, delta_mv=f.get("delta_mv")), samples


class Receiver:
    """Single boot/session. Keep at most N points and 64 transition records."""

    def __init__(self, origin, history=512, low=50, recover=100, confirm=3):
        check(origin in ORIGINS, "origin required")
        check(integer(history, 1, 4096), "history must be 1..4096")
        check(integer(low, 0, 3598) and integer(recover, low + 1, 3599),
              "expected 0 <= low < recover < 3600 mV")
        check(integer(confirm, 1, 1000), "confirm must be 1..1000")
        self.origin, self.low, self.recover, self.confirm = origin, low, recover, confirm
        self.history, self.events = deque(maxlen=history), deque(maxlen=64)
        self.total = self.errors = self.elapsed = self.transitions = self.pending = 0
        self.active = False

    def append(self, frame):
        """Input must already have passed decode_json/decode_csv."""
        f = frame.copy()
        check(self.origin == "synthetic" or f["source"] == "REAL_ADC", "mock cannot be recorded")
        check(self.recover < f["vref_mv"], "recovery outside VREF+")
        prev = self.history[-1] if self.history else None
        if prev:
            check(all(f[k] == prev[k] for k in ("device_id", "firmware_version", "source", "vref_mv")),
                  "split sessions by device, firmware, source and reference")
            check((f["seq"] - prev["seq"]) & adc.MASK == 1, "sequence break; split sessions")
            dt = (f["tick_ms"] - prev["tick_ms"]) & adc.MASK
            check(0 < dt <= adc.MAX_STEP_MS, "timestamp break; split sessions")
            self.elapsed += dt
        self.total += 1
        f["elapsed_ms"] = self.elapsed
        self.history.append(f)

        def event(name):
            self.transitions += 1
            self.events.append(dict(event=name, seq=f["seq"], elapsed_ms=self.elapsed,
                                    pa5_mv=f["pa5_mv"]))

        if not f["valid"]:
            self.errors += 1
            self.pending = 0
            if not prev or prev["valid"]:
                event("ADC_FAIL")
            return  # A lost measurement is never evidence of recovery.
        if prev and not prev["valid"]:
            event("ADC_RESUME")
        hit = f["pa5_mv"] >= self.recover if self.active else f["pa5_mv"] <= self.low
        self.pending = self.pending + 1 if hit else 0
        if self.pending == self.confirm:
            self.active = not self.active
            self.pending = 0
            event("START" if self.active else "CLEAR")

    def snapshot(self):
        check(self.total > 0, "empty capture")
        return dict(origin=self.origin, origin_label=ORIGINS[self.origin], replay=True,
                    frames=self.total, errors=self.errors,
                    elapsed_ms=self.elapsed, low_mv=self.low, recover_mv=self.recover,
                    confirm=self.confirm, low_active=self.active, pending=self.pending,
                    latest=self.history[-1].copy(), history=[f.copy() for f in self.history],
                    transitions=self.transitions, events=[e.copy() for e in self.events])


def read_session(lines, origin, fmt="ndjson", **settings):
    check(fmt in ("ndjson", "dual"), "unknown format")
    rx = Receiver(origin, **settings)
    header = samples = None
    for n, text in enumerate(lines, 1):
        try:
            check(len(text) <= 2048, "line too long")
            text = text.strip()
            if not text or (not rx.total and header is None and re.fullmatch(r"LCD ID:[0-9a-fA-F]+", text)):
                continue
            if fmt == "ndjson":
                f = decode_json(text)
            else:
                cells = next(csv.reader([text], strict=True))
                if header is None:
                    check(cells in (adc.DIAG, FIXTURE), "DUAL or fixture CSV header required")
                    header = cells
                    continue
                f, count = decode_csv(cells, header)
                check(samples is None or count == samples, "samples changed")
                samples = count
            rx.append(f)
        except (ValueError, csv.Error) as exc:
            raise ValueError(f"line {n}: {exc}") from exc
    return rx.snapshot()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("file", type=Path)
    p.add_argument("--origin", required=True, choices=ORIGINS)
    p.add_argument("--format", choices=("ndjson", "dual"), default="ndjson")
    p.add_argument("--low-mv", type=int, default=50)
    p.add_argument("--recover-mv", type=int, default=100)
    p.add_argument("--confirm", type=int, default=3)
    p.add_argument("--history", type=int, default=512)
    p.add_argument("--html", type=Path, help="new self-contained HTML file (never overwritten)")
    p.add_argument("--json", action="store_true", help="print snapshot including history")
    args = p.parse_args()
    try:
        check(args.file.is_file(), "expected saved UART file")
        with args.file.open(encoding="utf-8-sig") as stream:
            r = read_session(iter(lambda: stream.readline(2049), ""), args.origin, args.format,
                             history=args.history, low=args.low_mv, recover=args.recover_mv,
                             confirm=args.confirm)
        if args.html:
            if __package__:
                from .telemetry_report import render
            else:
                from telemetry_report import render
            html = render(r)
            with args.html.open("x", encoding="utf-8") as out:
                out.write(html)
    except (OSError, ValueError) as exc:
        p.error(str(exc))
    if args.json:
        print(json.dumps(r, ensure_ascii=False, allow_nan=False))
    else:
        print(ORIGINS[args.origin], f'| {r["frames"]} 帧 | {r["elapsed_ms"]/1000:.3f} s | '
              f'ADC 异常 {r["errors"]} 帧 | 状态变化 {r["transitions"]} 次')
    return int(r["errors"] > 0)


if __name__ == "__main__":
    raise SystemExit(main())
