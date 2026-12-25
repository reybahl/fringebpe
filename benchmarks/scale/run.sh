#!/bin/bash
set -euo pipefail
{
    uname -srmo
    lscpu
    taskset -pc $$
    gcc --version | head -1
    python --version
    pip freeze
    sha256sum bpe.c bpe.h python/pyfringe.c references/quicktok/src/*cpp
} >/results/platform.txt
python benchmarks/scale/reference.py >/results/reference.log
bash benchmarks/scale/native.sh 2>/results/native.log
bash benchmarks/scale/python.sh 2>/results/python.log
