#!/bin/bash
# Unprivileged, isolated build job. Also used by manual release rehearsals.
set -euo pipefail
: "${VERSION:?expected the verified version}"
shopt -s nullglob
wheels=(dist/pypi/fringebpe-"$VERSION"-cp*.whl)
files=(dist/pypi/*)
if [[ ${#wheels[@]} -ne 24 || ${#files[@]} -ne 25 || ! -f dist/pypi/fringebpe-$VERSION.tar.gz ]]; then
  echo "Expected 24 wheels and one source distribution for $VERSION" >&2
  exit 1
fi
uvx twine check --strict dist/pypi/*
uv venv --python 3.12 .scratch/wheel-check
uv pip install --python .scratch/wheel-check/bin/python --no-index --find-links dist/pypi \
  --only-binary :all: "fringebpe==$VERSION"
.scratch/wheel-check/bin/python -I -c 'import fringebpe as f; assert f.get_encoding("o200k_base").encode_ordinary("abcde") == [26682, 613]'

mkdir -p dist/npm
js/pack.sh .scratch/prebuilds
file="dist/npm/fringebpe-$VERSION.tgz"
mv "js/fringebpe-$VERSION.tgz" "$file"
npm ci --ignore-scripts --no-audit --no-fund --prefix js/browser
CHROME="$(command -v google-chrome)" js/check-package.sh "$file" .scratch/prebuilds/wasm-and-fixtures
# Never contact the registry during this simulation, even for an already released version.
npm publish "./$file" --dry-run --offline --cache "$RUNNER_TEMP/npm-rehearsal" \
  --ignore-scripts --access public --provenance=false
(cd dist && sha256sum npm/*.tgz pypi/* > SHA256SUMS && sha256sum --check SHA256SUMS)
echo "Verified 24 Python wheels, one sdist and one npm package with five native addons and WASM." >> "$GITHUB_STEP_SUMMARY"
