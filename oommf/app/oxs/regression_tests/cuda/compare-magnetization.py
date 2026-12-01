#!/usr/bin/env python3
"""Compare two OOMMF Magnetization fields cell by cell."""

import argparse
import math
from pathlib import Path
import subprocess
import sys

from benchmark_common import field_difference


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="reference Magnetization .omf or .ovf")
    parser.add_argument("candidate", type=Path, help="candidate Magnetization .omf or .ovf")
    parser.add_argument("--rtol", type=float, default=1e-3,
                        help="tolerance as a fraction of peak reference |M| (default: 0.001)")
    args = parser.parse_args()
    if not math.isfinite(args.rtol) or args.rtol < 0:
        parser.error("--rtol must be finite and nonnegative")

    try:
        peak, rms, reference_peak, _ = field_difference(
            args.reference.resolve(strict=True), args.candidate.resolve(strict=True),
            expected_units="A/m",
        )
        limit = args.rtol * reference_peak
        if not math.isfinite(limit) or not all(math.isfinite(v) and v >= 0 for v in (peak, rms)):
            raise ValueError("Non-finite or invalid comparison result")
    except subprocess.CalledProcessError as error:
        print((error.stderr or error.stdout or str(error)).strip(), file=sys.stderr)
        return 2
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        return 2

    print(f"Peak reference |M| = {reference_peak:.8g} A/m")
    print(f"Tolerance = {limit:.8g} A/m ({args.rtol:.6g} of peak reference |M|)")
    for name, value in (("Maximum cell |ΔM|", peak), ("RMS cell |ΔM|", rms)):
        print(f"{'PASS' if value <= limit else 'FAIL'} {name} = {value:.8g} A/m")
    passed = max(peak, rms) <= limit
    print("Result: PASS" if passed else "Result: FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
