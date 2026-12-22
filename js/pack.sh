#!/bin/bash
# Private, portable preview. No lifecycle scripts or model downloads on install.
set -euo pipefail
cd "$(dirname "$0")/.."
bash js/build.sh wasm
dest=$(mktemp -d "${TMPDIR:-/tmp}/fringebpe-npm.XXXXXXXX")
mkdir -p "$dest/js/build"
cp LICENSE release/pypi/{LICENSE-*.txt,NOTICE.txt} js/{README.md,package.json} bpe.c bpe.h ./*.tkb "$dest/"
cp js/{api.mjs,index.mjs,index.d.mts,wasm.mjs,wasm.d.mts,addon.c,build.sh} "$dest/js/"
cp js/build/fringe.wasm "$dest/js/build/"
(cd "$dest" && shasum -a 256 -c -) <models.sha256
(cd "$dest" && npm pack --ignore-scripts --pack-destination "$OLDPWD/js")
