#!/usr/bin/env python3
"""Offline replay of saved DUAL/fixture CSVs with the firmware's own C classifier.

Run from a source checkout with Python 3 and host cc. One uninterrupted recording
per file; each starts with a fresh filter. No UART, network, or hardware access.
"""
import argparse
import csv
import json
import re
import subprocess
import tempfile
from collections import Counter
from pathlib import Path

if __package__:
    from . import analyze_phase1 as adc
else:
    import analyze_phase1 as adc

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = adc.DIAG + ["fixture_state"]
STATES = ("RETEST", "NORMAL", "SUSPECT_OPEN")


def build_classifier(folder):
    exe = Path(folder) / "fixture_host"
    subprocess.run(["cc", "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I", ROOT / "firmware/phase1/User", ROOT / "tests/firmware/fixture_host.c",
                    "-o", exe], check=True, timeout=30)
    return exe


def classify(exe, frames):
    """A new process per capture: never carry evidence across files."""
    data = "".join(f"{valid} {pa5} {pa4}\n" for valid, pa5, pa4 in frames)
    result = subprocess.run([exe], input=data, capture_output=True, text=True,
                            check=True, timeout=30)
    states = result.stdout.splitlines()
    adc.check(len(states) == len(frames) and all(s in STATES for s in states), "classifier output")
    return states


def replay(exe, lines):
    header = config = previous = None
    frames, reported = [], []
    for lineno, text in enumerate(lines, 1):
        text = text.strip()
        if not text or (header is None and re.fullmatch(r"LCD ID:[0-9A-Fa-f]+", text)):
            continue
        try:
            cells = next(csv.reader([text], strict=True))
            if header is None:
                if cells in (adc.DIAG, FIXTURE):
                    header = cells
                    continue
                header = FIXTURE if len(cells) == len(FIXTURE) else adc.DIAG
            adc.check(len(cells) == len(header), "expected DUAL or fixture CSV")
            row = dict(zip(header, cells))
            settings, frame = adc.decode(row)
            adc.check(settings[0] == "DUAL", "DUAL required")
            adc.check(config is None or settings == config, "VREF+ or sample count changed")
            config = settings
            if previous is None:
                first_seq = frame["seq"]
            else:
                adc.check((frame["seq"] - previous["seq"]) & adc.MASK == 1, "sequence break")
                dt = (frame["tick_ms"] - previous["tick_ms"]) & adc.MASK
                adc.check(0 < dt <= adc.MAX_STEP_MS, "timestamp break")
            previous = frame
            if header == FIXTURE:
                adc.check(row["fixture_state"] in STATES, "invalid fixture_state")
                reported.append(row["fixture_state"])
            if frame["status"] == "OK":
                frames.append((1, frame["pa5"]["mv"], frame["pa4"]["mv"]))
            else:
                frames.append((0, 0, 0))  # fault, not a measured zero
        except (ValueError, csv.Error) as exc:
            raise ValueError(f"line {lineno}: {exc}") from exc

    adc.check(frames, "empty capture")
    states = classify(exe, frames)
    # An excerpt can start with a previously confirmed state. Its first two
    # outputs may depend on absent frames. By the third, history is known.
    start = 0 if first_seq == 1 else 2
    compared = list(zip(reported[start:], states[start:]))
    return dict(frames=len(frames), adc_errors=sum(not v for v, _, _ in frames),
                replay=dict(Counter(states)), fixture_log=bool(reported),
                compared=len(compared), mismatches=sum(a != b for a, b in compared))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", type=Path, nargs="+")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    reports = []
    try:
        with tempfile.TemporaryDirectory() as folder:
            exe = build_classifier(folder)
            for path in args.files:
                if not path.is_file():
                    parser.error("expected a saved CSV file")
                with path.open(encoding="utf-8-sig", newline="") as stream:
                    reports.append(dict(file=path.name, **replay(exe, stream)))
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        parser.error(str(exc))
    if args.json:
        print(json.dumps(reports, ensure_ascii=False, indent=2))
    else:
        print("仅离线回放；每个文件独立起算，不代表新固件上板验证。")
        for r in reports:
            print(r["file"], r["frames"], "帧，ADC 异常", r["adc_errors"], "帧，回放", r["replay"])
            if r["fixture_log"]:
                print("  与串口状态对照", r["compared"], "帧，不一致", r["mismatches"], "帧")
    return int(any(r["adc_errors"] or r["mismatches"] or
                   (r["fixture_log"] and not r["compared"]) for r in reports))


if __name__ == "__main__":
    raise SystemExit(main())
