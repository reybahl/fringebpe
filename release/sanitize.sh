#!/bin/bash
# Linux GCC, with the official vocabularies in tiktoken's local cache.
set -euo pipefail
export TEST_CPYTHON=1 PYTHONMALLOC=malloc
export PYTHONPATH="$PWD:$PWD/release${PYTHONPATH:+:$PYTHONPATH}"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:strict_string_checks=1
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
ext=$(python3-config --extension-suffix)
asan=$(gcc -print-file-name=libasan.so)
flags=(-I. -g -O1 -march=native -std=c11 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
for variant in baseline ascii; do
  flag=""
  if [[ "$variant" = ascii ]]; then flag=-DASCII_DISPATCH; fi
  echo "$variant $(gcc -dumpfullversion) ASan+UBSan+LSan"
  gcc "${flags[@]}" $flag -no-pie -DFRINGEBPE_TEST bpe.c tests/*.c -o native-test
  ./native-test
  gcc "${flags[@]}" $flag -shared -fPIC bpe.c -o lab.so
  gcc "${flags[@]}" $flag -shared -fPIC $(python3-config --includes) bpe.c release/pyfringe.c -o "fringebpe$ext"
  CHECK_LSAN=1 LD_PRELOAD="$asan" python tests/ownership.py
  # CPython and third-party modules retain allocations at process shutdown.
  # Run leak checks above in isolation and the full reference suite under ASan/UBSan.
  for suite in 'check.py --unicode' incremental.py release/adversarial.py; do
    echo "$suite"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:strict_string_checks=1 LD_PRELOAD="$asan" python $suite
  done
done
echo 'PASS both builds'
