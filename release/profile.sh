#!/bin/bash
set -euo pipefail
python release/workloads.py >/results/corpus.json
for v in baseline ascii; do
    flag=""
    if [[ "$v" == ascii ]];then flag=-DASCII_DISPATCH;fi
    gcc -std=c11 -O3 -march=native -fPIC -g -no-pie -I. $flag bpe.c release/sample.c -o /tmp/sample
    python release/profile_pc.py >"/results/profile-$v.csv"
done
