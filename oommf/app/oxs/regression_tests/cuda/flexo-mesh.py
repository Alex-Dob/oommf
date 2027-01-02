#!/usr/bin/env python3
"""Run only the 4, 2 and 1 nm CUDA cases from the Flexo suite (Python 3.7+)."""

import argparse
import json
import math
import os
from pathlib import Path
import runpy
import shutil

HERE = Path(__file__).resolve().parent
suite = runpy.run_path(str(HERE / "flexo-suite.py"))
SIZES = (4, 2, 1)
BOX_NM = (800, 800, 20)
ENERGIES = ("total_J", "exchange_J", "demag_J", "anis_J", "flexo_J")


def mesh_cases():
    matrix = suite["matrix"]()
    cases = {}
    for h in SIZES:
        name = "mesh%d-gpu" % h
        # The suite's paired 4 nm case normally points to a CPU reference.
        cases[name] = dict(matrix[name], reference="", kind="mesh", iterations=0,
                           cells=(BOX_NM[0]//h)*(BOX_NM[1]//h)*(BOX_NM[2]//h))
    return cases


def prepare(out):
    oxs = out/"fixed"/"oommf"/"app"/"oxs"
    boxsi = oxs/"boxsi.tcl"
    text = boxsi.read_text(encoding="utf-8")
    marker = "Oc_EventHandler New _ Oxs Step [list set step %step]"
    if text.count(marker) != 1:
        raise ValueError("Unexpected Boxsi observer hook")
    observer = (HERE/"flexo-progress.tcl").read_text(encoding="utf-8")
    boxsi.write_text(text.replace(marker, marker+"\n"+observer), encoding="utf-8")
    cases = mesh_cases()
    for name, case in cases.items():
        d = out/name
        d.mkdir()
        (d/"case.mif").write_text(suite["model"](case), encoding="utf-8")
        print(name, case["cells"], "cells")
    (out/"cases.json").write_text(json.dumps(cases, indent=2))
    suite["summary"](out)


def validate(folder, case, stats):
    if stats["status"] != "CONVERGED" or not 0 <= stats["rate_deg_ns"] <= 0.1:
        raise ValueError("Relaxation incomplete in "+str(folder))
    h = case["nm"]
    with suite["spin"](folder).open("rb") as f:
        shape, bounds = suite["spin_header"](f)
        expected = tuple(v for n in BOX_NM for v in (0., n*1e-9))
        if (shape != tuple(n//h for n in BOX_NM) or
                not all(math.isclose(x,y,abs_tol=1e-20) for x,y in zip(expected,bounds))):
            raise ValueError("Incorrect spin geometry in "+str(folder))
        if os.fstat(f.fileno()).st_size - f.tell() < 24*case["cells"]:
            raise ValueError("Incomplete spin data in "+str(folder))


def reuse(out, previous, name, case):
    old, new = previous/name, out/name
    if not (old/"result.json").exists():
        return False
    stats = json.loads((old/"result.json").read_text())
    if stats["status"] != "CONVERGED":
        return False
    if (new/"case.mif").read_bytes() != (old/"case.mif").read_bytes():
        raise ValueError("MIF changed for "+name)
    validate(old, case, stats)
    if any(v != stats.get(k) for k,v in suite["metrics"](old).items()):
        raise ValueError("Inconsistent ODT or result.json for "+name)
    # Copy only completed outputs into a new job. No old files are modified.
    for pattern in ("*.omf", "*.odt", "console.log", "boxsi.log"):
        for path in old.glob(pattern):
            shutil.copy2(path, new/path.name)
    stats["reused_from"] = str(old)
    (new/"result.json").write_text(json.dumps(stats, indent=2))
    return True


def compare(out, a, b, rows):
    left, right = rows[a], rows[b]
    h, k = left["nm"], right["nm"]
    initial = max(abs(left["initial_m"+v]-right["initial_m"+v]) for v in "xyz")
    if not math.isfinite(initial) or initial > 1e-10:
        raise ValueError("Initial magnetization means differ for %d and %d nm" % (h,k))
    path_a, path_b = (suite["spin"](out/n) for n in (a,b))
    peak,rms = suite["mesh_difference"](path_a, path_b, h//k)
    # Also compare both adjacent pairs on identical 4 nm volumes.
    common = (peak,rms) if h == 4 else suite["mesh_difference"](path_a, path_b, h//k, 4//h)
    pair = dict(coarse_nm=h, fine_nm=k, initial_mean_delta=initial, max_dm=peak, rms_dm=rms,
                max_dm_on_4nm=common[0], rms_dm_on_4nm=common[1])
    for key in ENERGIES:
        diff = abs(left[key]-right[key])
        pair[key+"_abs"] = diff
        pair[key+"_rel_fine"] = diff/abs(right[key]) if right[key] else ""
    for key in ("mx","my","mz","angle_deg","time_ns"):
        pair[key+"_abs"] = abs(left[key]-right[key])
    print("%d vs %d nm | max |dm| %.6g | RMS %.6g | RMS on 4 nm %.6g | |dE| %.6g J" %
          (h,k,peak,rms,common[1],pair["total_J_abs"]))
    return pair


def study(out, execute, previous=None):
    cases = suite["cases"](out)
    if cases != mesh_cases():
        raise ValueError("Unexpected mesh configuration")
    if previous and (out/"revision.txt").read_bytes() != (previous/"revision.txt").read_bytes():
        raise ValueError("RESUME must point to a study of the same Git commit")
    names = []
    pairs = []
    for name, case in cases.items():
        h = case["nm"]
        if execute:
            if previous and reuse(out, previous, name, case):
                print("Reused",name,"from",previous)
            else:
                print("Starting",name,"|",case["cells"],"cells")
                os.environ["FLEXO_PROGRESS_LABEL"] = "CUDA | %d nm" % h
                if not suite["run_case"](out,name):
                    raise RuntimeError("Check %s/result.json and console.log" % name)
        rows = suite["summary"](out)
        stats = rows[name]
        validate(out/name, case, stats)
        print("%d nm | %d steps | %.9g ns | Max dm/dt %.8g deg/ns | E %.12g J | %.1f s" %
              (h, stats["steps"], stats["time_ns"], stats["rate_deg_ns"], stats["total_J"], stats["wall_s"]))
        # Write the adjacent comparison as soon as its two runs finish.
        for other in reversed(names):
            pairs.append(compare(out, other, name, rows))
            suite["csv_file"](out/"comparisons.csv",pairs)
        names.append(name)
    print("Change on refinement (4->2 nm, 2->1 nm). No automatic mesh tolerance.")
    for key in ("rms_dm_on_4nm", "max_dm_on_4nm", "total_J_abs", "exchange_J_abs", "flexo_J_abs"):
        first, second = pairs[0][key], pairs[1][key]
        print("%s: %.6g -> %.6g" % (key,first,second))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare","run","report"))
    parser.add_argument("folder", type=Path)
    args = parser.parse_args()
    out = args.folder.resolve()
    if args.action == "prepare":
        prepare(out)
    else:
        previous = os.environ.get("RESUME") if args.action == "run" else None
        study(out, args.action == "run", Path(previous).resolve() if previous else None)


if __name__ == "__main__":
    main()
