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


def compare(cpu, cuda, *, driver, evolver, exchange, tol=1e-3,
            extra_energies=(), profile=False, speedup_label="CPU/CUDA"):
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
        ("Maximum cell |Δm|", peak, tol),
        ("RMS cell |Δm|", rms, tol),
    ]
    for label, key in (
        ("Total energy relative error", evolver + "Total energy"),
        ("Demag energy relative error", "Oxs_Demag::Energy"),
        ("Exchange energy relative error", exchange + "Energy"),
        ("Maximum spin angle relative error", exchange + "Max Spin Ang"),
        ("Simulated time relative error", driver + "Simulation time"),
        *extra_energies,
    ):
        reference = cpu_data[key]
        error = abs(cuda_data[key] - reference) / max(abs(reference), 1e-30)
        checks.append((label, error, tol))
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
