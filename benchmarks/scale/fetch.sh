#!/bin/bash
# Recreate pinned text samples from public sources. Run at the repository root.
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
done <benchmarks/scale/urls.txt
uv run --no-project --python 3.12 --with pyarrow==26.0.1 --with zstandard==0.26.0 python benchmarks/scale/corpus.py "$folder"
cmp "$folder/corpus/manifest.json" benchmarks/scale/manifest.json
