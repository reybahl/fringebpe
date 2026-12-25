#!/bin/bash
# Invoke at the root of a checkout. Only aggregate timings and input hashes leave the container.
set -euo pipefail
folder="$PWD/.scratch/scale"
bash benchmarks/scale/fetch.sh
bash benchmarks/prepare.sh
docker build -t bpe-scale -f benchmarks/Dockerfile .
mkdir -p "$folder/results"
docker run --rm --network none --cpuset-cpus="${CPU:-0}" -e PYTHONPATH=/lab:/lab/python \
  -v "$folder/corpus:/corpus" -v "$folder/results:/results" bpe-scale bash benchmarks/scale/run.sh
