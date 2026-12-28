"""Final-state checks shared by the Oxs CPU/CUDA model benchmarks."""

import math
from pathlib import Path
import re
import subprocess


OOMMF = Path(__file__).resolve().parents[4] / "oommf.tcl"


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


def field_difference(reference, candidate, *, expected_units=None):
    result = subprocess.run(
        ["tclsh", str(OOMMF), "avfdiff", "-info", str(reference), str(candidate)],
        capture_output=True, text=True, check=True, timeout=60,
    )
    diff = re.search(
        r"(?:\(in ([^)]*)\))?: Max diff =\s*(\S+),[^\n]*RMS diff =\s*(\S+)",
        result.stdout,
    )
    magnitude = re.search(r"Max mag =\s*(\S+),", result.stdout)
    if not diff or not magnitude:
        raise RuntimeError(f"Could not compare {reference} and {candidate}\n{result.stdout}{result.stderr}")

    legacy_units, peak, rms = diff.groups()
    reference_header = re.search(
        r"\(in ([^;)]*)(?:; Labels: [^)]*)?\):\s*Min mag =", result.stdout
    )
    reference_units = reference_header[1] if reference_header else ""
    if reference_units == "{}":
        reference_units = ""
    candidate_header = re.search(r"^Column units: (.*), labels:", result.stdout, re.MULTILINE)
    units = legacy_units if legacy_units is not None else reference_units
    if candidate_header:
        units = candidate_header[1]
    if units == "{}":
        units = ""
    if expected_units is not None and (reference_units != expected_units or units != expected_units):
        raise RuntimeError(f"Both fields must be in {expected_units}.")
    reference_peak = float(magnitude[1])
    if not math.isfinite(reference_peak) or reference_peak < 0:
        raise RuntimeError(f"Invalid reference magnitude in {reference}")
    return float(peak), float(rms), reference_peak, units


def compare(cpu, cuda, *, driver, evolver, exchange, tol=1e-3, compare_time=True,
            extra_energies=(), profile=False, speedup_label="CPU/CUDA", magnetization=None):
    cpu_time, cpu_data, cpu_spin = cpu
    cuda_time, cuda_data, cuda_spin = cuda
    peak, rms, _, _ = field_difference(cpu_spin, cuda_spin)

    checks = [
        ("Maximum cell |Δm|", peak, tol),
        ("RMS cell |Δm|", rms, tol),
    ]
    if magnetization is not None:
        peak_M, rms_M, reference_peak, _ = field_difference(*magnetization, expected_units="A/m")
        limit_M = tol * reference_peak
        checks.extend((
            ("Maximum cell |ΔM| (A/m)", peak_M, limit_M),
            ("RMS cell |ΔM| (A/m)", rms_M, limit_M),
        ))
    for label, key in (
        ("Total energy relative error", evolver + "Total energy"),
        ("Demag energy relative error", "Oxs_Demag::Energy"),
        ("Exchange energy relative error", exchange + "Energy"),
        ("Maximum spin angle relative error", exchange + "Max Spin Ang"),
        *extra_energies,
    ):
        reference = cpu_data[key]
        error = abs(cuda_data[key] - reference) / max(abs(reference), 1e-30)
        checks.append((label, error, tol))
    t_cpu = cpu_data[driver + "Simulation time"]
    t_cuda = cuda_data[driver + "Simulation time"]
    if compare_time:
        checks.append(("Simulated time relative error",
                       abs(t_cuda-t_cpu) / max(abs(t_cpu), 1e-30), tol))
    else:
        print(f"Relaxation times: CPU {t_cpu*1e9:.12g} ns, CUDA {t_cuda*1e9:.12g} ns, "
              f"difference {abs(t_cuda-t_cpu)*1e9:.6g} ns (informational)")
    for axis in "xyz":
        key = driver + "m" + axis
        checks.append((f"Mean m{axis} absolute error",
                       abs(cuda_data[key] - cpu_data[key]), tol))

    if not profile:
        print(f"End-to-end speedup: {cpu_time / cuda_time:.2f}x {speedup_label}")
    print("Final-state comparison:")
    for label, value, limit in checks:
        status = "PASS" if 0 <= value <= limit else "FAIL"
        print(f"  {status} {label}: {value:.6g} (limit {limit:g})")
    if not all(0 <= value <= limit for _, value, limit in checks):
        raise RuntimeError("Results exceed the comparison tolerances")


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
    sizes = profile_values(console, "OXS_DEMAG_GRID", 6)
    if not all(value > 0 and value.is_integer() for value in sizes):
        raise RuntimeError(f"Invalid demag grid dimensions in {logfile}")
    mesh, fft = sizes[:3], sizes[3:]
    print("  Demag mesh: " + "x".join(str(int(value)) for value in mesh)
          + " | FFT grid: " + "x".join(str(int(value)) for value in fft)
          + f" ({math.prod(fft) / math.prod(mesh):.2f}x mesh volume)")
    calls, demag = profile_values(console, "OXS_DEMAG_BENCHMARK", 2)
    if calls < 1 or not calls.is_integer() or not 0 < demag <= elapsed:
        raise RuntimeError(f"Invalid total demag timing in {logfile}")

    print(f"  Steady-state demag: {demag:.3f} s ({100 * demag / elapsed:.1f}% of wall, "
          f"{int(calls)} calls)")
    print(f"  Other wall time (including setup and warm-up): {elapsed - demag:.3f} s")
    steps, rk, energy_calls, energy, step_energy = profile_values(console, "OXS_RK_PROFILE", 5)
    if "OXS_CUDA_RKF_SPINS " in console:
        retained, downloaded = profile_values(console, "OXS_CUDA_RKF_SPINS", 2)
        if not (retained.is_integer() and downloaded.is_integer()
                and downloaded <= retained <= steps):
            raise RuntimeError(f"Invalid CUDA RKF spin counts in {logfile}")
        print(f"  CUDA RKF accepted spin downloads: {int(downloaded)} "
              f"of {int(retained)} deferred states")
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
    if "OXS_CUDA_SUM_DOWNLOAD " in console:
        download, calls, packed = profile_values(console, "OXS_CUDA_SUM_DOWNLOAD", 3)
        print(f"        Combined CUDA download and optional packing: {download:.3f} s "
              f"({int(calls)} calls, {int(packed)} GPU-packed)")
    if "OXS_CUDA_SUM_BYTES " in console:
        (download_bytes,) = profile_values(console, "OXS_CUDA_SUM_BYTES", 1)
        print(f"        Combined CUDA output volume: {download_bytes / 2**20:.3f} MiB")
    if "OXS_CUDA_SUM_MERGED " in console:
        (merged,) = profile_values(console, "OXS_CUDA_SUM_MERGED", 1)
        print(f"        Separate partial downloads eliminated: {int(merged)}")
    print(f"      Parallel work and join: {chunk_workers:.3f} s "
          f"({100 * chunk_workers / elapsed:.1f}% of simulation wall)")
    print(f"      Reduce and publish outputs: {chunk_finalize:.3f} s")
    print(f"    Remaining energy evaluation time: {max(0, energy - sum(phases)):.3f} s")
    exchange_label = "Exchange kernel"
    if "OXS_EXCHANGE_CUDA " in console:
        (cuda_exchange,) = profile_values(console, "OXS_EXCHANGE_CUDA", 1)
        print(f"      CUDA exchange inside worker setup: {cuda_exchange:.3f} s")
        exchange_label = "Exchange output accumulation"
    if "OXS_FLEXO_CUDA " in console:
        flexo_calls, flexo_seconds = profile_values(console, "OXS_FLEXO_CUDA", 2)
        print(f"      CUDA flexo inside worker setup: {flexo_seconds:.3f} s "
              f"({int(flexo_calls)} calls)")
    print(f"  {exchange_label}: {exchange:.3f} worker-s ({int(exchange_calls)} evaluations, "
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
