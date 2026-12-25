#!/bin/bash
# Check the core's exact-size buffers and both scanner paths. No corpora required.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ $(uname) != Linux ]]; then
  echo 'Run memory sanitizers on Linux/CI. Current Apple ASan runtimes can deadlock before main().' >&2
  exit 2
fi
compiler=${CC:-cc}
folder=.scratch/sanitizers
mkdir -p "$folder"
flags=(-std=c11 -O1 -g -I. -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
flags+=(-no-pie)
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}"
for scanner in baseline ascii; do
  compile_flags=("${flags[@]}")
  if [[ $scanner == ascii ]]; then compile_flags+=(-DASCII_DISPATCH); fi
  "$compiler" "${compile_flags[@]}" -DFRINGEBPE_TEST -DFRINGEBPE_SANITIZER bpe.c tests/*.c -o "$folder/$scanner"
  "$folder/$scanner"
done
echo 'Core bounds, merge, scanner and streaming checks passed under ASan/UBSan.'
