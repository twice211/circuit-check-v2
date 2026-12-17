#!/usr/bin/env python3
"""Inspect one fixed-resistance CSV, from boot, offline. No device or network access."""
import argparse
import csv
from collections import Counter
import json
import math
from pathlib import Path
import re

if __package__:
    from . import analyze_phase1 as adc
else:
    import analyze_phase1 as adc

HEADER = adc.DIAG + ["rref_ohm", "rx_ohm", "ohm_state"]
CASES = {"wire": "CONT?", "open": "OPEN?", "over": "OVER", "grey": "GREY"}


def burst(codes, r1):
    data = sorted(codes)
    if r1 and 16 < data[-1]-data[0] <= 64:
        low, high = data[-1]-data[1] <= 16, data[-2]-data[0] <= 16
        if low != high:
            data = data[1:] if low else data[:-1]
    return sum(data)//len(data), data[-1]-data[0]


def classify(s, x, ref):
    if not (1250 <= s <= 2200 and x <= s+8 and 3890 <= 3*s-x <= 4300):
        return "INVALID"
    d, n = s-x, ref*x
    if d <= 8:
        return "OPEN?"
    return "CONT?" if n <= 150*d else "GREY" if n < 500*d else "OVER" if n > 100000*d else "NO_CONT?"


def inspect(lines, case=None, known=None):
    """Reject partial, damaged or mixed-mode files instead of reporting a clean subset."""
    adc.check(known is None or (case is None and math.isfinite(known) and 500 <= known <= 100000),
              "known resistance outside display range or incompatible case")
    expected = "NO_CONT?" if known is not None else CASES.get(case)
    adc.check(case is None or expected is not None, "unsupported case")
    has_header = False
    previous = config = anchor = None
    count = 0
    readings, s_codes, x_codes, states = [], [], [], []
    for line, text in enumerate(lines, 1):
        text = text.strip()
        if not text or (not has_header and re.fullmatch(r"LCD ID:[a-fA-F0-9]+", text)):
            continue
        try:
            fields = next(csv.reader([text], strict=True))
            if not has_header:
                adc.check(fields == HEADER, "expected RESISTANCE header")
                has_header = True
                continue
            adc.check(len(fields) == len(HEADER), "field count")
            row = dict(zip(HEADER, fields))
            adc.check(row["mode"] in ("RESISTANCE", "RESISTANCE_R1"), "wrong mode or repeated header")
            ref = adc.number(row["rref_ohm"], "rref_ohm", 10100)
            # Reuse DUAL channel validation on a copy, after checking the mode above.
            (_, vref, samples), f = adc.decode(dict(row, mode="DUAL"))
            adc.check(ref >= 9900 and 3150 <= vref <= 3450, "fixture config")
            if config is None:
                config = (ref, vref, samples, row["mode"])
                adc.check(f["seq"] == 1, "start capture at boot")
            adc.check(config == (ref, vref, samples, row["mode"]), "mixed configs")
            if previous:
                adc.check((f["seq"] - previous["seq"]) & adc.MASK == 1, "sequence discontinuity")
                adc.check(0 < ((f["tick_ms"] - previous["tick_ms"]) & adc.MASK)
                          <= adc.MAX_STEP_MS, "tick discontinuity")
            previous = f
            state = row["ohm_state"]
            candidate = "INVALID"
            if f["status"] == "OK":
                s, x = f["pa4"]["raw"], f["pa5"]["raw"]
                s_codes.append(s)
                x_codes.append(x)
                raw_state = classify(s, x, ref)
                r1 = row["mode"] == "RESISTANCE_R1"
                s, ss = burst(f["pa4"]["codes"], r1)
                x, xs = burst(f["pa5"]["codes"], r1)
                candidate = classify(s, x, ref)
                if raw_state == "INVALID" or candidate == "INVALID":
                    candidate = "INVALID"
                elif candidate != raw_state or max(ss, xs) > 16:
                    candidate = "UNSTABLE"
                d, n = s-x, ref*x
            if candidate in ("INVALID", "UNSTABLE"):
                anchor, count = None, 0
                label = candidate
            else:
                if (not anchor or candidate != anchor[0] or abs(s - anchor[1]) > 16
                        or abs(x - anchor[2]) > 16):
                    anchor, count = (candidate, s, x), 0
                count += 1
                label = "WAIT" if count < 3 else candidate
            adc.check(state == label, "state inconsistent with the ADC history")
            if state == "NO_CONT?":
                value = adc.number(row["rx_ohm"], "rx_ohm", 100000)
                adc.check(value == (n+d//2)//d, "estimate does not match raw codes")
                readings.append(value)
            else:
                adc.check(not row["rx_ohm"], "stale numeric result")
            states.append(state)
        except (csv.Error, ValueError) as err:
            raise ValueError(f"line {line}: {err}") from err
    adc.check(bool(states), "no frames")
    summary = dict(scope="offline log inspection only; not hardware acceptance",
                   rref_ohm=config[0], vref_mv=config[1], samples=config[2], frames=len(states),
                   states=dict(Counter(states)), pa4_raw=adc.stats(s_codes),
                   pa5_raw=adc.stats(x_codes), rx_ohm=adc.stats(readings))
    if expected:
        summary["expected"] = expected
        summary["steady_log"] = (len(states) >= 32 and states[:2] == ["WAIT"]*2
                                 and all(label == expected for label in states[2:]))
    if known is not None:
        summary["known_ohm"] = known
        summary["median_error_pct"] = (round((summary["rx_ohm"]["median"]/known-1)*100, 3)
                                        if readings else None)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="unmodified CSV from boot, one DUT per file")
    expect = parser.add_mutually_exclusive_group()
    expect.add_argument("--case", choices=CASES)
    expect.add_argument("--known-ohm", type=float, help="DMM reading in ohms (500..100000)")
    args = parser.parse_args()
    try:
        with args.log.open(encoding="utf-8-sig", newline="") as stream:
            report = inspect(stream, args.case, args.known_ohm)
    except (OSError, ValueError) as err:
        parser.error(str(err))
    print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
