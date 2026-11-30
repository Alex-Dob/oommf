#!/usr/bin/env python3
"""Time and compare full CPU and CUDA runs of muMAG Standard Problem 4b."""

import argparse
from pathlib import Path
import subprocess
import tempfile
import time

from benchmark_common import OOMMF, compare as compare_results, final_row, report_profile


OXS = Path(__file__).resolve().parents[2]
MODEL = OXS / "examples" / "stdprob4.mif"
DRIVER = "Oxs_TimeDriver::"
EVOLVER = "Oxs_RungeKuttaEvolve:evolver:"


def run(directory, backend, args, *, pinned=False, host_threads=1, packing="cpu", post="cpu",
        rk_threads=0, exchange="cpu"):
    directory.mkdir()
    parameters = f"demag_backend {backend} exchange_backend {exchange} checkpoint_interval -1"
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
        label += (f" ({buffer}, {host_threads} demag host threads, {packing.upper()} packing, "
                  f"{post.upper()} post, {exchange.upper()} exchange)")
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


def compare(cpu, cuda, **kwargs):
    compare_results(cpu, cuda, driver=DRIVER, evolver=EVOLVER,
                    exchange="Oxs_UniformExchange::", **kwargs)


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
    parser.add_argument("--exchange", choices=("cpu", "cuda", "both"), default="cpu",
                        help="six-neighbor exchange backend (default: cpu)")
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
    exchanges = ("cpu", "cuda") if args.exchange == "both" else (args.exchange,)
    by_exchange = {}
    for exchange in exchanges:
        by_rk = {}
        for count in rk_counts:
            by_rk[count] = run_cuda_modes(output, cpu, args, host_counts, count, exchange)
        if 0 in by_rk and not args.profile:
            for rk_threads, timings in by_rk.items():
                if rk_threads:
                    for name, seconds in timings.items():
                        speedup = by_rk[0][name] / seconds
                        post, (packing, buffer, host_threads) = name
                        print(f"RK vector threading speedup ({buffer}, {packing} packing, "
                              f"{post} post, {host_threads} demag host threads, "
                              f"default vs {rk_threads} RK threads): {speedup:.2f}x")
        by_exchange[exchange] = by_rk
    if len(exchanges) == 2 and not args.profile:
        for rk_threads, timings in by_exchange["cuda"].items():
            for (post, (packing, buffer, host_threads)), seconds in timings.items():
                key = (post, (packing, buffer, host_threads))
                speedup = by_exchange["cpu"][rk_threads][key] / seconds
                print(f"CUDA exchange speedup ({buffer}, {packing} packing, {post} post, "
                      f"{host_threads} demag host threads, RK limit {rk_threads}): {speedup:.2f}x")


def run_cuda_modes(output, cpu, args, host_counts, rk_threads, exchange):
    buffers = ("pageable", "pinned") if args.cuda_buffer == "both" else (args.cuda_buffer,)
    packing_modes = ("cpu", "gpu") if args.cuda_pack == "both" else (args.cuda_pack,)
    post_modes = ("cpu", "gpu") if args.cuda_post == "both" else (args.cuda_post,)
    by_post = {}
    for post in post_modes:
        results = {}
        for packing in packing_modes:
            for buffer in buffers:
                for count in host_counts:
                    directory = output / f"cuda-{buffer}-host{count}-pack-{packing}-post-{post}-rk{rk_threads}-exchange-{exchange}"
                    cuda = run(directory, "cuda", args, pinned=(buffer == "pinned"),
                               host_threads=count, packing=packing, post=post, rk_threads=rk_threads, exchange=exchange)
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
