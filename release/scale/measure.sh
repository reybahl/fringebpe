#!/bin/bash
# Invoke at the root of a checkout. Only aggregate timings and input hashes leave the container.
set -euo pipefail
folder="$PWD/.scratch/scale"
mkdir -p "$folder"
while read -r key url; do
    output="$folder/$key.raw"
    max=16777216
    if [[ $key == agent ]]; then
        output="$folder/swe.parquet"
        max=113912058
    fi
    if [[ ! -e "$output" || $(wc -c < "$output") -ne $max ]]; then
        curl -fsSL --retry 3 --max-filesize "$max" --range "0-$((max-1))" "$url" -o "$output"
    fi
done <release/scale/urls.txt
uv run --no-project --python 3.12 --with pyarrow==26.0.1 --with zstandard==0.26.0 python release/scale/corpus.py "$folder"
cmp "$folder/corpus/manifest.json" release/scale/manifest.json
release/prepare.sh
docker build -t bpe-scale -f release/Dockerfile .
mkdir -p "$folder/results"
docker run --rm --network none --cpuset-cpus="${CPU:-0}" -e PYTHONPATH=/lab:/lab/release \
  -v "$folder/corpus:/corpus" -v "$folder/results:/results" bpe-scale bash release/scale/run.sh
