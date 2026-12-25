#!/bin/bash
set -euo pipefail
gcc -std=c11 -O3 -march=native -I. -fPIC -DASCII_DISPATCH -shared $(python3-config --includes) python/pyfringe.c bpe.c -o "fringebpe$(python3-config --extension-suffix)"
python benchmarks/scale/python_api.py >/results/python.csv
