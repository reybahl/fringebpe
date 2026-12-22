#!/bin/bash
set -euo pipefail
node js/bench/append.mjs "$1" >"$2/append.csv"
node js/bench/startup.mjs "$1" >"$2/startup.csv"
