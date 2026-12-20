#!/bin/bash
set -euo pipefail
{
    uname -srmo
    lscpu
    taskset -pc $$
    gcc --version | head -1
    python --version
    pip freeze
    sha256sum bpe.c bpe.h release/pyfringe.c references/quicktok/src/*cpp
} >/results/platform.txt
python release/scale/reference.py >/results/reference.log
bash release/scale/native.sh 2>/results/native.log
bash release/scale/python.sh 2>/results/python.log
bash release/scale/cold.sh >/results/cold.csv
