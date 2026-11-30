#!/usr/bin/env python3
"""Time and compare full CPU and CUDA runs of muMAG Standard Problem 4b."""

import argparse
import math
from pathlib import Path
import re
import subprocess
import tempfile
import time


OXS = Path(__file__).resolve().parents[2]
OOMMF = OXS.parents[1] / "oommf.tcl"
MODEL = OXS / "examples" / "stdprob4.mif"
DRIVER = "Oxs_TimeDriver::"
EVOLVER = "Oxs_RungeKuttaEvolve:evolver:"
REL_TOL = 1e-3


def final_row(path):
    lines = path.read_text().splitlines()
    (header,) = (line for line in lines if line.startswith("# Columns:"))
    columns = [braced or plain for braced, plain in
               re.findall(r"\{([^{}]+)\}|(\S+)", header[len("# Columns:"):])]
    (row,) = (line for line in lines if line.strip() and not line.startswith("#"))
    values = list(map(float, row.split()))
    if len(columns) != len(values) or not all(map(math.isfinite, values)):
        raise RuntimeError(f"Invalid final data row in {path}")
    return dict(zip(columns, values))


def run(directory, backend, args):
    directory.mkdir()
    parameters = f"demag_backend {backend} checkpoint_interval -1"
    if args.iterations:
        parameters += f" til {args.iterations}"
    console = directory / "console.log"
    print(f"Running {backend.upper()} with {args.threads} threads...", flush=True)
    with console.open("w") as log:
        start = time.perf_counter()
        status = subprocess.run(
            [
                "tclsh", str(OOMMF), "boxsi", "+fg", str(MODEL),
                "-parameters", parameters, "-threads", str(args.threads),
                "-outdir", str(directory), "-logfile", str(directory / "boxsi.log"),
                "-exitondone", "1",
            ],
            cwd=directory, stdout=log, stderr=subprocess.STDOUT, timeout=args.timeout,
        )
        elapsed = time.perf_counter() - start
    if status.returncode:
        raise RuntimeError(f"{backend} failed. See {console}")

    (table,) = directory.glob("*.odt")
    (spin,) = directory.glob("*-Spin-*.omf")
    data = final_row(table)
    iteration = data[DRIVER + "Iteration"]
    simulated_time = data[DRIVER + "Simulation time"]
    rate = data[EVOLVER + "Max dm/dt"]
    if iteration <= 0 or simulated_time <= 0 or not spin.stat().st_size:
        raise RuntimeError(f"{backend} produced an incomplete result. See {directory}")
    if not args.iterations and not 0 <= rate <= 0.01:
        raise RuntimeError(f"{backend} did not reach the relaxation criterion: {rate:g} deg/ns")
    print(f"{backend.upper():4} {elapsed:.3f} s wall | {iteration:.0f} steps | "
          f"{simulated_time * 1e9:.6f} ns simulated | {rate:.6g} deg/ns", flush=True)
    return elapsed, data, spin


def compare(cpu, cuda):
    cpu_time, cpu_data, cpu_spin = cpu
    cuda_time, cuda_data, cuda_spin = cuda
    result = subprocess.run(
        ["tclsh", str(OOMMF), "avfdiff", "-info", str(cpu_spin), str(cuda_spin)],
        capture_output=True, text=True, check=True, timeout=60,
    )
    diff = re.search(r"Max diff =\s*(\S+),.*RMS diff =\s*(\S+)", result.stdout)
    if not diff:
        raise RuntimeError(f"Could not compare the final spin fields\n{result.stdout}{result.stderr}")
    peak, rms = map(float, diff.groups())

    checks = [
        ("Maximum cell |Δm|", peak, REL_TOL),
        ("RMS cell |Δm|", rms, REL_TOL),
    ]
    for label, key in (
        ("Total energy relative error", EVOLVER + "Total energy"),
        ("Demag energy relative error", "Oxs_Demag::Energy"),
        ("Simulated time relative error", DRIVER + "Simulation time"),
    ):
        reference = cpu_data[key]
        error = abs(cuda_data[key] - reference) / max(abs(reference), 1e-30)
        checks.append((label, error, REL_TOL))
    for axis in "xyz":
        key = DRIVER + "m" + axis
        checks.append((f"Mean m{axis} absolute error",
                       abs(cuda_data[key] - cpu_data[key]), REL_TOL))

    print(f"End-to-end speedup: {cpu_time / cuda_time:.2f}x CPU/CUDA")
    print("Final-state comparison:")
    for label, value, limit in checks:
        status = "PASS" if 0 <= value <= limit else "FAIL"
        print(f"  {status} {label}: {value:.6g} (limit {limit:g})")
    if not all(0 <= value <= limit for _, value, limit in checks):
        raise RuntimeError("CPU and CUDA results exceed the comparison tolerances")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=1800, help="seconds per backend")
    parser.add_argument("--iterations", type=int, default=0,
                        help="cap iterations for a short check (default: run to convergence)")
    parser.add_argument("--cpu-only", action="store_true")
    args = parser.parse_args()
    if args.threads < 1 or args.timeout < 1 or args.iterations < 0:
        parser.error("threads and timeout must be positive, iterations must be nonnegative")
    output = Path(tempfile.mkdtemp(prefix="oommf-stdprob4-", dir=Path.cwd()))
    print(f"Results: {output}", flush=True)
    if args.iterations:
        print(f"Short run with at most {args.iterations} iterations", flush=True)
    cpu = run(output / "cpu", "cpu", args)
    if not args.cpu_only:
        compare(cpu, run(output / "cuda", "cuda", args))


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
