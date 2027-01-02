#!/usr/bin/env python3
"""Generate and queue independent Flexo relaxation runs on PBS (Python 3.7+)."""

import argparse
from array import array
import csv
import hashlib
import json
import math
import os
from pathlib import Path
from benchmark_common import field_difference
import re
import runpy
import shutil
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
TESTS = Path("app/oxs/regression_tests/cuda")
BENCH = runpy.run_path(str(HERE / "benchmark-flexo.py"))
TEMPLATE = (HERE / "flexo-adaptive.mif").read_text(encoding="utf-8")


def matrix(fine_cpu=False):
    runs = {}

    def add(name, backend="cpu", floor="0", rate="0.1",
            seed=42, field="2e7", nm=4, reference="", kind=""):
        runs[name] = dict(name=name, backend=backend, version="fixed", floor=floor,
                          rate=rate, seed=seed, field=field, nm=nm,
                          reference=reference, kind=kind)

    def pair(name, **options):
        add(name+"-cpu", **options)
        add(name+"-gpu", "resident", reference=name+"-cpu", kind="backend", **options)

    pair("base")
    # base-cpu already covers min_timestep 0 and error_rate 0.1.
    add("fixed-free-r1", rate="1", reference="base-cpu", kind="model")
    add("fixed-1ps-r01", floor="1e-12", reference="base-cpu", kind="model")
    add("fixed-1ps-r1", floor="1e-12", rate="1", reference="base-cpu", kind="model")
    for mode in ("demag", "exchange", "terms", "flexo"):
        add(mode, mode, reference="base-cpu", kind="backend")
    pair("tight", rate="0.01")
    pair("seed43", seed=43)
    for field in ("0", "2e6", "-2e6", "5e6", "-5e6", "-2e7"):
        pair("E"+field, field=field)
    pair("mesh4")
    for nm in (2, 1):
        if fine_cpu:
            pair("mesh"+str(nm), nm=nm)
        else:
            add("mesh%d-gpu" % nm, "resident", nm=nm)
    return runs


def model(case, trace=False):
    source = TEMPLATE.replace("RandomSeed 42", "RandomSeed %d" % case["seed"])
    source = source.replace("200 x 200 x 5 cells. Use benchmark-flexo.py.",
                            "%d nm cells." % case["nm"])
    source = source.replace("vector {0 0 2e7}", "vector {0 0 %s}" % case["field"])
    source = source.replace("min_timestep 0", "min_timestep "+case["floor"])
    source = source.replace("error_rate 0.1", "error_rate "+case["rate"])
    if trace and case["backend"] == "cpu" and case["nm"] == 4:
        source = source.replace("method rkf54s", "method rkf54s\n  trace_rkf_steps 1")
    if case["nm"] != 4:
        # Draw once per original cell, then sample that field on the fine mesh.
        cell = " ".join([str(case["nm"])+"e-9"]*3)
        source = source.replace("cellsize {4e-9 4e-9 4e-9}", "cellsize {%s}" % cell)
        source = source.replace("Specify Oxs_Demag", """Specify Oxs_RectangularMesh:initial {
  atlas :atlas
  cellsize {4e-9 4e-9 4e-9}
}
Specify Oxs_Demag""")
    if case["name"].startswith("mesh"):
        grid = ":mesh" if case["nm"] == 4 else ":initial"
        source = source.replace("min_norm 0.9", "cache_grid "+grid+"\n    min_norm 0.9")
    mode = case["backend"]
    resident = mode == "resident"
    source = BENCH["benchmark_mif"](
        source, "cuda" if mode in ("demag", "terms", "resident") else "cpu",
        "cuda" if mode in ("exchange", "terms", "resident") else "cpu",
        case.get("iterations", 120000 if case["nm"] == 4 else 500000),
        flexo="cuda" if mode in ("flexo", "terms", "resident") else "cpu",
        share_spins=resident, share_exchange=resident, sum_outputs=resident,
        merge_partials=resident, cuda_rkf_stages=resident)
    source = source.replace("Destination archive mmArchive", "Destination archive mmArchive new")
    return source.replace("Schedule DataTable archive Done",
                          "Schedule DataTable archive Step 100\nSchedule DataTable archive Done")


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT.parent)


def include_flexo_sources(fixed):
    # git archive omits an applied but uncommitted EDMI patch. Only copy
    # tracked Flexo sources and their matching regression test, never binaries.
    module = Path("app/oxs/local/flexomeenergy")
    files = [p.relative_to(fixed) for p in (fixed/module).glob("flexomeenergy*")
             if p.suffix in (".h", ".cc", ".cu")]
    files.append(TESTS/"flexo-gradient.cpp")
    changes = []
    for path in sorted(files):
        data = (ROOT/path).read_bytes()
        if data.replace(b"\r\n", b"\n") != (fixed/path).read_bytes().replace(b"\r\n", b"\n"):
            (fixed/path).write_bytes(data)
            changes.append("local sha256 " + hashlib.sha256(data).hexdigest() + " " + path.as_posix())
    return changes


def snapshot(out):
    rev = git("rev-parse", "HEAD").decode().strip()
    # Do not touch the live checkout or reuse stale binaries.
    fixed = out/"fixed"/"oommf"
    fixed.mkdir(parents=True)
    with subprocess.Popen(["git","archive",rev+":oommf","app","pkg","config",
                           "oommf.tcl","makerules.tcl"], cwd=ROOT.parent,
                          stdout=subprocess.PIPE) as archive:
        subprocess.run(["tar","-xf","-"],stdin=archive.stdout,cwd=fixed,check=True)
        if archive.wait():
            raise RuntimeError("git archive failed")
    sources = ["current "+rev] + include_flexo_sources(fixed)
    (out/"revision.txt").write_text("\n".join(sources)+"\n")
    return "trace_rkf_steps" in (fixed/"app/oxs/ext/rungekuttaevolve.cc").read_text(encoding="utf-8")


def prepare(out, fine_cpu):
    out.mkdir(parents=True,exist_ok=False)
    trace = snapshot(out)
    shutil.copyfile(__file__,out/"fixed"/"oommf"/TESTS/"flexo-suite.py")
    runs = matrix(fine_cpu)
    for name, case in runs.items():
        folder = out/name
        folder.mkdir()
        (folder/"case.mif").write_text(model(case,trace),encoding="utf-8")
    (out/"cases.json").write_text(json.dumps(runs,indent=2))
    shutil.copyfile(HERE/"flexo-suite.pbs",out/"job.pbs")
    (out/"logs").mkdir()


def submit(out):
    runs = cases(out)
    if (out/"legacy").exists() or any(c.get("version") != "fixed" for c in runs.values()):
        raise RuntimeError("This run includes pre-fix Flexo. Submit to a new directory.")
    # A serial afterany chain avoids two jobs competing for the default GPU.
    jobs = ["build", *runs, "report"]
    records = out/"jobs.tsv"
    done = records.read_text().splitlines() if records.exists() else []
    if [line.split()[0] for line in done] != jobs[:len(done)]:
        raise RuntimeError("Run directory has an inconsistent job list")
    last = done[-1].split()[1] if done else ""
    with records.open("a") as log:
        for i,job in enumerate(jobs[len(done):],len(done)):
            cmd = ["qsub","-N","flx%02d" % i,"-v","CASE="+job,
                   "-o",str(out/"logs"/(job+".log"))]
            if last:
                cmd.extend(["-W","depend=afterany:"+last])
            last = subprocess.check_output(cmd+["job.pbs"],cwd=out,text=True).strip()
            if not last or any(c.isspace() for c in last):
                raise RuntimeError("Unexpected qsub response: "+repr(last))
            print(job,last,flush=True)
            print(job,last,sep="\t",file=log,flush=True)


def cases(out):
    return json.loads((out/"cases.json").read_text())


def build(out):
    src = out/"fixed"/"oommf"/TESTS
    subprocess.run(["g++","-std=c++11","-O2",str(src/"flexo-gradient.cpp"),
                    "-o",str(out/"gradient")],check=True)
    subprocess.run([str(out/"gradient")],check=True)
    for test in ("test_flexo_stop.py", "test_flexo_suite.py"):
        subprocess.run([sys.executable,str(src/test)],check=True)
    root = out/"fixed"/"oommf"
    print("Building",root,flush=True)
    subprocess.run(["tclsh","oommf.tcl","pimake","-parallel","6"],cwd=root,check=True)
    (out/"fixed"/"ready").touch()


def read_odt(folder):
    table, = folder.glob("*.odt")
    lines = table.read_text(errors="replace").splitlines()
    header = next(s for s in lines if s.startswith("# Columns:"))
    cols = [a or b for a,b in re.findall(r"\{([^{}]+)\}|(\S+)", header[10:])]
    rows = []
    for line in lines:
        if not line.strip() or line.startswith("#"):
            continue
        vals = list(map(float,line.split()))
        if len(vals)!=len(cols) or not all(map(math.isfinite,vals)):
            raise ValueError("Invalid ODT row")
        rows.append(dict(zip(cols,vals)))
    return rows


def metrics(folder):
    rows = read_odt(folder)
    ev, dr, ex = BENCH["EVOLVER"], BENCH["DRIVER"], BENCH["EXCHANGE"]
    last = rows[-1]
    result = dict(steps=int(last[dr+"Iteration"]), time_ns=last[dr+"Simulation time"]*1e9,
                  rate_deg_ns=last[ev+"Max dm/dt"], total_J=last[ev+"Total energy"],
                  flexo_J=last[BENCH["FLEXO"]], exchange_J=last[ex+"Energy"],
                  demag_J=last["Oxs_Demag::Energy"], angle_deg=last[ex+"Max Spin Ang"],
                  last_dt_s=last[dr+"Last time step"], **{"m"+a:last[dr+"m"+a] for a in "xyz"})
    if "Oxs_UniaxialAnisotropy:anis:Energy" in last:
        result["anis_J"] = last["Oxs_UniaxialAnisotropy:anis:Energy"]
    if rows[0][dr+"Iteration"] != 0:
        raise ValueError("Missing initial ODT sample")
    result.update({"initial_m"+a:rows[0][dr+"m"+a] for a in "xyz"})
    result["sampled_energy_increases"] = sum(b[ev+"Total energy"] > a[ev+"Total energy"]
                                               for a,b in zip(rows,rows[1:]))
    attempts = forced = rejects = 0
    with (folder/"console.log").open(errors="replace") as log:
        for line in log:
            if "OXS_RKF_STEP " in line:
                attempts += 1
                forced += int(" forced=1 " in line and " accepted=1 " in line)
                rejects += int(" accepted=0 " in line)
    if attempts:
        result.update(attempts=attempts,forced=forced,rejected=rejects)
    return result


def spin(folder):
    path, = folder.glob("*-Spin-*.omf")
    if not path.stat().st_size:
        raise ValueError("Empty spin output")
    return path


def doubles(handle, count):
    data = array("d")
    data.fromfile(handle, count)
    if sys.byteorder != "little":
        data.byteswap()
    return data


def spin_header(handle):
    header = {}
    for line in handle:
        if line.strip() == b"# Begin: Data Binary 8":
            break
        key, _, val = line.decode("utf-8").partition(":")
        header[key.lstrip("# ")] = val.strip()
    if header.get("valuedim") != "3" or doubles(handle, 1)[0] != 123456789012345.:
        raise ValueError("Expected rectangular OVF 2.0 binary 8 spin data")
    size = tuple(int(header[a+"nodes"]) for a in "xyz")
    bounds = tuple(float(header[a+b]) for a in "xyz" for b in ("min","max"))
    return size, bounds


def averaged_plane(handle, nx, ny, factor):
    """Read factor xy slices, returning one plane of vector volume averages."""
    n = nx*ny*3
    if factor == 1:
        return doubles(handle, n)
    avg = [0.]*n
    for dz in range(factor):
        for y in range(ny*factor):
            row = doubles(handle, nx*factor*3)
            offset = (y//factor)*nx*3
            for x in range(nx*factor):
                i = offset+(x//factor)*3
                avg[i] += row[x*3]
                avg[i+1] += row[x*3+1]
                avg[i+2] += row[x*3+2]
    scale = 1./factor**3
    return [v*scale for v in avg]


def mesh_difference(coarse, fine, factor, coarse_block=1):
    """Compare both fields on common volumes without normalizing the averages."""
    with coarse.open("rb") as left, fine.open("rb") as right:
        shape, box = spin_header(left)
        size, bounds = spin_header(right)
        if (factor < 1 or coarse_block < 1 or any(n <= 0 or n % coarse_block for n in shape)
                or size != tuple(n*factor for n in shape)
                or not all(math.isclose(x,y,abs_tol=1e-20) for x,y in zip(box,bounds))):
            raise ValueError("Incompatible mesh dimensions or bounds")
        nx, ny, nz = (n//coarse_block for n in shape)
        peak = total = 0.
        for z in range(nz):
            ref = averaged_plane(left, nx, ny, coarse_block)
            avg = averaged_plane(right, nx, ny, coarse_block*factor)
            for i in range(0,nx*ny*3,3):
                sq = sum((ref[j]-avg[j])**2 for j in range(i,i+3))
                peak = max(peak,sq)
                total += sq
        if not math.isfinite(total):
            raise ValueError("Non-finite spin differences")
        return math.sqrt(peak), math.sqrt(total/(nx*ny*nz))


def run_case(out, name):
    case = cases(out)[name]
    d = out/name
    if case["version"] != "fixed":
        raise RuntimeError("Only fixed Flexo cases are supported")
    root = out/"fixed"
    if not (root/"ready").exists():
        raise RuntimeError("Missing build of "+case["version"])
    if (d/"console.log").exists():
        raise RuntimeError("Output directory already used: "+str(d))
    threads = int(os.environ.get("THREADS","32"))
    limit = int(os.environ.get("TIMEOUT_S", "18000" if case["nm"]==4 else "86400"))
    cmd = ["tclsh",str(root/"oommf"/"oommf.tcl"),"boxsi","+fg",str(d/"case.mif"),
           "-outdir",str(d),"-logfile",str(d/"boxsi.log"),"-threads",str(threads),
           "-exitondone","1","-kill","archive"]
    print(case,cmd,flush=True)
    stats = dict(status="ERROR",threads=threads)
    start = time.monotonic()
    try:
        with (d/"console.log").open("w") as log:
            proc = subprocess.run(cmd,cwd=d,stdout=log,stderr=subprocess.STDOUT,timeout=limit or None)
        if proc.returncode:
            raise RuntimeError("Boxsi exit "+str(proc.returncode))
        stats.update(metrics(d))
        spin(d)
        rate = stats["rate_deg_ns"]
        if rate < 0:
            raise ValueError("Negative maximum rate")
        stats["status"] = "CONVERGED" if rate<=.1 else "NOT_CONVERGED"
    except subprocess.TimeoutExpired:
        stats["status"]="TIMEOUT"
    except Exception as exc:
        stats["error"]=str(exc)
    finally:
        stats["wall_s"]=time.monotonic()-start
        (d/"result.json").write_text(json.dumps(stats,indent=2))
        summary(out)
    print(stats,flush=True)
    return stats["status"]=="CONVERGED"


def csv_file(path, records):
    with path.open("w",newline="",encoding="utf-8") as handle:
        writer=csv.DictWriter(handle,fieldnames=list(dict.fromkeys(k for r in records for k in r)))
        writer.writeheader()
        writer.writerows(records)


def summary(out):
    rows = {}
    for name,case in cases(out).items():
        result=out/name/"result.json"
        stats=json.loads(result.read_text()) if result.exists() else {"status":"MISSING"}
        rows[name]={**case,**stats}
    csv_file(out/"summary.csv",list(rows.values()))
    return rows


def report(out):
    rows = summary(out)
    for name,stats in rows.items():
        print(name,stats["status"],stats.get("time_ns","-"),"ns",stats.get("rate_deg_ns","-"),"deg/ns")
    pairs=[(r["reference"],n,r["kind"]) for n,r in rows.items() if r["reference"]]
    for suffix in ("cpu","gpu"):
        pairs.append(("base-"+suffix,"tight-"+suffix,"tolerance"))
        if "mesh2-"+suffix in rows:
            pairs.append(("mesh4-"+suffix,"mesh2-"+suffix,"mesh"))
            pairs.append(("mesh2-"+suffix,"mesh1-"+suffix,"mesh"))
    comparisons=[]
    good=all(r["status"]=="CONVERGED" for r in rows.values())
    for a,b,kind in pairs:
        left,right=rows[a],rows[b]
        info=dict(reference=a,candidate=b,kind=kind,status="SKIPPED")
        comparisons.append(info)
        if left["status"]!="CONVERGED" or right["status"]!="CONVERGED":
            continue
        info["delta_time_ns"]=right["time_ns"]-left["time_ns"]
        info["wall_ratio"]=left["wall_s"]/right["wall_s"]
        for key in ("total_J","demag_J","exchange_J","flexo_J","angle_deg"):
            info[key+"_rel"]=abs(right[key]-left[key])/max(abs(left[key]),1e-30)
        for key in ("mx","my","mz"):
            info[key+"_abs"]=abs(right[key]-left[key])
        info["status"]="INFO"
        try:
            info["initial_mean_delta"]=max(abs(left["initial_m"+a]-right["initial_m"+a])
                                           for a in "xyz")
            if info["initial_mean_delta"] > 1e-10:
                raise ValueError("Initial magnetization means differ")
            if kind=="mesh":
                peak,rms=mesh_difference(spin(out/a),spin(out/b),left["nm"]//right["nm"])
            else:
                peak,rms,_,_=field_difference(spin(out/a),spin(out/b))
            if not all(math.isfinite(v) and v>=0 for v in (peak,rms)):
                raise ValueError("Invalid spin difference")
            info.update(max_dm=peak,rms_dm=rms)
            if kind=="backend":
                errors=[v for k,v in info.items() if k.endswith(("_abs","_rel"))]
                info["status"]="PASS" if max([peak,rms]+errors)<=1e-3 else "FAIL"
                good &= info["status"]=="PASS"
        except Exception as exc:
            good=False
            info.update(status="ERROR",error=str(exc))
        print(a,b,info["status"],info.get("max_dm","-"),info.get("rms_dm","-"))
    csv_file(out/"comparisons.csv",comparisons)
    return good


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=("plan","prepare","submit","job","report"))
    parser.add_argument("folder",nargs="?",type=Path)
    parser.add_argument("--fine-cpu",action="store_true",help="also run CPU at 2 and 1 nm")
    args=parser.parse_args()
    if args.action=="plan":
        for name,c in matrix(args.fine_cpu).items():
            print(name,c["version"],c["backend"],"mesh",c["nm"],"nm","Ez",c["field"],
                  "floor",c["floor"],"rate",c["rate"],"seed",c["seed"])
        return 0
    if not args.folder:
        parser.error("Provide a run directory")
    out=args.folder.resolve()
    if args.action in ("prepare","submit"):
        if not out.exists() or args.action=="prepare":
            prepare(out,args.fine_cpu)
        if args.action=="submit":
            submit(out)
        return 0
    name="report" if args.action=="report" else os.environ["CASE"]
    if name=="build":
        build(out)
        return 0
    return 0 if (report(out) if name=="report" else run_case(out,name)) else 1


if __name__=="__main__":
    sys.exit(main())
