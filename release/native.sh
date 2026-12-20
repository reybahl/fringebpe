#!/bin/bash
set -euo pipefail
python release/workloads.py >/results/corpus.json
flags="-O3 -march=native -fPIC -I."
gcc $flags -std=c11 -c bpe.c -o /tmp/lab.o
gcc $flags -std=c11 -DASCII_DISPATCH -Dtokenize=ascii_tokenize -Dstable_cut=ascii_stable_cut -Dadvance=ascii_advance -Draw_piece=ascii_raw_piece -Dpair_ok=ascii_pair_ok -c bpe.c -o /tmp/ascii.o
g++ $flags -std=c++20 -Ireferences/quicktok/include release/native.cc /tmp/{lab,ascii}.o references/quicktok/build/libquicktok.a -pthread -o /tmp/native
/tmp/native english code agent tool_jsonl min_json base64 multilingual prose >/results/native.csv
