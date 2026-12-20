#!/bin/bash
set -euo pipefail
{
uname -srmo
gcc --version |head -1
g++ --version |head -1
taskset -pc $$
python --version
pip freeze
sha256sum bpe.c bpe.h release/pyfringe.c release/native.cc release/python_lists.py references/quicktok/src/*.cpp
} >/results/build.txt
bash release/native.sh
gcc -std=c11 -O3 -march=native -I. -fPIC -DASCII_DISPATCH -shared $(python3-config --includes) release/pyfringe.c bpe.c -o "fringebpe$(python3-config --extension-suffix)"
python release/python_lists.py >/results/python.csv
