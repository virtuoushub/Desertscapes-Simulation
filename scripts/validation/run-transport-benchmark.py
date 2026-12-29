"""Run the ADR-002 native release comparison, optionally resuming validated processes."""

import argparse
import csv
import fcntl
import filecmp
import hashlib
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile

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


def launch(driver, directory, mode, lock_fd):
    # Keep the lock even if the parent dies while the simulator is still writing.
    with (directory / "report.csv").open("w") as out:
        subprocess.run([driver, mode], cwd=directory, stdout=out, check=True, timeout=7200, pass_fds=(lock_fd,))


def validate(directory):
    results = directory / "report.csv"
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


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def machine_id():
    # A different host boot cannot be assumed to have comparable performance.
    return digest(Path("/proc/sys/kernel/random/boot_id"))


def schedule():
    for i in range(ROUNDS):
        for j in range(len(MODES)):
            mode = MODES[(i + j) % len(MODES)]
            yield f"{i + 1}-{mode}", mode
    for mode in ("verify-direct", "verify-ordered"):
        yield mode, mode


def save(path, state):
    pending = path.with_suffix(".tmp")
    with pending.open("w") as stream:
        json.dump(state, stream, indent=2)
        stream.flush()
        os.fsync(stream.fileno())
    pending.replace(path)


def benchmark(driver, root, resume=False, produce=launch):
    os.environ.update(OMP_DYNAMIC="FALSE", OMP_THREAD_LIMIT="2")
    if not resume:
        root.mkdir()
    with (root / ".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        config = {
            "version": 1, "driver": digest(driver), "boot": machine_id(),
            "affinity": sorted(os.sched_getaffinity(0)), "kernel": os.uname().release,
            "openmp": {k: v for k, v in os.environ.items() if k.startswith(("OMP_", "GOMP_"))},
            "schedule": [name for name, _ in schedule()], "scenarios": list(SCENARIOS),
            "steps": list(STEPS), "cells": CELLS,
        }
        path = root / "checkpoint.json"
        if resume:
            state = json.loads(path.read_text())
            if state["config"] != config:
                raise ValueError("incompatible driver, machine or workload; start a fresh comparison")
            if list(state["runs"]) != config["schedule"][:len(state["runs"])]:
                raise ValueError("checkpoints are not a contiguous prefix of the interleaved schedule")
        else:
            state = {"config": config, "runs": {}}
            save(path, state)
        return collect(driver, root, state, produce, lock.fileno())


def collect(driver, root, state, produce, lock_fd):
    samples = {mode: [] for mode in MODES}
    baseline = None
    for name, mode in schedule():
        directory = root / name
        saved = name in state["runs"]
        if not saved:
            if directory.exists():
                archive = Path(tempfile.mkdtemp(prefix="incomplete-", dir=root))
                directory.rename(archive / name)
            directory.mkdir()
            print(f"Starting {name}: {mode}", flush=True)
            produce(driver, directory, mode, lock_fd)
        files = {p.name: digest(p) for p in directory.iterdir() if p.is_file()}
        if saved and files != state["runs"][name]:
            raise ValueError(f"checkpoint files changed: {directory}")
        times, hashes = validate(directory)
        if baseline is None:
            baseline = hashes
        if hashes != baseline:
            raise ValueError(f"initial terrain or vegetation mismatch: {directory}")
        if mode != "legacy" and not filecmp.cmp(root / "1-direct/final.bin", directory / "final.bin", shallow=False):
            raise ValueError(f"final terrain mismatch: {directory}")
        if mode in samples:
            samples[mode].append(times)
        else:
            trace = directory / "trace.bin"
            if trace.stat().st_size != sum(STEPS) * CELLS * 32:
                raise ValueError(f"incomplete trace: {directory}")
            if mode == "verify-ordered" and not filecmp.cmp(root / "verify-direct/trace.bin", trace, shallow=False):
                raise ValueError("unequal event outcomes or post-maintenance grids")
        if not saved:
            state["runs"][name] = files
            save(root / "checkpoint.json", state)
        print(f"{'Reused' if saved else 'Checkpointed'} {name}", flush=True)
    fast = report(samples)
    print("PASS: exact event and grid comparison")
    print("Performance gate:", "PASS" if fast else "FAIL")
    return 0 if fast else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--resume", action="store_true", help="validate and reuse the completed prefix")
    args = parser.parse_args()
    return benchmark(args.driver.resolve(strict=True), args.output.resolve(), args.resume)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
        print(f"Inconclusive: {error}", file=sys.stderr)
        sys.exit(2)
