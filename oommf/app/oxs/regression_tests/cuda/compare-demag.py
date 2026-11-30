#!/usr/bin/env python3
"""Compare double-precision CPU and CUDA demag fields and energy densities."""

import argparse
import math
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


HERE = Path(__file__).resolve().parent
OOMMF = HERE.parents[3] / "oommf.tcl"


def read_ovf(output_dir, extension, count):
    (path,) = output_dir.glob(f"*.{extension}")
    lines = path.read_text().splitlines()
    start = lines.index("# Begin: Data Text") + 1
    end = lines.index("# End: Data Text")
    values = [float(value) for line in lines[start:end] for value in line.split()]
    if len(values) != count or not all(map(math.isfinite, values)):
        raise RuntimeError(f"Expected {count} finite values in {path}")
    return values


def run_case(outdir, backend, nx, ny, nz, periodic, zero_self, *, gpu_post=False, exchange=False):
    outdir.mkdir()
    parameters = (
        f"backend {backend} nx {nx} ny {ny} nz {nz} "
        f"periodic {periodic} zero_self_demag {zero_self} gpu_post {int(gpu_post)} "
        f"exchange_only {int(exchange)}"
    )
    subprocess.run(
        [
            "tclsh", str(OOMMF), "boxsi", "+fg", str(HERE / "demag.mif"),
            "-parameters", parameters, "-outdir", str(outdir),
            "-logfile", str(outdir / "boxsi.log"),
            "-threads", "2", "-exitondone", "1",
        ],
        cwd=outdir, check=True, timeout=60,
    )
    count = nx * ny * nz
    return read_ovf(outdir, "ohf", 3 * count), read_ovf(outdir, "oef", count)


def compare(name, reference, actual):
    scale = max(1.0, max(map(abs, reference)))
    error = max(abs(a - b) for a, b in zip(reference, actual)) / scale
    if error > 1e-10:
        raise RuntimeError(f"{name} differs from CPU by {error:.3g} of peak magnitude")
    print(f"{name} matches CPU ({error:.3g} of peak magnitude)", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--exchange", action="store_true",
                       help="check six-neighbor exchange instead of demag")
    modes.add_argument("--gpu-post", action="store_true",
                        help="check CUDA with GPU packing and postprocessing enabled")
    args = parser.parse_args()
    cases = {
        "3d": (3, 4, 2, "none", 0),
        "periodic-y": (3, 4, 1, "y", 0),
        "singleton-x": (1, 4, 3, "none", 1),
    }
    if args.exchange:
        cases["periodic-xyz"] = (3, 4, 2, "xyz", 0)
    with TemporaryDirectory(prefix="oommf-cuda-demag-") as temp:
        for name, case in cases.items():
            root = Path(temp)
            cpu = run_case(root / f"{name}-cpu", "cpu", *case, exchange=args.exchange)
            cuda = run_case(root / f"{name}-cuda", "cuda", *case, gpu_post=args.gpu_post,
                            exchange=args.exchange)
            for label, reference, actual in zip(("field", "energy density"), cpu, cuda):
                compare(f"{name} {label}", reference, actual)


if __name__ == "__main__":
    main()
