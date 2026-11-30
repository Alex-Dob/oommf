#!/usr/bin/env python3
"""Compare steady-state wall time per Oxs_Demag call on CPU and CUDA."""

import argparse
import math
from pathlib import Path
import re
import statistics
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
OOMMF = HERE.parents[3] / "oommf.tcl"
SAMPLE = re.compile(r"^OXS_DEMAG_BENCHMARK (\d+) (\S+)$", re.MULTILINE)


def positive_int(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("expected a positive integer")
    return number


def mesh_size(value):
    if not re.fullmatch(r"[1-9]\d*x[1-9]\d*x[1-9]\d*", value):
        raise argparse.ArgumentTypeError("expected a mesh like 128x128x1")
    return tuple(map(int, value.split("x")))


def measure(directory, backend, mesh, args):
    directory.mkdir()
    nx, ny, nz = mesh
    parameters = f"backend {backend} nx {nx} ny {ny} nz {nz} iterations {args.iterations}"
    result = subprocess.run(
        [
            "tclsh", str(OOMMF), "boxsi", "+fg", str(HERE / "demag.mif"),
            "-parameters", parameters, "-outdir", str(directory),
            "-logfile", str(directory / "boxsi.log"),
            "-threads", str(args.threads), "-exitondone", "1",
        ],
        cwd=directory, capture_output=True, text=True, timeout=args.timeout,
    )
    samples = SAMPLE.findall(result.stderr + "\n" + result.stdout)
    if result.returncode != 0 or len(samples) != 1:
        raise RuntimeError(
            f"{backend} on {nx}x{ny}x{nz} failed or produced no timing summary\n"
            f"{result.stdout}{result.stderr}"
        )
    count, duration = int(samples[0][0]), float(samples[0][1])
    if count < 1 or not math.isfinite(duration) or duration <= 0:
        raise RuntimeError(f"Invalid timing summary for {backend}: {samples[0]}")
    return 1000 * duration / count, count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sizes", type=mesh_size, nargs="+",
                        default=[(128, 128, 1), (256, 256, 1), (64, 64, 32)])
    parser.add_argument("--threads", type=positive_int, default=4)
    parser.add_argument("--iterations", type=positive_int, default=30,
                        help="maximum CG iterations per run (default: 30)")
    parser.add_argument("--repeats", type=positive_int, default=3)
    parser.add_argument("--timeout", type=positive_int, default=600,
                        help="timeout in seconds per run (default: 600)")
    parser.add_argument("--cpu-only", action="store_true")
    args = parser.parse_args()

    backends = ("cpu",) if args.cpu_only else ("cpu", "cuda")
    print(f"Threads: {args.threads} | CG iteration limit: {args.iterations} | "
          f"Runs per backend: {args.repeats}", flush=True)
    print("Median run mean, in ms per demag call after 3 warm-up calls.", flush=True)
    with TemporaryDirectory(prefix="oommf-benchmark-demag-") as temp:
        for i, mesh in enumerate(args.sizes):
            results = {backend: [] for backend in backends}
            for repeat in range(args.repeats):
                # Alternate order to reduce bias from run order.
                order = backends if repeat % 2 == 0 else backends[::-1]
                for backend in order:
                    output = Path(temp) / f"{i}-{repeat}-{backend}"
                    results[backend].append(measure(output, backend, mesh, args))

            timings = {}
            row = [f"{mesh[0]}x{mesh[1]}x{mesh[2]}"]
            for backend, samples in results.items():
                times, counts = zip(*samples)
                timings[backend] = statistics.median(times)
                row.append(f"{backend.upper()} {timings[backend]:.3f} ms "
                           f"({min(counts)}–{max(counts)} calls/run)")
            if "cuda" in timings:
                row.append(f"{timings['cpu'] / timings['cuda']:.2f}x CPU/CUDA")
            print(" | ".join(row), flush=True)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, subprocess.TimeoutExpired) as error:
        raise SystemExit(str(error))
