#!/usr/bin/env python3
"""Compare demag backends on the same saved 800 x 800 x 20 nm spin field."""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from benchmark_common import OOMMF


def run_case(directory, snapshot, backend, gpu_post, threads):
    directory.mkdir()
    model = directory / "demag-snapshot-800x800.mif"
    shutil.copyfile(Path(__file__).with_name(model.name), model)
    (directory / "cpu-spin.omf").symlink_to(snapshot)
    console = directory / "console.log"
    with console.open("w") as log:
        result = subprocess.run(
            ["tclsh", str(OOMMF), "boxsi", "+fg", str(model),
             "-parameters", f"backend {backend} gpu_post {gpu_post}",
             "-outdir", str(directory), "-logfile", str(directory / "boxsi.log"),
             "-threads", str(threads), "-exitondone", "1"],
            cwd=directory, stdout=log, stderr=subprocess.STDOUT, check=False,
        )

    if result.returncode:
        raise RuntimeError(f"{directory.name}: Boxsi exited with {result.returncode}. See {console}")

    # Boxsi can return without writing fields after an input error.
    results = {}
    for ext in ("ohf", "oef"):
        files = list(directory.glob(f"*.{ext}"))
        if len(files) != 1 or files[0].stat().st_size == 0:
            raise RuntimeError(f"{directory.name}: missing or invalid .{ext} output. See {console}")
        results[ext] = files[0]
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("spin", type=Path, help="saved CPU Spin .omf file")
    parser.add_argument("--threads", type=int, default=32)
    parser.add_argument("--cpu-only", action="store_true", help="generate the reference fields")
    args = parser.parse_args()
    snapshot = args.spin.resolve()
    if not snapshot.is_file():
        parser.error(f"spin file does not exist: {snapshot}")
    if args.threads < 1:
        parser.error("--threads must be positive")

    out = Path(tempfile.mkdtemp(prefix="demag-snapshot-", dir=Path.cwd()))
    print(f"Results: {out}", flush=True)
    cpu = run_case(out / "cpu", snapshot, "cpu", 0, args.threads)
    if args.cpu_only:
        return
    pack = run_case(out / "pack", snapshot, "cuda", 0, args.threads)
    post = run_case(out / "post", snapshot, "cuda", 1, args.threads)
    for ext in ("ohf", "oef"):
        for label, reference, candidate in (("CPU -> pack", cpu, pack), ("pack -> post", pack, post)):
            print(f"{label} (.{ext})", flush=True)
            subprocess.run(
                ["tclsh", str(OOMMF), "avfdiff", "-info", str(reference[ext]), str(candidate[ext])],
                check=True,
            )


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error))
