#!/bin/bash
set -euo pipefail
python release/workloads.py >/dev/null
gcc -std=c11 -O3 -march=native -fPIC -g -I. -c release/sample.c -o /tmp/sample.o
q=references/quicktok
g++ -O3 -std=c++20 -march=native -g -fPIC -no-pie -I. -I$q/include -I$q/src /tmp/sample.o release/sample_qt.cc $q/src/quicktok.cpp $q/src/trie2_mb.cpp -pthread -o /tmp/sample
python release/profile_pc.py quicktok >/results/profile-quicktok.csv
