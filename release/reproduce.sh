#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export CPU="${CPU:-3}"
export RESULTS="${RESULTS:-release/results/replay}"
mkdir -p "$RESULTS"
release/prepare.sh
docker build -f release/Dockerfile -t bpe-release .
release/container.sh bash release/sanitize.sh 2>&1 | tee "$RESULTS/sanitizers.log"
release/container.sh bash release/benchmarks.sh
python3 release/summarize.py
python3 release/tables.py > "$RESULTS/TABLES.md"
release/container.sh bash release/profile.sh
release/container.sh bash release/profile-qt.sh
