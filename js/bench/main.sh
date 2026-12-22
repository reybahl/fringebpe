#!/bin/bash
set -euo pipefail
fixtures=$1
out=$2
mkdir -p "$out"
{
 uname -smr
 taskset -pc $$
 node -p 'JSON.stringify(process.versions)'
 node -p 'require("node:os").cpus()[0].model'
 cc --version |head -1
 sha256sum bpe.c bpe.h js/{addon.c,*.mjs,build/*} js/bench/{package-lock.json,*.mjs}
} > "$out/platform.txt"
node js/test.mjs "$fixtures" > "$out/check.log"
echo 'model,corpus,sample,trial,mode,engine,bytes,tokens,reps,ns,error' > "$out/throughput.csv"
for model in o200k_base cl100k_base;do
  node --expose-gc js/bench/throughput.mjs "$model" "$fixtures" >> "$out/throughput.csv"
done
