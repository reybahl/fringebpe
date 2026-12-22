#!/bin/bash
# Use an explicit allowlist so no private research files enter a release.
set -euo pipefail
cd "$(dirname "$0")/../.."
dest=${1:?expected an unused staging directory}
mkdir -p "$(dirname "$dest")"
mkdir "$dest" "$dest/fringebpe"
cp bpe.c bpe.h LICENSE release/pyfringe.c release/pypi/{LICENSE-*.txt,NOTICE.txt,MANIFEST.in,README.md,setup.py,pyproject.toml} "$dest/"
cp -L release/pypi/fringebpe/{__init__.py,_core.pyi,py.typed} cl100k_base.tkb o200k_base.tkb "$dest/fringebpe/"
(cd "$dest/fringebpe" && shasum -a 256 -c -) <models.sha256
