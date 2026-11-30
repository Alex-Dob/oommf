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


def profile_values(console, marker, count):
    lines = [line for line in console.splitlines() if line.startswith(marker + " ")]
    if len(lines) != 1:
        raise RuntimeError(f"Expected one {marker} timing summary, got {len(lines)}")
    values = list(map(float, lines[0].split()[1:]))
    if len(values) != count or not all(math.isfinite(v) and v >= 0 for v in values):
        raise RuntimeError(f"Invalid {marker} timing data")
    return values


def report_profile(backend, elapsed, logfile):
    console = logfile.read_text()
    calls, demag = profile_values(console, "OXS_DEMAG_BENCHMARK", 2)
    if calls < 1 or not calls.is_integer() or not 0 < demag <= elapsed:
        raise RuntimeError(f"Invalid total demag timing in {logfile}")

    print(f"  Steady-state demag: {demag:.3f} s ({100 * demag / elapsed:.1f}% of wall, "
          f"{int(calls)} calls)")
    print(f"  Other wall time (including setup and warm-up): {elapsed - demag:.3f} s")
    steps, rk, energy_calls, energy, step_energy = profile_values(console, "OXS_RK_PROFILE", 5)
    exchange_calls, exchange = profile_values(console, "OXS_EXCHANGE_PROFILE", 2)
    phases = profile_values(console, "OXS_ENERGY_PHASES", 5)
    setup, nonchunk, chunk_setup, chunk_workers, chunk_finalize = phases
    if min(steps, energy_calls, exchange_calls) < 1 or not 0 <= step_energy <= min(rk, energy):
        raise RuntimeError(f"Invalid Runge–Kutta or exchange timing in {logfile}")
    if sum(phases) > energy + 1e-6:
        raise RuntimeError(f"Energy phase times exceed total energy time in {logfile}")
    print(f"  Runge–Kutta step attempts: {rk:.3f} s ({int(steps)} attempts, "
          f"{step_energy:.3f} s in energy evaluations)")
    print(f"  Runge–Kutta steps excluding energy evaluations: {rk - step_energy:.3f} s")
    print(f"  Energy evaluations: {energy:.3f} s ({int(energy_calls)} calls, "
          "includes demag and exchange)")
    print(f"    Energy setup and term dispatch: {setup:.3f} s")
    print(f"    Non-chunk energy terms (including demag): {nonchunk:.3f} s")
    print(f"    Chunk phase: {chunk_setup + chunk_workers + chunk_finalize:.3f} s wall")
    print(f"      Prepare worker data: {chunk_setup:.3f} s")
    print(f"      Parallel work and join: {chunk_workers:.3f} s "
          f"({100 * chunk_workers / elapsed:.1f}% of simulation wall)")
    print(f"      Reduce and publish outputs: {chunk_finalize:.3f} s")
    print(f"    Remaining energy evaluation time: {max(0, energy - sum(phases)):.3f} s")
    print(f"  Exchange kernel: {exchange:.3f} worker-s ({int(exchange_calls)} evaluations, "
          "sum across threads)")
    if backend == "cuda":
        phases = profile_values(console, "OXS_DEMAG_CUDA_PROFILE", 10)
        groups = (
            ("Demag host wall time",
             ("Pack magnetization", "CUDA call and waits", "CPU postprocessing"), phases[:3]),
            ("CUDA timeline within the CUDA call",
             ("Upload", "Prepare FFT mesh", "Forward cuFFT", "Spectral multiply",
              "Inverse cuFFT", "GPU output kernel", "Download"), phases[3:]),
        )
        for title, labels, seconds in groups:
            print(f"  {title}:")
            for label, value in zip(labels, seconds):
                print(f"    {label:<23} {value:8.3f} s  {1e3 * value / calls:8.4f} ms/call")


def run(directory, backend, args, *, pinned=False, host_threads=1, packing="cpu", post="cpu",
        rk_threads=0):
    directory.mkdir()
    parameters = f"demag_backend {backend} checkpoint_interval -1"
    if args.profile:
        parameters += " demag_profile 1"
    if args.iterations:
        parameters += f" til {args.iterations}"
    if pinned:
        parameters += " cuda_pinned 1"
    if rk_threads:
        parameters += f" rk_threads {rk_threads}"
    label = backend.upper()
    if backend == "cuda":
        parameters += f" cuda_host_threads {host_threads}"
        if packing == "gpu":
            parameters += " cuda_pack_on_gpu 1"
        if post == "gpu":
            parameters += " cuda_post_on_gpu 1"
        buffer = "pinned" if pinned else "pageable"
        label += f" ({buffer}, {host_threads} demag host threads, {packing.upper()} packing, {post.upper()} post)"
    if rk_threads:
        label += f" [RK vector threads: {rk_threads}]"
    console = directory / "console.log"
    print(f"Running {label} with {args.threads} threads...", flush=True)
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
    print(f"{label:4} {elapsed:.3f} s wall | {iteration:.0f} steps | "
          f"{simulated_time * 1e9:.6f} ns simulated | {rate:.6g} deg/ns", flush=True)
    if args.profile:
        report_profile(backend, elapsed, console)
    return elapsed, data, spin


def compare(cpu, cuda, *, profile=False, speedup_label="CPU/CUDA"):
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

    if not profile:
        print(f"End-to-end speedup: {cpu_time / cuda_time:.2f}x {speedup_label}")
    print("Final-state comparison:")
    for label, value, limit in checks:
        status = "PASS" if 0 <= value <= limit else "FAIL"
        print(f"  {status} {label}: {value:.6g} (limit {limit:g})")
    if not all(0 <= value <= limit for _, value, limit in checks):
        raise RuntimeError("Results exceed the comparison tolerances")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=1800, help="seconds per backend")
    parser.add_argument("--iterations", type=int, default=0,
                        help="cap iterations for a short check (default: run to convergence)")
    parser.add_argument("--cpu-only", action="store_true")
    parser.add_argument("--cuda-buffer", choices=("pageable", "pinned", "both"),
                        default="pageable", help="host transfer buffer (default: pageable)")
    parser.add_argument("--cuda-host-threads", type=int, nargs="+", default=[1],
                        help="demag host thread counts to compare (default: 1)")
    parser.add_argument("--cuda-pack", choices=("cpu", "gpu", "both"), default="cpu",
                        help="where to prepare magnetization for CUDA demag (default: cpu)")
    parser.add_argument("--cuda-post", choices=("cpu", "gpu", "both"), default="cpu",
                        help="where to calculate energy and torque (default: cpu)")
    parser.add_argument("--rk-threads", type=int, nargs="+", default=[0],
                        help="thread limits for RK vector loops, 0 uses all threads")
    parser.add_argument("--profile", action="store_true",
                        help="report demag phases using instrumented runs")
    args = parser.parse_args()
    if args.threads < 1 or args.timeout < 1 or args.iterations < 0:
        parser.error("threads and timeout must be positive, iterations must be nonnegative")
    if any(not 1 <= count <= args.threads for count in args.cuda_host_threads):
        parser.error("CUDA host thread counts must be between 1 and --threads")
    if args.cuda_post != "cpu" and args.cuda_pack != "gpu" and not args.cpu_only:
        parser.error("GPU postprocessing requires --cuda-pack gpu")
    if any(not 0 <= count <= args.threads for count in args.rk_threads):
        parser.error("RK thread limits must be between 0 and --threads")
    rk_counts = list(dict.fromkeys(args.rk_threads))
    host_counts = list(dict.fromkeys(args.cuda_host_threads))
    output = Path(tempfile.mkdtemp(prefix="oommf-stdprob4-", dir=Path.cwd()))
    print(f"Results: {output}", flush=True)
    if args.iterations:
        print(f"Short run with at most {args.iterations} iterations", flush=True)
    if args.profile:
        print("Profiling enabled. Use the uninstrumented benchmark for speedup.", flush=True)
    cpu = run(output / "cpu", "cpu", args)
    if args.cpu_only:
        for count in rk_counts:
            if count:
                candidate = run(output / f"cpu-rk{count}", "cpu", args, rk_threads=count)
                compare(cpu, candidate, profile=args.profile,
                        speedup_label=f"CPU default/RK{count}")
        return
    by_rk = {}
    for count in rk_counts:
        by_rk[count] = run_cuda_modes(output, cpu, args, host_counts, count)
    if 0 in by_rk and not args.profile:
        for rk_threads, timings in by_rk.items():
            if rk_threads:
                for name, seconds in timings.items():
                    speedup = by_rk[0][name] / seconds
                    post, (packing, buffer, host_threads) = name
                    print(f"RK vector threading speedup ({buffer}, {packing} packing, "
                          f"{post} post, {host_threads} demag host threads, "
                          f"default vs {rk_threads} RK threads): {speedup:.2f}x")


def run_cuda_modes(output, cpu, args, host_counts, rk_threads):
    buffers = ("pageable", "pinned") if args.cuda_buffer == "both" else (args.cuda_buffer,)
    packing_modes = ("cpu", "gpu") if args.cuda_pack == "both" else (args.cuda_pack,)
    post_modes = ("cpu", "gpu") if args.cuda_post == "both" else (args.cuda_post,)
    by_post = {}
    for post in post_modes:
        results = {}
        for packing in packing_modes:
            for buffer in buffers:
                for count in host_counts:
                    directory = output / f"cuda-{buffer}-host{count}-pack-{packing}-post-{post}-rk{rk_threads}"
                    cuda = run(directory, "cuda", args, pinned=(buffer == "pinned"),
                               host_threads=count, packing=packing, post=post, rk_threads=rk_threads)
                    compare(cpu, cuda, profile=args.profile)
                    results[packing, buffer, count] = cuda[0]

        if not args.profile:
            for packing in packing_modes:
                for count in host_counts:
                    if len(buffers) == 2:
                        speedup = results[packing, "pageable", count] / results[packing, "pinned", count]
                        print(f"Pinned-buffer speedup ({packing} packing, {post} post, {count} host threads): "
                              f"{speedup:.2f}x pageable/pinned")
                if 1 in host_counts:
                    for buffer in buffers:
                        for count in host_counts:
                            if count != 1:
                                speedup = results[packing, buffer, 1] / results[packing, buffer, count]
                                print(f"Demag host threading speedup ({packing} packing, {post} post, "
                                      f"{buffer}, 1 vs {count}): {speedup:.2f}x")
            if len(packing_modes) == 2:
                for buffer in buffers:
                    for count in host_counts:
                        speedup = results["cpu", buffer, count] / results["gpu", buffer, count]
                        print(f"GPU packing speedup ({buffer}, {count} host threads): "
                              f"{speedup:.2f}x CPU/GPU packing")
        by_post[post] = results
    if len(post_modes) == 2 and not args.profile:
        for buffer in buffers:
            for count in host_counts:
                key = ("gpu", buffer, count)
                speedup = by_post["cpu"][key] / by_post["gpu"][key]
                print(f"GPU postprocessing speedup ({buffer}, {count} host threads): "
                      f"{speedup:.2f}x CPU/GPU post")
    return {(post, config): seconds for post, timings in by_post.items()
            for config, seconds in timings.items()}


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
