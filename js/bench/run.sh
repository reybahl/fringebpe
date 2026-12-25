#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
fixtures="$PWD/.scratch/js/fixtures"
out="$PWD/.scratch/js/results"
mkdir -p "$out"
bash benchmarks/scale/fetch.sh
uv run --no-project --python 3.12 --with tiktoken==0.14.0 python js/bench/fixtures.py .scratch/scale/corpus "$fixtures"
npm ci --ignore-scripts --no-audit --no-fund --prefix js/bench
CC=${CC:-cc} bash js/build.sh
if [[ $(uname) == Linux ]] && command -v taskset >/dev/null; then
  cpu=${CPU:-$(python3 -c 'import os;print(min(os.sched_getaffinity(0)))')}
  taskset -c "$cpu" bash js/bench/main.sh "$fixtures" "$out"
  taskset -c "$cpu" node js/bench/append.mjs "$fixtures" >"$out/append.csv"
else
  bash js/bench/main.sh "$fixtures" "$out"
  node js/bench/append.mjs "$fixtures" >"$out/append.csv"
fi
