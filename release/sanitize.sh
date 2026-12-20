#!/bin/bash
set -euo pipefail
export TEST_CPYTHON=1 PYTHONMALLOC=malloc
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:strict_string_checks=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
ext=$(python3-config --extension-suffix)
flags="-I. -g -O1 -march=native -std=c11 -fPIC -shared -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
for variant in baseline ascii; do
  flag=""
  if [[ "$variant" = ascii ]];then flag=-DASCII_DISPATCH;fi
  echo "$variant $(gcc -dumpfullversion) ASan+UBSan"
  gcc $flags $flag bpe.c -o lab.so
  gcc $flags $flag $(python3-config --includes) bpe.c release/pyfringe.c -o "fringebpe$ext"
  for suite in 'check.py --unicode' incremental.py release/adversarial.py; do
    echo "$suite"
    LD_PRELOAD="$(gcc -print-file-name=libasan.so)" python $suite
  done
done
echo 'PASS both builds'
