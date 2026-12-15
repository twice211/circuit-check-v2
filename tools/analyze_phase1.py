#!/usr/bin/env python3
"""Offline Phase 1 UART CSV checks. No serial device, network or third-party modules.

Use one unchanged wiring/configuration per file. Capture from the CSV header;
a headerless excerpt in the exact firmware column order is also recognized.
A clean report is about the supplied log only, not proof of a hardware test.
"""
import argparse
import csv
import json
import re
import statistics
import sys
from collections import Counter
from pathlib import Path

LEGACY = ("seq,pa4_raw,pa5_raw,pa4_mv,pa5_mv,delta_mv,vref_mv,samples,"
          "adc_status,connection,source").split(",")
DIAG = LEGACY + ("tick_ms,mode,pa4_discard,pa4_min,pa4_max,pa4_codes,"
                 "pa5_discard,pa5_min,pa5_max,pa5_codes,pa4_status,pa5_status").split(",")
CHANNELS = {"DUAL": ("pa4", "pa5"), "PA4_ONLY": ("pa4",), "PA5_ONLY": ("pa5",)}
MASK = (1 << 32) - 1
# A conservative logging guard for this firmware's 100 ms delay + UART/LCD time.
# It is not the ADC sampling time, nor a new electrical acceptance criterion.
MAX_STEP_MS = 1000


def check(condition, field):
    if not condition:
        raise ValueError(field)


def number(value, field, upper=4095):
    check(re.fullmatch(r"[0-9]{1,10}", value) and int(value) <= upper, field)
    return int(value)


def decode(row):
    """Validate one row, including C integer truncation and partial-error rules."""
    seq = number(row["seq"], "seq", MASK)
    vref = number(row["vref_mv"], "vref_mv", 3600)
    count = number(row["samples"], "samples", 32)
    check(vref >= 1800 and count in (10, 32), "vref_mv/samples")
    check(row["source"] == "REAL_ADC" and row["connection"] == "UNCONFIRMED",
          "source/connection")
    status = row["adc_status"]
    check(status in ("OK", "ERROR", "TIMEOUT"), "adc_status")
    diag = "mode" in row
    mode = row.get("mode", "DUAL")
    check(mode in CHANNELS, "mode")
    active = CHANNELS[mode]
    tick = None
    if diag:
        tick = number(row["tick_ms"], "tick_ms", MASK)
        for pin in CHANNELS["DUAL"]:
            allowed = ("OK", "TIMEOUT", "ERROR") if pin in active else ("SKIPPED",)
            check(row[pin + "_status"] in allowed, pin + "_status")
        states = [row[pin + "_status"] for pin in active]
        expected = "TIMEOUT" if "TIMEOUT" in states else "ERROR" if "ERROR" in states else "OK"
        check(status == expected, "adc_status mismatch")

    frame = dict(seq=seq, tick_ms=tick, status=status)
    for pin in CHANNELS["DUAL"]:
        if status != "OK" or pin not in active:
            check(not any(v for k, v in row.items() if k.startswith(pin + "_") and
                          not k.endswith("_status")), pin + " must be empty")
            continue
        raw = number(row[pin + "_raw"], pin + "_raw")
        mv = raw * vref // 4096
        check(number(row[pin + "_mv"], pin + "_mv") == mv, pin + "_mv mismatch")
        frame[pin] = dict(raw=raw, mv=mv)
        if diag:
            codes = [number(v, pin + "_codes") for v in row[pin + "_codes"].split(";")]
            check(len(codes) == count and sum(codes) // count == raw, pin + "_codes/mean")
            check(number(row[pin + "_min"], pin + "_min") == min(codes) and
                  number(row[pin + "_max"], pin + "_max") == max(codes), pin + "_min/max")
            frame[pin].update(discard=number(row[pin + "_discard"], pin + "_discard"),
                              codes=codes)

    if status == "OK" and mode == "DUAL":
        delta = frame["pa5"]["mv"] - frame["pa4"]["mv"]
        check(re.fullmatch(r"[+-]?[0-9]{1,4}", row["delta_mv"]) and
              int(row["delta_mv"]) == delta, "delta_mv mismatch")
        frame["delta_mv"] = delta
    else:
        check(not row["delta_mv"], "delta_mv must be empty")
    return (mode, vref, count), frame


def stats(values):
    if not values:
        return None
    center = statistics.median(values)
    return dict(min=min(values), max=max(values), mean=round(statistics.mean(values), 3),
                median=center, mad=statistics.median(abs(x - center) for x in values),
                pp=max(values) - min(values))


def over_limit(frames, pin, vref, threshold):
    """Only apply the disconnect target to channels explicitly selected by the operator."""
    hits = [f for f in frames if f[pin]["mv"] > threshold]
    summary = dict(threshold_mv=threshold, frames_over=len(hits),
                   first_lines=[f["line"] for f in hits[:10]])
    if frames:
        peak = max(frames, key=lambda f: f[pin]["mv"])
        summary["peak"] = dict(line=peak["line"], seq=peak["seq"],
                               tick_ms=peak["tick_ms"], **peak[pin])
        if peak["tick_ms"] is not None:
            # The discarded sample does NOT enter the mean. Count retained
            # outliers separately even when they disappear in the frame mean.
            def above(code):
                return code * vref // 4096 > threshold

            retained_peak = max(frames, key=lambda f: max(f[pin]["codes"]))
            discard_peak = max(frames, key=lambda f: f[pin]["discard"])
            # First retained position is AFTER the discard. A concentration
            # there is a clue to inspect, not proof of channel carry-over.
            by_position = [sum(above(f[pin]["codes"][i]) for f in frames)
                           for i in range(len(peak[pin]["codes"]))]
            summary.update(
                retained_peak_line=retained_peak["line"],
                discard_peak_line=discard_peak["line"],
                discard_max=discard_peak[pin]["discard"],
                discarded_over=sum(above(f[pin]["discard"]) for f in frames),
                retained_over=sum(by_position), retained_over_by_position=by_position,
                discard_only_frames=sum(above(f[pin]["discard"]) and not above(max(f[pin]["codes"]))
                                        for f in frames),
                hidden_frames=sum(f[pin]["mv"] <= threshold and above(max(f[pin]["codes"]))
                                  for f in frames),
                retained_max=max(retained_peak[pin]["codes"]))
    return summary


def analyze(lines, unplugged=None, threshold=50, require_600s=False):
    """Return a JSON-safe report; malformed rows are counted and break continuity."""
    header = config = previous = None
    headerless = False
    invalid_since_previous = False
    current_ms = longest_ms = 0
    continuity = Counter()
    statuses = Counter()
    failures = Counter()
    first_errors, frames, steps = [], [], []

    def anomaly(line, reason, category, count=1):
        continuity[category] += count
        if len(first_errors) < 10:
            first_errors.append({"line": line, "reason": reason})

    for line, text in enumerate(lines, 1):
        text = text.strip()
        if not text or (header is None and re.fullmatch(r"LCD ID:[0-9A-Fa-f]+", text)):
            continue
        try:
            cells = next(csv.reader([text], strict=True))
            if cells in (LEGACY, DIAG):
                if header is not None:
                    anomaly(line, "repeated CSV header", "repeated_headers")
                    current_ms = 0
                    previous = None
                header = cells
                continue
            if header is None:
                check(cells[0].isdigit() and len(cells) in (len(DIAG), len(LEGACY)),
                      "expected firmware CSV header")
                header = DIAG if len(cells) == len(DIAG) else LEGACY
                headerless = True
            check(len(cells) == len(header), "column count")
            row = dict(zip(header, cells))
            settings, frame = decode(row)
        except (ValueError, csv.Error) as error:
            anomaly(line, str(error), "invalid_rows")
            invalid_since_previous = True
            current_ms = 0
            continue

        if config is None:
            config = (settings, len(header))
        elif config != (settings, len(header)):
            raise ValueError(f"line {line}: split files by mode, VREF+, sample count and CSV schema")
        frame["line"] = line
        statuses[frame["status"]] += 1
        if frame["status"] == "OK":
            frames.append(frame)
        else:
            if len(first_errors) < 10:
                first_errors.append({"line": line, "reason": frame["status"]})
            if header == DIAG:
                for pin in CHANNELS[settings[0]]:
                    if row[pin + "_status"] != "OK":
                        failures[pin + "_" + row[pin + "_status"]] += 1

        if previous is not None:
            jump = (frame["seq"] - previous["seq"]) & MASK
            if jump == 0:
                anomaly(line, "duplicate seq", "duplicates")
            elif jump >= (1 << 31):
                anomaly(line, "seq went backwards or restarted", "backward_or_restart")
            elif jump > 1:
                anomaly(line, f"seq gap: {jump - 1}", "missing_seq", jump - 1)
            if header == DIAG:
                dt = (frame["tick_ms"] - previous["tick_ms"]) & MASK
                if not 0 < dt <= MAX_STEP_MS:
                    anomaly(line, "tick_ms stalled, reversed or gap > 1 s", "time_breaks")
                if (jump == 1 and 0 < dt <= MAX_STEP_MS and previous["status"] == "OK"
                        and frame["status"] == "OK" and not invalid_since_previous):
                    current_ms += dt
                    steps.append(dt)
                    longest_ms = max(longest_ms, current_ms)
                else:
                    current_ms = 0
        previous = frame
        invalid_since_previous = False

    if config is None:
        raise ValueError("no valid Phase 1 CSV rows; capture the firmware's CSV, not text mode")
    (mode, vref, count), width = config
    diag = width == len(DIAG)
    active = CHANNELS[mode]
    selected = CHANNELS["DUAL"] if unplugged == "both" else [unplugged] if unplugged else []
    if any(pin not in active for pin in selected):
        raise ValueError("requested unplugged channel not sampled in this mode")
    values = {pin: stats([f[pin]["mv"] for f in frames]) for pin in active}
    if mode == "DUAL":
        values["delta"] = stats([f["delta_mv"] for f in frames])
    limits = {pin: over_limit(frames, pin, vref, threshold) for pin in selected}
    clean = bool(frames) and not continuity and not (statuses["TIMEOUT"] or statuses["ERROR"])
    timed = diag and mode == "DUAL" and clean and longest_ms >= 600000
    flagged = not clean or any(s["frames_over"] for s in limits.values()) or (require_600s and not timed)
    return dict(scope="log only; no hardware acceptance", mode=mode, vref_mv=vref,
                samples=count, headerless=headerless, diagnostic=diag,
                statuses=dict(statuses), channel_failures=dict(failures),
                anomalies=dict(continuity), first_errors=first_errors,
                longest_ok_ms=longest_ms if diag else None, step_ms=stats(steps),
                dual_clean_600s=timed if diag else None, stats_mv=values,
                unplugged=limits, flagged=flagged)


def show(report):
    print("只分析日志，不判定硬件验收。", report["mode"], "VREF+ 配置",
          report["vref_mv"], "mV，平均次数", report["samples"])
    if report["headerless"]:
        print("未含表头，按固件原始列顺序解析。")
    print("状态:", report["statuses"], "通道失败:", report["channel_failures"],
          "格式/连续性异常:", report["anomalies"])
    for error in report["first_errors"]:
        print(f"  第 {error['line']} 行: {error['reason']}")
    if report["diagnostic"]:
        print("最长连续有效段 (ms):", report["longest_ok_ms"], "帧间隔 (ms):", report["step_ms"])
        print("双通道、全日志无中断且覆盖 600 s:", "是" if report["dual_clean_600s"] else "否")
    else:
        print("旧 CSV 无时间戳，不能判断连续时长。")
    for pin, values in report["stats_mv"].items():
        print(pin, "有效帧 (mV):", values)
    for pin, result in report["unplugged"].items():
        print(pin, f"帧平均值 > {result['threshold_mv']} mV: {result['frames_over']} 帧，"
              f"前 10 个超限行号: {result['first_lines']}")
        if "retained_over" in result:
            print(f"  丢弃首样超限 {result['discarded_over']} 次，保留样本超限 "
                  f"{result['retained_over']} 次，帧均值未超限但有保留样本超限 "
                  f"{result['hidden_frames']} 帧")
            print(f"  最大保留码 {result['retained_max']}（第 {result['retained_peak_line']} 行），"
                  f"最大丢弃码 {result['discard_max']}（第 {result['discard_peak_line']} 行）")
            print("  仅丢弃首样超限帧数:", result["discard_only_frames"],
                  "各保留位置超限次数（从第 1 个开始）:", result["retained_over_by_position"])
        print("  峰值帧:", result.get("peak"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="saved UART CSV (UTF-8, optional BOM)")
    parser.add_argument("--unplugged", choices=("pa4", "pa5", "both"),
                        help="only apply the limit to known unplugged input(s)")
    parser.add_argument("--threshold-mv", type=int, help="limit for --unplugged (default: 50)")
    parser.add_argument("--require-600s", action="store_true",
                        help="flag captures without 600 s of uninterrupted dual-channel OK data")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if args.threshold_mv is None:
        args.threshold_mv = 50
    elif not args.unplugged or not 0 <= args.threshold_mv <= 3600:
        parser.error("--threshold-mv requires --unplugged and a value in 0..3600")
    try:
        if not args.csv.is_file():
            parser.error("expected a saved CSV file, not a serial device or directory")
        with args.csv.open(encoding="utf-8-sig", newline="") as stream:
            report = analyze(stream, args.unplugged, args.threshold_mv, args.require_600s)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        show(report)
    return int(report["flagged"])


if __name__ == "__main__":
    sys.exit(main())
