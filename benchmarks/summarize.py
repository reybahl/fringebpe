"""Summarize a new benchmark run without modifying published raw measurements."""

import os
import sys
from pathlib import Path

import duckdb  # ty: ignore[import-not-found]

repo = Path(__file__).resolve().parent.parent
mode = sys.argv[1]
output = Path(sys.argv[2]).resolve()
if (repo / "benchmarks/results") in (output, *output.parents):
    raise ValueError("Use a scratch directory; published measurements are immutable")
scripts = {
    "scale": [repo / "benchmarks/scale/summary.sql"],
    "node": [repo / "js/bench/summary.sql", repo / "js/bench/process.sql"],
    "browser": [repo / "js/bench/summary.sql"],
}
if mode not in scripts:
    raise ValueError("Expected scale, node or browser")
os.chdir(output)
connection = duckdb.connect()
for script in scripts[mode]:
    connection.execute(script.read_text())
connection.close()
print(f"Summaries written to {output}")
