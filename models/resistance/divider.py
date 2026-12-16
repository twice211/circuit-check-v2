#!/usr/bin/env python3
"""Synthetic DC front-end and error sensitivity, NOT a measurement or ADC guarantee."""
import argparse
from itertools import product
from pathlib import Path
import re
import subprocess

BOARD = 3.3
STEP = BOARD / 4096
OPEN = 1e15
RS = 1000
DUTS = (0.001, 100, 240, 510, 1000, 4700, 10000, 47000, 100000, 220000, OPEN)


def nodes(rx, ref=10000, pd=OPEN, i4=0.0, i5=0.0, top=10000, bottom=10000):
    """Return pin voltages after the 1k sense resistors, for PA4 then PA5."""
    f = pd / (pd + RS)
    g = 1 / ref
    a = 1 / top + 1 / bottom + g + 1 / (pd + RS)
    b = 1 / rx + g + 1 / (pd + RS)
    u, v = BOARD / top - f*i4, -f*i5
    det = a*b - g*g
    s = (u*b + v*g) / det
    x = (v*a + u*g) / det
    return f * (s - RS*i4), f * (x - RS*i5)


def spice(rx, ref=10000, pd=OPEN, i4=0.0, i5=0.0):
    deck = Path(__file__).with_name("fixed.cir").read_text(encoding="ascii")
    deck = re.sub(r"^\.param .*", f".param RREF={ref} RX={rx} RPD={pd} IL4={i4} IL5={i5}",
                  deck, flags=re.M)
    sim = subprocess.run(["ngspice", "-n", "-b"], input=deck, text=True, capture_output=True,
                         check=True, timeout=15)
    values = re.findall(r"^v\(pa[45]\)\s*=\s*(\S+)", sim.stdout, re.M)
    if len(values) != 2:
        raise ValueError("ngspice did not return both pin voltages")
    return tuple(map(float, values))


def corners(rx, leakage=0):
    """Discrete sensitivity cases, not a certified accuracy interval."""
    currents = (-leakage, leakage) if leakage else (0,)
    errors = []
    for top, bottom, rref, a, b, e4, e5 in product(
            (9900, 10100), (9900, 10100), (9900, 10100),
            currents, currents, (-5, 5), (-5, 5)):
        s, x = nodes(rx, rref, OPEN, a, b, top, bottom)
        s, x = int(s/STEP) + e4, int(x/STEP) + e5
        if s - x <= 8:
            raise ValueError("unresolved denominator")
        # Here the processor assumes nominal Rref. Retain the mathematical
        # value for sensitivity, even if the display would reject the result.
        errors.append(100*(10000 * x / (s-x) / rx - 1))
    return min(errors), max(errors)


def report(run_spice):
    print("SYNTHETIC DC MODEL / NO BOARD / NO TRANSIENT OR CERTIFIED PRECISION")
    print("Rref=10000, Rs=1000 each, BOTH pull-downs physically removed unless shown")
    print("DUT(ohm)      S(V)    X(V)  Scode Xcode   D    470k left: apparent ohm")
    for rx in DUTS:
        s, x = nodes(rx)
        ns, nx = int(s / STEP), int(x / STEP)
        a, b = nodes(rx, pd=470000)
        loaded = 10000*b/(a-b)
        equivalent = 1/(1/rx + 1/471000)
        assert abs(loaded-equivalent) <= 1e-7 * max(1, equivalent)
        print(f"{rx:10g} {s:8.5f} {x:8.5f} {ns:5} {nx:5} {ns-nx:4} {loaded:19.3f}")
    print("Thevenin 1.65V / 5k. Compare Rref only; delivered firmware is 10k only.")
    print("Rref(ohm)  Ishort(uA)  X LSB near 0(ohm)   D(1k) D(4.7k) D(10k) D(47k) D(100k)")
    for ref in (2400, 4700, 10000, 20000):
        current = 1.65 / (5000 + ref)
        d = [int(a / STEP)-int(b / STEP) for a, b in
             (nodes(r, ref) for r in (1000, 4700, 10000, 47000, 100000))]
        print(f"{ref:9} {current*1e6:11.2f} {STEP/current:19.3f}  " +
              "".join(f"{v:7}" for v in d))
    print("Sensitivity only. Top/bottom/reference at +/-1%; +/-5 codes EACH pin.")
    print("DUT(ohm)    nominal leakage=0: error(%)   add +/-1uA/pin: error(%)")
    for rx in (1000, 4700, 10000, 47000, 100000):
        lo, hi = corners(rx)
        a, b = corners(rx, 1e-6)
        print(f"{rx:8}        {lo:+8.3f}..{hi:+8.3f}          {a:+8.3f}..{b:+8.3f}")
    if run_spice:
        cases = [(rx, ref, pd, 0, 0) for rx, ref, pd in
                 product(DUTS, (4700, 10000), (OPEN, 470000))]
        cases += [(rx, 10000, OPEN, a, b) for rx, a, b in
                  product((1000, 4700, 10000, 47000, 100000), (-1e-6, 1e-6), (-1e-6, 1e-6))]
        worst = max(abs(a - b) for case in cases for a, b in zip(nodes(*case), spice(*case)))
        if worst > 1e-8:
            raise ValueError(f"ngspice vs equations: {worst:.6g} V")
        print(f"PASS: {len(cases)} ngspice DC operating points; max |difference|={worst:.5g} V")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ngspice", action="store_true")
    report(parser.parse_args().ngspice)
