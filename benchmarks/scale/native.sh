#!/bin/bash
set -euo pipefail
gcc -I. -O3 -march=native -fPIC -std=c11 -DASCII_DISPATCH -c bpe.c -o /tmp/core.o
g++ -I. -O3 -march=native -fPIC -std=c++20 -Ireferences/quicktok/include benchmarks/scale/native.cc /tmp/core.o references/quicktok/build/libquicktok.a -pthread -o /tmp/scale
/tmp/scale >/results/native.csv
