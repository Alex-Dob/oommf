# Adaptive Flexo CPU/CUDA comparison

## Live relaxation on n6219

From the directory containing `oommf.tcl`, run

```bash
id=$(qsub -v OOMMF_DIR="$PWD",EVERY=100 app/oxs/regression_tests/cuda/flexo-relax.pbs)
echo "$id"
# Once the job starts
tail -f runs/"$id".relax.*/job.log
```

This job builds a private copy of the selected Git commit (REV defaults to
HEAD). It uses 32 threads, sm_80 and the default energy check. CPU and
resident CUDA each run until Max dm/dt ≤ 0.1 deg/ns. TIMEOUT_S defaults
to 18000 seconds per backend. The scalar observer in the job copy writes
the initial, first, periodic and final records to progress.log and job.log.
The benchmark still receives a single final row in each ODT.

## PBS on n6219

Submit from the directory containing `oommf.tcl`. The PBS script configures
GCC 8.2, CUDA 12.4 and Tcl/Tk 8.6.18. It requests 32 CPU slots but passes one
thread to both Boxsi runs by default. Python 3 and an NVIDIA GPU are required
for the comparison. The first command builds the CUDA executable before running.
Do not rebuild concurrently in the same checkout.

```bash
job=app/oxs/regression_tests/cuda/flexo-adaptive.pbs
qsub -v OOMMF_DIR="$PWD",BUILD=1 "$job"
# After the build, optionally run other configurations.
qsub -v OOMMF_DIR="$PWD",MODE=terms,THREADS=32 "$job"
```

OOMMF_DIR defaults to `$HOME/OOMMF_USATU/oommf` and also accepts the repository
root. By default PBS runs the CPU reference and resident CUDA independently
until Max dm/dt <= 0.1 deg/ns. Both must converge. The final state is checked
at each backend's own stopping point. Differences in relaxation time are
reported separately and do not fail this test. Omit TIME_NS for relaxation.
Only set TIME_NS explicitly to compare at a fixed physical time.
Set MODE=cpu for CPU only. PBS joins stdout and stderr. Look for the Results
line in the PBS output. TIMEOUT_S defaults to 18000 seconds per Boxsi run.

## Slurm

Run from the repository root on a Linux cluster. Use a separate checkout for
each branch. Load the site's CUDA, C++ compiler, Tcl/Tk and Python 3 modules.
Rebuild after switching branches or changing the shared Flexo header. Set
CUDA_HOME to the toolkit directory and CUDA_ARCH to the target architecture
if the Makefile defaults do not fit your cluster.

```bash
tests=oommf/app/oxs/regression_tests/cuda
make cuda-demag CUDA_HOME="${CUDA_HOME:-/usr/local/cuda}"
c++ -std=c++11 -O2 "$tests/flexo-gradient.cpp" -o ./flexo-gradient
./flexo-gradient
sbatch "$tests/flexo-adaptive.sbatch"
```

Pass site-specific account and partition flags to sbatch as needed. The job
requests one GPU and eight CPU cores for 30 minutes. It runs the CPU reference
and then CUDA on the same node. The default resident mode runs Demag, exchange,
Flexo and intermediate RKF stages on the GPU. Use terms mode to keep RKF on the
CPU and disable shared buffers while running those three energy terms on CUDA.

```bash
MODE=terms sbatch "$tests/flexo-adaptive.sbatch"
TIME_NS=0.01 sbatch "$tests/flexo-adaptive.sbatch"
```

Without Slurm, run `bash "$tests/flexo-adaptive.sbatch"` on an allocated GPU
node. For CPU only, run `MODE=cpu bash "$tests/flexo-adaptive.sbatch"`.
TIME_NS defaults to 0.1 (100 ps). TIMEOUT_S limits each Boxsi run to 900 seconds
by default. Increase both this limit and Slurm wall time for longer runs.

The MIF uses seed 42, 200 × 200 × 5 cells, 4 nm spacing, Ez = 2e7 V/m,
RKF54s, min_timestep 0 and error_rate 0.1 deg/ns. Compare equal physical times,
even if iteration counts differ. With --time-ns the benchmark sets
stopping_dm_dt to zero in generated models so a relaxed state does not end
the comparison early. Running benchmark-flexo.py without --time-ns preserves
the input model's relaxation criterion. The benchmark reports maximum and RMS spin
and magnetization differences, energy differences, mean magnetization, maximum
spin angle, final rates and wall times. It exits nonzero on errors, premature
termination or failed comparisons. The spin tolerance is 1e-3. Rates and wall
times are reported for context and do not determine pass/fail.

Read flexo-<jobid>.log and the unique results directory printed near the top.
Keep the generated MIF, console.log, ODT and both OMF files from each backend
when investigating failures. For a comparison across branches, use the same
GPU model, toolkit, thread count, mode and TIME_NS.
