#!/bin/bash
# The source package is private. Only a complete release staging directory
# containing all five tested Node-API binaries is eligible for publication.
set -euo pipefail
cd "$(dirname "$0")/.."
artifacts=${1:?Provide the directory downloaded from the npm prebuilds workflow}
dest=$(mktemp -d "${TMPDIR:-/tmp}/fringebpe-npm.XXXXXXXX")
mkdir -p "$dest/js/build"
cp LICENSE release/pypi/{LICENSE-*.txt,NOTICE.txt} js/README.md bpe.c bpe.h cl100k_base.tkb o200k_base.tkb "$dest/"
cp js/{api.mjs,index.mjs,index.d.mts,wasm.mjs,wasm.d.mts,addon.c} "$dest/js/"
cp "$artifacts/wasm-and-fixtures/fringe.wasm" "$dest/js/build/"
for target in linux-arm64 linux-x64 darwin-arm64 darwin-x64 win32-x64; do
  test -s "$artifacts/$target/fringe.node"
  mkdir -p "$dest/js/prebuilds/$target"
  cp "$artifacts/$target/fringe.node" "$dest/js/prebuilds/$target/"
done
(cd "$dest" && shasum -a 256 -c -) <models.sha256
node -e 'const p=require("./js/package.json"); delete p.private; console.log(JSON.stringify(p,null,2))' > "$dest/package.json"
# Keep the CDN example in the published README tied to this release.
node -e '
const fs = require("node:fs");
const {version} = require("./js/package.json");
const file = process.argv[1];
const text = fs.readFileSync(file, "utf8");
fs.writeFileSync(file, text.replace(/fringebpe@[0-9.]+\//g, "fringebpe@" + version + "/"));
' "$dest/README.md"
(cd "$dest" && npm pack --ignore-scripts --pack-destination "$OLDPWD/js")
