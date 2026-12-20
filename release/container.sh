#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
target="${RESULTS:-release/results}"
mkdir -p "$target"
exec docker run --rm --cpuset-cpus="${CPU:-3}" -e CPU="${CPU:-3}" -e PYTHONPATH=/lab:/lab/release \
  -v "$PWD/release:/lab/release:ro" -v "$PWD/$target:/results" \
  -v "$PWD/bpe.c:/lab/bpe.c:ro" -v "$PWD/bpe.h:/lab/bpe.h:ro" \
  -v "$PWD/check.py:/lab/check.py:ro" -v "$PWD/incremental.py:/lab/incremental.py:ro" bpe-release "$@"
