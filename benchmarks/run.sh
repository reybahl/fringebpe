#!/bin/bash
# Explicit full-suite entry points. Downloads and outputs remain in .scratch.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=${1:---help}
summarize() {
  uv run --no-project --python 3.12 --with duckdb==1.4.3 python benchmarks/summarize.py "$1" "$2"
}
scale() {
  if ! command -v docker >/dev/null; then echo 'C/Python reproduction requires Docker.' >&2; exit 1; fi
  export CPU=${CPU:-$(python3 -c 'import os;print(min(os.sched_getaffinity(0)) if hasattr(os,"sched_getaffinity") else 0)')}
  bash benchmarks/scale/measure.sh
  summarize scale .scratch/scale/results
}
node_bench() {
  bash js/bench/run.sh
  summarize node .scratch/js/results
}
browser_bench() {
  benchmark_chrome=${CHROME:-}
  if [[ -z $benchmark_chrome ]]; then
    for candidate in google-chrome chromium chromium-browser; do
      if command -v "$candidate" >/dev/null; then benchmark_chrome=$(command -v "$candidate"); break; fi
    done
  fi
  if [[ -z $benchmark_chrome && -x '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome' ]]; then
    benchmark_chrome='/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
  fi
  if [[ ! -x $benchmark_chrome ]]; then echo 'Set CHROME to a Chrome/Chromium executable.' >&2; exit 1; fi
  if [[ ! -f .scratch/js/fixtures/o200k_base-agent ]]; then
    bash benchmarks/scale/fetch.sh
    uv run --no-project --python 3.12 --with tiktoken==0.14.0 python js/bench/fixtures.py .scratch/scale/corpus .scratch/js/fixtures
  fi
  bash js/build.sh wasm
  npm ci --ignore-scripts --no-audit --no-fund --prefix js/bench
  npm ci --ignore-scripts --no-audit --no-fund --prefix js/browser
  node js/browser/run.mjs "$benchmark_chrome" .scratch/js/fixtures .scratch/js/chrome
  summarize browser .scratch/js/chrome
}
case "$mode" in
  scale) scale ;;
  node) node_bench ;;
  browser) browser_bench ;;
  all) scale; node_bench; browser_bench ;;
  --help) printf 'Full benchmarks: make bench-scale | make bench-js | make bench-browser | make bench-all\nQuick local C benchmark: make bench\nResults are written under .scratch; published measurements are never overwritten.\n' ;;
  *) echo "Unknown suite: $mode" >&2; exit 2 ;;
esac
