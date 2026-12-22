#!/bin/bash
# Smoke test a packed artifact, not the source tree. No postinstall or network
# access is needed by FringeBPE. TypeScript itself is fetched only for checking.
set -euo pipefail
cd "$(dirname "$0")/.."
archive="$PWD/${1:?pass a relative path to the release tarball}"
fixtures="$PWD/${2:?pass a relative path to the fixtures directory}"
root=$(mktemp -d "${TMPDIR:-/tmp}/fringebpe-verify.XXXXXXXX")
for runtime in node bun; do
  project="$root/$runtime"
  mkdir -p "$project/bench"
  echo '{"name":"fringebpe-smoke","private":true,"type":"module"}' > "$project/package.json"
  sed 's|from "./index.mjs"|from "fringebpe"|' js/test.mjs > "$project/test.mjs"
  sed 's|from "../api.mjs"|from "../node_modules/fringebpe/js/api.mjs"|' js/bench/shared.mjs > "$project/bench/shared.mjs"
  (
    cd "$project"
    if [[ $runtime = node ]]; then
      npm install --offline --no-fund --no-audit --ignore-scripts "$archive"
    else
      bun add --ignore-scripts "$archive"
    fi
    "$runtime" test.mjs "$fixtures"
    cat > auto.mjs <<'JS'
import assert from "node:assert/strict";
import {getEncoding} from "fringebpe";
const enc=getEncoding("o200k_base");
assert.equal(enc.backend,process.argv[2]);
assert.deepEqual(enc.encode("abcde"),[26682,613]);
if(enc.backend==="wasm") assert.throws(()=>getEncoding("o200k_base","native"));
JS
    "$runtime" auto.mjs native
    "$runtime" -e 'require("node:assert/strict").deepEqual(require("fringebpe").getEncoding("cl100k_base").encode("abcde"),[13997,451])'
    mv node_modules/fringebpe/js/prebuilds ./prebuilds
    "$runtime" auto.mjs wasm
    mv ./prebuilds node_modules/fringebpe/js/prebuilds
  )
done
(
  cd "$root/node"
  cat > types.mts <<'TS'
import {getEncoding, type Counter, type Encoding} from "fringebpe";
import {loadEncoding} from "fringebpe/wasm";
const e: Encoding = getEncoding("o200k_base");
const c: Counter = e.createCounter();
const ids: number[] = e.encode("hello");
const tokens: Uint32Array = e.encodeUint32("hello");
const web: Promise<Encoding> = loadEncoding("cl100k_base",new URL("https://example.org/"));
const n: number = e.encodeInto("hello",new Uint32Array(5));
// @ts-expect-error unsupported name
getEncoding("bogus");
TS
  npx --yes --package typescript@5.9.3 tsc --module nodenext --target es2022 --strict --noEmit types.mts
)
if [[ -n ${CHROME:-} ]]; then
  node js/browser/check-package.mjs "$CHROME" "$root/node/node_modules/fringebpe" "$fixtures"
fi
echo "Package installation tests passed in $root"
