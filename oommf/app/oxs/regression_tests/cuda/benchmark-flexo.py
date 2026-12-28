#!/usr/bin/env python3
"""Time and compare CPU/CUDA runs of the supplied FlexoMEEnergy model."""

import argparse
import csv
from itertools import product
import math
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from benchmark_common import OOMMF, compare, final_row, profile_values, report_profile


DRIVER = "Oxs_TimeDriver:td:"
EVOLVER = "Oxs_RungeKuttaEvolve:evolve:"
EXCHANGE = "Oxs_UniformExchange:exch:"
FLEXO = "FlexoMEEnergy:flexo:Energy"


def replace_one(source, pattern, replacement):
    result, count = re.subn(pattern, replacement, source, flags=re.MULTILINE)
    if count != 1:
        raise ValueError(f"Expected one matching block in the supplied model: {pattern}")
    return result


def benchmark_mif(source, demag, exchange, iterations, profile=False, stop_time=None, flexo="cpu",
                  share_spins=False, share_exchange=False, sum_outputs=False,
                  direct_spin_upload=False, registered_spin_mib=0, pack_sum_outputs=False, skip_stage_energy=False, merge_partials=False,
                  cuda_rkf_stages=False, cuda_rkf_debug_level=None, demag_mode="post"):
    demag_options = []
    if demag == "cuda":
        demag_options.append("backend cuda cuda_pinned 1")
        if demag_mode in ("pack", "post"):
            demag_options.append("cuda_pack_on_gpu 1")
        if demag_mode == "post":
            demag_options.append("cuda_post_on_gpu 1")
    if share_spins:
        demag_options.append("cuda_share_spins 1")
    if sum_outputs:
        demag_options.append("cuda_sum_outputs 1")
        if merge_partials:
            demag_options.append("cuda_merge_partials 1")
        if pack_sum_outputs:
            demag_options.append("cuda_pack_sum_outputs 1")
    if direct_spin_upload:
        demag_options.append("cuda_direct_spin_upload 1")
    if registered_spin_mib:
        demag_options.append(f"cuda_registered_spin_mib {registered_spin_mib}")
    if profile:
        demag_options.append("profile 1")
    if demag_options:
        source = replace_one(source, r"^[ \t]*Specify[ \t]+Oxs_Demag[ \t]+\{",
                             r"\g<0>" + "\n  " + " ".join(demag_options) + "\n")
    exchange_options = []
    if exchange == "cuda":
        exchange_options.append("  backend cuda")
        if share_exchange:
            exchange_options.append("  cuda_share_spins 1")
    if profile:
        exchange_options.append("  profile 1")
    evolver_options = []
    if profile:
        evolver_options.append("  profile 1")
    if skip_stage_energy:
        evolver_options.append("  skip_rkf_stage_energy_density 1")
    if cuda_rkf_stages:
        evolver_options.append("  cuda_rkf_stages 1")
    if cuda_rkf_debug_level is not None:
        evolver_options.append(f"  cuda_rkf_debug_level {cuda_rkf_debug_level}")
    if evolver_options:
        source = replace_one(source, r"^[ \t]*Specify Oxs_RungeKuttaEvolve:evolve \{",
                             "Specify Oxs_RungeKuttaEvolve:evolve {\n" + "\n".join(evolver_options))
    if exchange_options:
        source = replace_one(source, r"^[ \t]*Specify Oxs_UniformExchange:exch \{",
                             "Specify Oxs_UniformExchange:exch {\n" + "\n".join(exchange_options))
    if flexo == "cuda":
        flexo_options = "\n  backend cuda"
        if share_spins:
            flexo_options += "\n  cuda_share_spins 1"
        if profile:
            flexo_options += "\n  profile 1"
        source = replace_one(source, r"^[ \t]*Specify FlexoMEEnergy:flexo \{",
                             "Specify FlexoMEEnergy:flexo {" + flexo_options)
    source = replace_one(source, r'^[ \t]*basename [^\n]+$', "   basename flexo")
    driver_options = "Specify Oxs_TimeDriver:td {\n   checkpoint_interval -1"
    if iterations:
        driver_options += f"\n   total_iteration_limit {iterations}"
    if stop_time is not None:
        # Oxs_TimeDriver ends a stage when either stopping criterion is met.
        # Only fixed-time comparisons must continue past relaxation.
        source = re.sub(r"(?m)^([ \t]*stopping_dm_dt[ \t]+)(?:\{[^{}]*\}|[^\s;{}]+)(?=[ \t]*(?:;|$))",
                        r"\g<1>0", source)
        driver_options += f"\n   stopping_time {stop_time:.17g}"
    source = replace_one(source, r"^[ \t]*Specify Oxs_TimeDriver:td \{", driver_options)

    # Archive each final output once in every variant.
    source = re.sub(r"^[ \t]*Schedule [^\n]*\n?", "", source, flags=re.MULTILINE)
    return source.rstrip() + (
        "\nSchedule DataTable archive Done\n"
        "Schedule Oxs_TimeDriver:td:Spin archive Done\n"
        "Schedule Oxs_TimeDriver:td:Magnetization archive Done\n"
    )


def run(directory, source, demag, exchange, args, *, flexo="cpu", share_spins=False,
        share_exchange=False, sum_outputs=False, direct_spin_upload=False,
        registered_spin_mib=0, pack_sum_outputs=False, skip_stage_energy=False, merge_partials=False,
        cuda_rkf_stages=False, cuda_rkf_debug_level=None, demag_mode="post"):
    directory.mkdir()
    model = directory / args.model.name
    model.write_text(benchmark_mif(
        source, demag, exchange, args.iterations, profile=args.profile,
        stop_time=args.stop_time, flexo=flexo, share_spins=share_spins,
        share_exchange=share_exchange, sum_outputs=sum_outputs,
        direct_spin_upload=direct_spin_upload, registered_spin_mib=registered_spin_mib,
        pack_sum_outputs=pack_sum_outputs, skip_stage_energy=skip_stage_energy,
        merge_partials=merge_partials, cuda_rkf_stages=cuda_rkf_stages,
        cuda_rkf_debug_level=cuda_rkf_debug_level, demag_mode=demag_mode,
    ))
    console = directory / "console.log"
    label = f"Demag {demag.upper()}, exchange {exchange.upper()}, flexo {flexo.upper()}"
    if share_spins:
        label += ", shared flexo spins"
    if share_exchange:
        label += ", shared exchange spins"
    if sum_outputs:
        label += ", summed GPU outputs"
    if cuda_rkf_stages:
        label += ", resident RKF stages"
    if merge_partials:
        label += ", merged partial downloads"
    if pack_sum_outputs:
        label += ", GPU-packed combined output"
    if skip_stage_energy:
        label += ", no RKF stage energy arrays"
    if registered_spin_mib:
        label += f", registered spin upload ({registered_spin_mib} MiB limit)"
    elif direct_spin_upload:
        label += ", direct spin upload"
    print(f"Running {label} with {args.threads} threads...", flush=True)
    command = ["tclsh", str(OOMMF), "boxsi", "+fg", str(model),
               "-outdir", str(directory), "-logfile", str(directory / "boxsi.log"),
               "-threads", str(args.threads), "-exitondone", "1"]
    trace = None
    if args.nsys and demag == "cuda":
        prefix = directory / "nsys"
        trace = prefix.with_suffix(".nsys-rep")
        command = [args.nsys, "profile", "--trace=cuda,nvtx,osrt",
                   "--sample=none", "--cpuctxsw=none", "--wait=all",
                   "--output", str(prefix), *command]
    with console.open("w") as log:
        start = time.perf_counter()
        result = subprocess.run(
            command, cwd=directory, stdout=log, stderr=subprocess.STDOUT,
            timeout=args.timeout,
        )
        elapsed = time.perf_counter() - start
    if result.returncode:
        log_text = console.read_text()
        if re.search(r"Unrecognized Specify Block:\s+FlexoMEEnergy:", log_text):
            raise RuntimeError(f"Oxs does not recognize FlexoMEEnergy. See {console}")
        if (exchange == "cuda"
                and re.search(r"Oxs_UniformExchange:exch[^\n]*"
                              r"unrecognized or unused parameters:\s+backend cuda\b",
                              log_text)):
            raise RuntimeError(
                "The Oxs executable does not recognize the CUDA exchange option. "
                "Rebuild the current branch with make cuda-demag and include FlexoMEEnergy. "
                f"See {console}"
            )
        raise RuntimeError(f"{label} failed. See {console}")

    if trace is not None:
        if not trace.is_file() or trace.stat().st_size == 0:
            raise RuntimeError(f"Nsight Systems did not create {trace}. See {console}")
        print(f"  Nsight Systems report: {trace}", flush=True)

    (table,) = directory.glob("*.odt")
    (spin,) = directory.glob("*-Spin-*.omf")
    (magnetization,) = directory.glob("*-Magnetization-*.omf")
    data = final_row(table)
    steps = data[DRIVER + "Iteration"]
    simulated_time = data[DRIVER + "Simulation time"]
    rate = data[EVOLVER + "Max dm/dt"]
    if steps <= 0 or simulated_time <= 0 or FLEXO not in data or not spin.stat().st_size:
        raise RuntimeError(f"Incomplete results in {directory}")
    if args.stop_time is not None:
        if not math.isclose(simulated_time, args.stop_time, rel_tol=1e-12):
            raise RuntimeError(
                f"{label} stopped at {simulated_time * 1e9:.12g} ns "
                f"instead of {args.stop_time * 1e9:.12g} ns "
                f"(Max dm/dt = {rate:.12g} deg/ns). See {console}"
            )
    elif not args.iterations and not 0 <= rate <= 0.1:
        raise RuntimeError(f"{label} did not reach 0.1 deg/ns: {rate:g} deg/ns")
    print(f"{label}: {elapsed:.3f} s wall | {steps:.0f} steps | "
          f"{simulated_time * 1e9:.6f} ns simulated | {rate:.6g} deg/ns", flush=True)
    if share_spins or share_exchange:
        log_text = console.read_text()
        for enabled, term, marker in (
            (share_spins, "Flexo", "OXS_FLEXO_SHARED_SPINS"),
            (share_exchange, "Exchange", "OXS_EXCHANGE_SHARED_SPINS"),
        ):
            if not enabled:
                continue
            reused, calls = profile_values(log_text, marker, 2)
            if not 0 < reused <= calls or not reused.is_integer() or not calls.is_integer():
                raise RuntimeError(f"No valid {term} spin upload reuse measured. See {console}")
            print(f"  {term} reused {int(reused)}/{int(calls)} spin uploads "
                  f"({100 * reused / calls:.1f}%)", flush=True)
    if sum_outputs:
        flexo_sums, = profile_values(log_text, "OXS_FLEXO_SUM_OUTPUTS", 1)
        exchange_sums, = profile_values(log_text, "OXS_EXCHANGE_SUM_OUTPUTS", 1)
        if not (flexo_sums > 0 and exchange_sums > 0):
            raise RuntimeError(f"No combined output downloads measured for both terms. See {console}")
        print(f"  Full downloads avoided: {int(flexo_sums)} flexo + "
              f"{int(exchange_sums)} exchange", flush=True)
    if registered_spin_mib:
        pinned, total = profile_values(console.read_text(), "OXS_DEMAG_REGISTERED_SPINS", 2)
        if not 0 <= pinned <= total or total <= 0:
            raise RuntimeError(f"Invalid registered spin upload counts. See {console}")
        print(f"  Registered spin uploads: {int(pinned)}/{int(total)} "
              f"({100 * pinned / total:.1f}%)", flush=True)
    if args.profile:
        report_profile(demag, elapsed, console)
    return elapsed, data, spin, magnetization


def diagnostic_sequence(registered_spin_mib):
    changes = [
        ("demag-fft", {"demag_mode": "fft"}),
        ("demag-pack", {"demag_mode": "pack"}),
        ("demag-post", {"demag_mode": "post"}),
        ("exchange", {"exchange": "cuda"}),
        ("flexo", {"flexo": "cuda"}),
        ("share-flexo-spins", {"share_spins": True}),
        ("share-exchange-spins", {"share_exchange": True}),
        ("sum-outputs", {"sum_outputs": True}),
        ("merge-partials", {"merge_partials": True}),
        ("rkf-intermediate", {"cuda_rkf_stages": True, "cuda_rkf_debug_level": 1}),
        ("rkf-endpoint", {"cuda_rkf_debug_level": 2}),
        ("rkf-energy", {"cuda_rkf_debug_level": 3}),
        ("rkf-defer-spin", {"cuda_rkf_debug_level": 4}),
        ("rkf-reuse", {"cuda_rkf_debug_level": 5}),
    ]
    # Measure transfer optimizations with RKF on the host, where all stages
    # still cross the host/device boundary. Start this group from step 09.
    config = {"exchange": "cpu"}
    for index, (name, change) in enumerate(changes, 1):
        config.update(change)
        yield f"{index:02d}-{name}", config.copy(), index - 1
    config.update(cuda_rkf_stages=False, cuda_rkf_debug_level=None)
    transfer_changes = [
        ("skip-stage-energy", {"skip_stage_energy": True}),
        ("direct-upload", {"direct_spin_upload": True}),
        ("registered-upload", {"registered_spin_mib": registered_spin_mib}),
        ("pack-sum-outputs", {"pack_sum_outputs": True}),
    ]
    for index, (name, change) in enumerate(transfer_changes, 15):
        config.update(change)
        yield f"{index:02d}-{name}", config.copy(), 9 if index == 15 else index - 1


def diagnostic_comparison(reference, candidate, instrumented):
    passed = compare(reference[:3], candidate[:3], driver=DRIVER, evolver=EVOLVER,
                     exchange=EXCHANGE, magnetization=(reference[3], candidate[3]),
                     profile=instrumented, fail_on_mismatch=False,
                     extra_energies=(("Flexomagnetoelectric energy relative error", FLEXO),))
    return "PASS" if passed else "FAIL"


def run_diagnostic(output, source, args, cpu, instrumented):
    completed = {0: ("cpu", cpu)}
    unsuccessful = False
    summary = output / "diagnostic.tsv"
    with summary.open("w", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t")
        writer.writerow(("variant", "seconds", "steps", "time_s", "vs_cpu",
                         "parent", "vs_parent", "error"))
        for index, (name, config, parent) in enumerate(
                diagnostic_sequence(args.registered_spin_mib), 1):
            if index > args.diagnose_through:
                break
            print(f"\n=== {name} ===", flush=True)
            parent_name, reference = completed.get(parent, (f"{parent:02d}", None))
            try:
                candidate = run(output / name, source, "cuda", args=args, **config)
                print("Compared with CPU:")
                vs_cpu = diagnostic_comparison(cpu, candidate, instrumented)
                vs_parent = vs_cpu if not parent else "UNAVAILABLE"
                if parent and reference is not None:
                    print(f"Compared with {parent_name}:")
                    vs_parent = diagnostic_comparison(reference, candidate, True)
                completed[index] = (name, candidate)
                data = candidate[1]
                writer.writerow((name, f"{candidate[0]:.6f}", int(data[DRIVER + "Iteration"]),
                                 f"{data[DRIVER + 'Simulation time']:.17g}", vs_cpu,
                                 parent_name, vs_parent, ""))
                unsuccessful |= vs_cpu != "PASS" or vs_parent != "PASS"
            except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
                print(f"ERROR {name}: {error}", flush=True)
                writer.writerow((name, "", "", "", "ERROR", parent_name, "UNAVAILABLE",
                                 " ".join(str(error).splitlines())))
                unsuccessful = True
            stream.flush()
    print(f"Diagnostic summary: {summary}", flush=True)
    return int(unsuccessful)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path, help="path to flexo_test_4nm_E_5e6.mif")
    parser.add_argument("--threads", type=int, default=32)
    parser.add_argument("--timeout", type=int, default=3600, help="seconds per run")
    stop = parser.add_mutually_exclusive_group()
    stop.add_argument("--iterations", type=int, default=0,
                      help="cap iterations for a short check")
    stop.add_argument("--time-ns", type=float,
                      help="compare at a common physical time in ns (default: run to convergence)")
    parser.add_argument("--exchange", choices=("cpu", "cuda", "both"), default="both")
    parser.add_argument("--flexo", choices=("cpu", "cuda", "both"), default="cpu",
                        help="FlexoMEEnergy backend (default: cpu)")
    parser.add_argument("--share-spins", choices=("off", "on", "both"), default="off",
                        help="reuse CUDA demag spin uploads in CUDA flexo")
    parser.add_argument("--share-exchange", choices=("off", "on", "both"), default="off",
                        help="also reuse CUDA demag spin uploads in CUDA exchange")
    parser.add_argument("--sum-outputs", choices=("off", "on", "both"), default="off",
                        help="sum demag, exchange and flexo outputs before copying to the CPU")
    parser.add_argument("--cuda-rkf-stages", choices=("off", "on", "both"), default="off",
                        help="keep intermediate RKF54 spins and torques on the GPU")
    parser.add_argument("--merge-partials", choices=("off", "on", "both"), default="off",
                        help="include scalar diagnostics in the combined CUDA download")
    parser.add_argument("--pack-sum-outputs", choices=("off", "on", "both"), default="off",
                        help="interleave the combined field and torque on the GPU before copying")
    parser.add_argument("--direct-spin-upload",
                        choices=("off", "on", "both", "registered", "compare-registered"),
                        default="off",
                        help="compare-registered tests pageable and registered direct uploads")
    parser.add_argument("--registered-spin-mib", type=int, default=64,
                        help="cap on registered spin pages in MiB (default: 64)")
    parser.add_argument("--skip-rkf-stage-energy", choices=("off", "on", "both"), default="off",
                        help="skip unneeded cell energy arrays at five intermediate RKF54 stages")
    parser.add_argument("--diagnose", action="store_true",
                        help="run the ordered CPU/CUDA diagnostic sequence at --time-ns")
    parser.add_argument("--diagnose-through", type=int, default=18, choices=range(1, 19),
                        metavar="STEP", help="stop the diagnostic sequence after step 1--18")
    parser.add_argument("--cpu-only", action="store_true")
    parser.add_argument("--profile", action="store_true",
                        help="show FFT dimensions and instrumented phase timings")
    parser.add_argument("--nsys", action="store_true",
                        help="record an Nsight Systems report for each CUDA run")
    args = parser.parse_args()
    if args.diagnose and (args.time_ns is None or args.cpu_only):
        parser.error("--diagnose requires --time-ns and a CUDA run")
    if args.diagnose and (
            args.exchange != "both" or args.flexo != "cpu"
            or any(getattr(args, name) != "off" for name in (
                "share_spins", "share_exchange", "sum_outputs", "cuda_rkf_stages",
                "merge_partials", "pack_sum_outputs", "direct_spin_upload", "skip_rkf_stage_energy"))):
        parser.error("--diagnose selects backend and optimization options automatically")
    if args.diagnose and not 0 < args.registered_spin_mib <= 2**31 - 1:
        parser.error("--registered-spin-mib must be a positive integer that fits in int")

    if args.nsys:
        if args.cpu_only:
            parser.error("--nsys requires a CUDA run")
        args.nsys = shutil.which("nsys")
        if not args.nsys:
            parser.error("nsys not found on PATH. Load NVIDIA Nsight Systems before running.")
        args.nsys = str(Path(args.nsys).absolute())
    if args.threads < 1 or args.timeout < 1 or args.iterations < 0:
        parser.error("threads and timeout must be positive, iterations must be nonnegative")
    if args.share_spins != "off" and (args.flexo != "cuda" or args.cpu_only):
        parser.error("--share-spins on or both requires --flexo cuda")
    if args.share_exchange != "off" and (args.exchange != "cuda" or args.share_spins != "on"):
        parser.error("--share-exchange on or both requires --exchange cuda --share-spins on")
    if args.sum_outputs != "off" and args.share_exchange != "on":
        parser.error("--sum-outputs on or both requires --share-exchange on")
    if args.cuda_rkf_stages != "off" and (args.merge_partials != "on" or args.sum_outputs != "on"):
        parser.error("--cuda-rkf-stages requires --sum-outputs on --merge-partials on")
    if args.merge_partials != "off" and args.sum_outputs == "off":
        parser.error("--merge-partials requires --sum-outputs on or both")
    if args.pack_sum_outputs != "off" and args.sum_outputs == "off":
        parser.error("--pack-sum-outputs requires --sum-outputs on or both")
    if args.direct_spin_upload in ("registered", "compare-registered") and not (
            0 < args.registered_spin_mib <= 2**31 - 1):
        parser.error("--registered-spin-mib must be a positive integer that fits in int")
    if args.cpu_only and args.skip_rkf_stage_energy != "off":
        parser.error("--skip-rkf-stage-energy requires a CUDA benchmark run")
    if args.cpu_only and args.direct_spin_upload != "off":
        parser.error("--direct-spin-upload requires a CUDA run")
    args.stop_time = None
    if args.time_ns is not None:
        args.stop_time = args.time_ns * 1e-9
        if not math.isfinite(args.stop_time) or args.stop_time <= 0:
            parser.error("--time-ns must be finite and positive")

    source = args.model.read_text(encoding="utf-8-sig")
    output = Path(tempfile.mkdtemp(prefix="oommf-flexo-", dir=Path.cwd()))
    print(f"Results: {output}", flush=True)
    if args.iterations:
        print(f"Short run with at most {args.iterations} iterations", flush=True)
    elif args.stop_time is not None:
        print(f"Compare at {args.time_ns:.12g} ns simulated", flush=True)
    if args.profile:
        print("Profiling enabled. Use the uninstrumented benchmark for speedup.", flush=True)
    if args.nsys:
        print("Nsight Systems enabled for CUDA runs. Speedup ratios are omitted.", flush=True)
    instrumented = args.profile or bool(args.nsys)
    cpu = run(output / "cpu", source, "cpu", "cpu", args)
    if args.cpu_only:
        return
    if args.diagnose:
        return run_diagnostic(output, source, args, cpu, instrumented)
    exchanges = ("cpu", "cuda") if args.exchange == "both" else (args.exchange,)
    flexo_modes = ("cpu", "cuda") if args.flexo == "both" else (args.flexo,)
    shared_modes = (False, True) if args.share_spins == "both" else (args.share_spins == "on",)
    exchange_shared_modes = (False, True) if args.share_exchange == "both" else (args.share_exchange == "on",)
    sum_modes = (False, True) if args.sum_outputs == "both" else (args.sum_outputs == "on",)
    upload_modes = {
        "both": ("off", "on"),
        "compare-registered": ("on", "registered"),
    }.get(args.direct_spin_upload, (args.direct_spin_upload,))
    pack_modes = (False, True) if args.pack_sum_outputs == "both" else (args.pack_sum_outputs == "on",)
    stage_modes = (False, True) if args.skip_rkf_stage_energy == "both" else (args.skip_rkf_stage_energy == "on",)
    merge_modes = (False, True) if args.merge_partials == "both" else (args.merge_partials == "on",)
    resident_modes = (False, True) if args.cuda_rkf_stages == "both" else (args.cuda_rkf_stages == "on",)
    results = {}
    for exchange, flexo, shared, shared_exchange, summed, upload in product(
            exchanges, flexo_modes, shared_modes, exchange_shared_modes, sum_modes, upload_modes):
        active_pack_modes = pack_modes if summed else (False,)
        active_merge_modes = merge_modes if summed else (False,)
        timings = {}
        for packed, skip_stage_energy, merged, resident in product(
                active_pack_modes, stage_modes, active_merge_modes, resident_modes):
            name = f"cuda-exchange-{exchange}-flexo-{flexo}" + ("-shared" if shared else "")
            if shared_exchange:
                name += "-exchange-shared"
            if summed:
                name += "-summed"
            if packed:
                name += "-packed"
            if merged:
                name += "-merged-partials"
            if resident:
                name += "-resident-rkf"
            if skip_stage_energy:
                name += "-skip-stage-energy"
            if upload != "off":
                name += f"-upload-{upload}"
            cuda = run(output / name, source, "cuda", exchange, args,
                       flexo=flexo, share_spins=shared, share_exchange=shared_exchange,
                       sum_outputs=summed, direct_spin_upload=upload != "off",
                       registered_spin_mib=args.registered_spin_mib if upload == "registered" else 0,
                       pack_sum_outputs=packed, skip_stage_energy=skip_stage_energy,
                       merge_partials=merged, cuda_rkf_stages=resident)
            if args.iterations:
                cpu_time = cpu[1][DRIVER + "Simulation time"]
                cuda_time = cuda[1][DRIVER + "Simulation time"]
                if not math.isclose(cpu_time, cuda_time, rel_tol=1e-12):
                    print(f"Iteration-limited endpoints differ by "
                          f"{abs(cpu_time - cuda_time) * 1e12:.6g} ps. "
                          "Use --time-ns for a comparison at the same physical time.", flush=True)
            compare(cpu[:3], cuda[:3], driver=DRIVER, evolver=EVOLVER, exchange=EXCHANGE,
                    compare_time=args.stop_time is not None or args.iterations > 0,
                    magnetization=(cpu[3], cuda[3]),
                    profile=instrumented,
                    extra_energies=(("Flexomagnetoelectric energy relative error", FLEXO),))
            key = (exchange, flexo, shared, shared_exchange, summed, upload)
            timings[packed, skip_stage_energy, merged, resident] = cuda[0]
            if not instrumented:
                if packed and len(active_pack_modes) == 2:
                    print(f"GPU output packing speedup: {timings[False, skip_stage_energy, merged, resident] / cuda[0]:.2f}x")
                if skip_stage_energy and len(stage_modes) == 2:
                    print(f"RKF stage energy omission speedup: {timings[packed, False, merged, resident] / cuda[0]:.2f}x")
                if merged and len(active_merge_modes) == 2:
                    print(f"Merged partial download speedup: {timings[packed, skip_stage_energy, False, resident] / cuda[0]:.2f}x")
                if resident and len(resident_modes) == 2:
                    print(f"Resident RKF stage speedup: {timings[packed, skip_stage_energy, merged, False] / cuda[0]:.2f}x")
            if (packed, skip_stage_energy, merged, resident) == (
                    active_pack_modes[0], stage_modes[0], active_merge_modes[0], resident_modes[0]):
                results[key] = cuda[0]
                if upload != upload_modes[0] and not instrumented:
                    baseline = results[exchange, flexo, shared, shared_exchange, summed, upload_modes[0]]
                    label = "Registered" if upload == "registered" else "Direct"
                    print(f"{label} spin upload speedup: {baseline / cuda[0]:.2f}x")
    if not instrumented:
        upload = upload_modes[0]
        if len(exchanges) == 2:
            for flexo, shared in product(flexo_modes, shared_modes):
                suffix = ", shared spins" if shared else ""
                print(f"CUDA exchange speedup (flexo {flexo.upper()}{suffix}): "
                      f"{results['cpu', flexo, shared, False, False, upload] / results['cuda', flexo, shared, False, False, upload]:.2f}x")
        if len(flexo_modes) == 2:
            for exchange in exchanges:
                print(f"CUDA flexo speedup (exchange {exchange.upper()}): "
                      f"{results[exchange, 'cpu', False, False, False, upload] / results[exchange, 'cuda', False, False, False, upload]:.2f}x")
        if len(shared_modes) == 2:
            for exchange in exchanges:
                print(f"Shared spin speedup (exchange {exchange.upper()}): "
                      f"{results[exchange, 'cuda', False, False, False, upload] / results[exchange, 'cuda', True, False, False, upload]:.2f}x")
        if len(exchange_shared_modes) == 2:
            print("Shared exchange spin speedup: "
                  f"{results['cuda', 'cuda', True, False, False, upload] / results['cuda', 'cuda', True, True, False, upload]:.2f}x")
        if len(sum_modes) == 2:
            print("GPU output sum speedup: "
                  f"{results['cuda', 'cuda', True, True, False, upload] / results['cuda', 'cuda', True, True, True, upload]:.2f}x")


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
