"""Run the ADR-002 native release comparison. Requires a fresh output directory."""

import argparse
import csv
import filecmp
import hashlib
import math
import os
from pathlib import Path
from statistics import median
import subprocess
import sys

MODES = ("legacy", "direct", "ordered")
SCENARIOS = ("transverse", "barchan", "yardangs", "nabkha")
STEPS = (300, 300, 600, 300)
CELLS = 256 * 256
ROUNDS = 7


def report(samples):
    totals, scenarios = {}, {}
    for mode in MODES:
        runs = samples[mode]
        if len(runs) != ROUNDS or any(len(run) != len(STEPS) for run in runs):
            raise ValueError(f"incomplete measurements for {mode}")
        totals[mode] = median(map(sum, runs))
        scenarios[mode] = list(map(median, zip(*runs)))
        print(f"{mode}: median total {totals[mode]:.6f} s; scenario medians {scenarios[mode]}")
    for control in ("legacy", "direct"):
        print(f"Speedup vs {control}: {totals[control] / totals['ordered']:.4f}x")
    return all(
        totals["ordered"] <= 0.8 * totals[control]
        and all(a <= 1.1 * b for a, b in zip(scenarios["ordered"], scenarios[control]))
        for control in ("legacy", "direct")
    )


def run(driver, directory, mode):
    directory.mkdir()
    print(f"Starting {directory.name}: {mode}", flush=True)
    results = directory / "report.csv"
    with results.open("w") as out:
        subprocess.run([driver, mode], cwd=directory, stdout=out, check=True, timeout=7200)
    checker = Path(__file__).with_name("check-scenario-jpegs.py")
    subprocess.run([sys.executable, checker, directory], check=True)
    with results.open() as stream:
        rows = list(csv.reader(stream))
    if tuple(row[0] for row in rows) != SCENARIOS:
        raise ValueError(f"unexpected scenario order: {directory}")
    times = []
    for (_, seconds, attempts, stale, budget, rss), steps in zip(rows, STEPS):
        if int(attempts) != steps * CELLS or int(rss) <= 0:
            raise ValueError(f"invalid workload or peak RSS: {directory}")
        if not math.isfinite(float(seconds)) or float(seconds) <= 0:
            raise ValueError(f"invalid timing: {directory}")
        times.append(float(seconds))
        print(f"{seconds}s, {attempts} attempts, {stale} stale, {budget} budget, {rss} KiB peak")
    initial = (directory / "initial.bin").read_bytes()
    stride = CELLS * 3 * 4
    if len(initial) != len(STEPS) * stride or (directory / "final.bin").stat().st_size != len(STEPS) * CELLS * 8:
        raise ValueError("incomplete initial or final grids")
    hashes = [hashlib.sha256(initial[i:i + stride]).hexdigest() for i in range(0, len(initial), stride)]
    print("Initial fields:", *hashes, flush=True)
    return times, hashes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    driver = args.driver.resolve(strict=True)
    root = args.output.resolve()
    root.mkdir()
    os.environ.update(OMP_DYNAMIC="FALSE", OMP_THREAD_LIMIT="2")
    samples = {mode: [] for mode in MODES}
    baseline = None
    for i in range(ROUNDS):
        for j in range(len(MODES)):
            mode = MODES[(i + j) % len(MODES)]
            directory = root / f"{i + 1}-{mode}"
            times, hashes = run(driver, directory, mode)
            if baseline is None:
                baseline = hashes
            if hashes != baseline:
                raise ValueError(f"initial terrain or vegetation mismatch: {directory}")
            samples[mode].append(times)
            if mode != "legacy" and not filecmp.cmp(root / "1-direct/final.bin", directory / "final.bin", shallow=False):
                raise ValueError(f"final terrain mismatch: {directory}")
    fast = report(samples)
    for mode in ("verify-direct", "verify-ordered"):
        directory = root / mode
        _, hashes = run(driver, directory, mode)
        if hashes != baseline or not filecmp.cmp(root / "1-direct/final.bin", directory / "final.bin", shallow=False):
            raise ValueError(f"verification grids differ from timed runs: {directory}")
    direct, ordered = (root / mode / "trace.bin" for mode in ("verify-direct", "verify-ordered"))
    if direct.stat().st_size != sum(STEPS) * CELLS * 32 or not filecmp.cmp(direct, ordered, shallow=False):
        raise ValueError("incomplete or unequal event outcomes and post-maintenance grids")
    print("PASS: exact event and grid comparison")
    print("Performance gate:", "PASS" if fast else "FAIL")
    return 0 if fast else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Inconclusive: {error}", file=sys.stderr)
        sys.exit(2)
