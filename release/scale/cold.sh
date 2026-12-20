#!/bin/bash
set -euo pipefail
q=references/quicktok
gcc -I. -I"$q/include" -O3 -march=native -std=c11 -DASCII_DISPATCH -c release/scale/cold.c -o /tmp/cold.o
g++ /tmp/{cold,core}.o "$q/build/libquicktok.a" -pthread -o /tmp/cold
echo 'api,model,engine,trial,load_ns,first_ns,initial_kib,first_peak_kib,large_peak_kib'
for name in cl100k_base o200k_base; do
    for i in {1..10}; do
        engines=(fringebpe quicktok)
        if (( i % 2 )); then engines=(quicktok fringebpe); fi
        for exe in "${engines[@]}"; do
            /tmp/cold "$exe" "$name" "$i"
            python release/scale/cold.py "${exe/quicktok/tiktoken}" "$name" "$i"
        done
    done
done
