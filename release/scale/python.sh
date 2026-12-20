#!/bin/bash
set -euo pipefail
gcc -std=c11 -O3 -march=native -I. -fPIC -DASCII_DISPATCH -shared $(python3-config --includes) release/pyfringe.c bpe.c -o "fringebpe$(python3-config --extension-suffix)"
python release/scale/python_api.py >/results/python.csv
