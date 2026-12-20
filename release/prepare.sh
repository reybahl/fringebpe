#!/bin/sh
# Fetch benchmark inputs only. Do not replace existing checkouts.
set -eu
cd "$(dirname "$0")/.."
mkdir -p references
fetch_repo(){
    repo=$1
    rev=$2
    path=references/${repo##*/}
    if [ ! -d "$path/.git" ]; then
        if [ -e "$path" ]; then echo "Expected a clean checkout at $path" >&2; exit 1; fi
        git init -q "$path"
        git -C "$path" remote add origin "https://github.com/$repo.git"
        git -C "$path" fetch --depth 1 origin "$rev"
        git -C "$path" checkout -q --detach FETCH_HEAD
    fi
    test "$(git -C "$path" rev-parse HEAD)" = "$rev"
    git -C "$path" diff --quiet HEAD --
}
fetch_repo openai/tiktoken 79dc2c0533685b893616c78160b5d9e40876e724
fetch_repo dmatth1/quicktok a4ce3870278313f87f92bc82ef03ad61219e0e60
fetch_repo M4THYOU/TokenDagger 1eed815d1ef3a23a73b0d6554f99fc0be6ff4164
for f in cl100k_base.tiktoken o200k_base.tiktoken;do
    if [ ! -e "references/$f" ];then
        curl -fsSL "https://openaipublic.blob.core.windows.net/encodings/$f" -o "references/$f"
    fi
done
python3 traces.py
python3 - <<'PY'
from pathlib import Path
from hashlib import sha256
for line in (Path("models.sha256").read_text()+Path("release/inputs.sha256").read_text()).splitlines():
    digest,path=line.split()
    if sha256(Path(path).read_bytes()).hexdigest()!=digest:
        raise SystemExit("Hash mismatch in "+path)
print("Pinned benchmark inputs verified.")
PY
