"""Phase 1 sensitivity study. Never reads serial ports or creates measurement data."""

import argparse
import math
from pathlib import Path
import re
import subprocess

PULL = 470_000
CASES = ("h5", "h25", "h100", "hpulse")  # held voltages in pa5.cir


def loaded_probes(series_ohm, pull_ohm=PULL):
    """ADC pin voltages: two identical loads on a 3 x 10 kOhm ladder."""
    # KCL after multiplying by 10 kOhm: k*X - A = 3.3; k*A - X = 0.
    k = 2 + 10_000 / (series_ohm + pull_ohm)
    a = 3.3 / (k * k - 1)
    gain = pull_ohm / (series_ohm + pull_ohm)
    return k * a * gain, a * gain


def displayed_mv(retained_volts):
    """Ideal 12-bit flooring ADC; reproduce both integer divisions in firmware."""
    codes = [min(4095, max(0, math.floor(v * 4096 / 3.3))) for v in retained_volts]
    return (sum(codes) // len(codes)) * 3300 // 4096


def simulate():
    # The switch opens near 24.86 us. Read the *held* value after it opens,
    # before it closes again at 32 us. First sample is discarded as in firmware.
    commands = [
        f".meas tran {node}_{i} find v({node}) at={25 + i*30}u"
        for node in CASES for i in range(11)
    ]
    deck = Path(__file__).with_name("pa5.cir").read_text(encoding="ascii")
    deck = deck.replace("* EXTRA_MEASURES", "\n".join(commands))
    result = subprocess.run(["ngspice", "-n", "-b"], input=deck, text=True,
                            capture_output=True, timeout=30)
    stdout = result.stdout
    if result.returncode or "error" in result.stderr.lower():
        raise RuntimeError(result.stderr or stdout)
    values = {key: float(val) for key, val in re.findall(
        r"^(\w+)\s*=\s*([+\-\d.eE]+)", stdout, re.MULTILINE)}
    # Independent DC check. No fit against the hardware record.
    for key, expected in zip(("x_direct", "a_direct", "red_series", "black_series"),
                             loaded_probes(0) + loaded_probes(1000)):
        if not math.isclose(values[key], expected, abs_tol=1e-6):
            raise ValueError(f"{key} differs from the analytical solution")
    return {node: [values[f"{node}_{i}"] for i in range(11)] for node in CASES}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ngspice", action="store_true", help="also run the switched RC deck")
    args = parser.parse_args()
    print("THEORY ONLY | 3.300 V, ideal ladder, 470 kohm pulldowns")
    for series in (0, 1000):
        red, black = loaded_probes(series)
        print(f"series={series} ohm: PA5={red:.6f} V PA4={black:.6f} V "
              f"difference={red-black:.6f} V")
    for mv in (50, 341, 910):
        print(f"{mv} mV steady equivalent: {mv * 1e6 / PULL:.1f} nA")
    if args.ngspice:
        traces = simulate()
        print("NGSPICE SIMULATION ONLY | DC checked within 1 uV; initial hold 1.1 V")
        print("case: discard mV | 10 retained mV | ideal integer frame mV")
        for name, trace in traces.items():
            kept = " ".join(f"{v*1000:.3f}" for v in trace[1:])
            print(f"{name}: {trace[0]*1000:.3f} | {kept} | {displayed_mv(trace[1:])}")


if __name__ == "__main__":
    main()
