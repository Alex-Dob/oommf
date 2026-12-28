#!/usr/bin/env bash
#SBATCH --job-name=flexo-compare
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=8
#SBATCH --gres=gpu:1
#SBATCH --time=00:30:00
#SBATCH --output=flexo-%j.log

# Submit from the root of a CUDA-enabled OOMMF checkout.
set -euo pipefail
cd "${SLURM_SUBMIT_DIR:-$PWD}"
tests="$PWD/oommf/app/oxs/regression_tests/cuda"
threads=${SLURM_CPUS_PER_TASK:-8}
time_ns=${TIME_NS:-0.1}
mode=${MODE:-resident}
timeout=${TIMEOUT_S:-900}

case "$mode" in
  resident)
    flags=(--exchange cuda --flexo cuda --share-spins on --share-exchange on
           --sum-outputs on --merge-partials on --cuda-rkf-stages on)
    ;;
  terms)
    flags=(--exchange cuda --flexo cuda)
    ;;
  cpu)
    flags=(--cpu-only)
    ;;
  *)
    echo "Expected MODE=resident, terms or cpu" >&2
    exit 2
    ;;
esac

export PYTHONUTF8=1
echo "Commit $(git rev-parse HEAD), host $(hostname), mode $mode, threads $threads"
echo "Time $time_ns ns, min_timestep 0, error_rate 0.1 deg/ns"
if [[ "$mode" != cpu ]]; then
  nvidia-smi --query-gpu=name,driver_version --format=csv
fi
exec python3 -u "$tests/benchmark-flexo.py" "$tests/flexo-adaptive.mif" \
  --threads "$threads" --time-ns "$time_ns" --timeout "$timeout" "${flags[@]}"
