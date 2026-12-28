# Adaptive Flexo CPU/CUDA comparison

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
even if iteration counts differ. The benchmark reports maximum and RMS spin
and magnetization differences, energy differences, mean magnetization, maximum
spin angle, final rates and wall times. It exits nonzero on errors, premature
termination or failed comparisons. The spin tolerance is 1e-3. Rates and wall
times are reported for context and do not determine pass/fail.

Read flexo-<jobid>.log and the unique results directory printed near the top.
Keep the generated MIF, console.log, ODT and both OMF files from each backend
when investigating failures. For a comparison across branches, use the same
GPU model, toolkit, thread count, mode and TIME_NS.
