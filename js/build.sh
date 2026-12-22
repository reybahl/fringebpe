#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p js/build
if [[ ${1:-both} != wasm ]]; then
  headers="${NODE_INCLUDE:-$(node -p "require('node:path').resolve(process.execPath,'../../include/node')")}"
  opts=(-shared)
  if [[ $(uname) = Darwin ]]; then opts=(-bundle -undefined dynamic_lookup); fi
  "${CC:-cc}" -O3 -std=c11 -fPIC -fvisibility=hidden -Dadvance=fringebpe_advance -DASCII_DISPATCH -Wall -Wextra -Werror -I"$headers" \
    "${opts[@]}" js/addon.c bpe.c -o js/build/fringe.node
fi
if [[ ${1:-both} != native ]]; then
  uv run --no-project --python 3.12 --with ziglang==0.14.1 python -m ziglang cc -target wasm32-wasi -mexec-model=reactor \
    -std=c11 -O3 -DNDEBUG -DASCII_DISPATCH -msimd128 -mbulk-memory \
    -Wl,--export=tokenize -Wl,--export=advance -Wl,--export=__heap_base \
    -Wl,--strip-all bpe.c -o js/build/fringe.wasm
fi
