#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
fixtures="$PWD/.scratch/js/fixtures"
out="$PWD/.scratch/js/results"
mkdir -p "$out"
bash release/scale/fetch.sh
uv run --no-project --python 3.12 --with tiktoken==0.14.0 python js/bench/fixtures.py .scratch/scale/corpus "$fixtures"
npm ci --ignore-scripts --no-audit --no-fund --prefix js/bench
CC=gcc bash js/build.sh
cpu=${CPU:-$(python3 -c 'import os;print(min(os.sched_getaffinity(0)))')}
taskset -c "$cpu" bash js/bench/main.sh "$fixtures" "$out"
taskset -c "$cpu" bash js/bench/extras.sh "$fixtures" "$out"
