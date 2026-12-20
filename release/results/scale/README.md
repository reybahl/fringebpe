# Scaling up FringeBPE

**FringeBPE won 248 of 249 SWE-smith histories on Apple M3 Pro and 249 of 249 on AMD EPYC 7763 with o200k_base.** The median per-history throughput ratios against quicktok were 1.35× and 1.44×. A win means the median of six paired native timings exceeded parity. The smallest ratios were 0.90× and 1.05×. These are per-input results on two virtual machines.

![Native throughput ratios on 249 SWE-smith histories](history-wins.svg)

The quantity measured here is the time to encode text into exact IDs. Every timed native ID sequence matched tiktoken 0.14.0. Every Python engine matched the reference in the preflight for each input. Both platforms used identical corpus hashes, compiler versions, and core source hashes. The benchmark [revision](https://github.com/reybahl/fringebpe/tree/080fc100b3689922a4b176b12a7359aabaf44797) changes no production tokenizer code from 325b547.

## Native throughput on large buffers

Each entry is the median of 30 paired ratios with [Q1, Q3]. A ratio of 1.20 means 20% higher throughput. Inputs were concatenated into one buffer per corpus and encoded in full on each call.

| Corpus | cl100k M3 Pro | cl100k EPYC | o200k M3 Pro | o200k EPYC |
|---|---:|---:|---:|---:|
| SWE-smith | 1.20 [1.19, 1.23] | 1.24 [1.22, 1.26] | 1.35 [1.30, 1.39] | 1.48 [1.45, 1.50] |
| CodeParrot | 1.24 [1.22, 1.25] | 1.24 [1.20, 1.27] | 1.40 [1.28, 1.51] | 1.51 [1.45, 1.55] |
| The Pile | 1.02 [1.00, 1.04] | 1.08 [1.05, 1.10] | 1.05 [1.03, 1.07] | 1.27 [1.22, 1.31] |
| Common Crawl | 1.50 [1.47, 1.58] | 1.59 [1.55, 1.63] | 1.61 [1.54, 1.73] | 1.59 [1.56, 1.64] |

![Comparison against quicktok across large workloads](large-inputs.svg)

Both engines use preallocated output storage, one uint32 slot per input byte, and a single thread. We alternated execution order in pairs with randomized starting order and performed two untimed warmups. The C++ adapter calls quicktok 0.4.0's existing vector overload. We checked capacity and pointer stability and compared all IDs outside the timer. M3 Pro o200k throughput on the agent corpus was 207.0 MB/s vs 153.5 MB/s. On EPYC it was 127.8 vs 87.1 MB/s. Ratios use paired calls, so dividing the separate medians can give a different figure.

We additionally timed the 249 histories separately without joining delimiters. With cl100k, FringeBPE won 246/249 on M3 Pro and 248/249 on EPYC, with median ratios of 1.13× and 1.17×. The figures count each history once. Shared prompt templates and sampling from one shard limit how far these results generalize.

### Where performance changed

In the earlier small-buffer replication, o200k on three SWE-agent examples reached 1.46× vs quicktok on the M3 Pro. On the new 25 MB input, it reached 1.35×. The Pile produced the smallest advantage, including near-parity for cl100k on ARM. The content, input size and run conditions changed together. These measurements cannot attribute the difference solely to cache size.

We repeated the [program-counter sampling method](../../README.md#diagnosis-and-the-one-optimization) on the large ARM inputs. The o200k trie accounted for about 50% of samples on The Pile and 29% on agent data. The scanner accounted for 33% and 53% respectively. A separate exploratory ARM build tried a per-call 64 KiB cache for 3–8 byte pieces with exact keys. It lost on all eight workload/model medians over ten pairs and was discarded. No cache variant is included in the headline timings.

## CPython comparisons

The inputs here are the same four corpora divided into 32 consecutive, nonoverlapping windows each, split by character offset. All windows are included. Each library receives the same Python str and produces a fresh list of integers. Each preflight is followed by one timed call per large window including disposal. Cyclic GC is disabled. All four engines rotate in balanced order. These ratios describe a distribution across windows, separate from the native whole-buffer trials.

| Median ratio vs tiktoken | cl100k M3 Pro | cl100k EPYC | o200k M3 Pro | o200k EPYC |
|---|---:|---:|---:|---:|
| SWE-smith | 8.65× | 8.46× | 5.31× | 5.21× |
| CodeParrot | 7.49× | 7.32× | 4.61× | 4.51× |
| The Pile | 5.82× | 5.67× | 3.67× | 3.42× |
| Common Crawl | 4.86× | 4.70× | 3.48× | 3.13× |

On SWE-smith with o200k, the measured Python advantage over rs-bpe 0.1.0 was 3.74× on ARM and 3.47× on x86. Against TokenDagger 0.1.1 it was 9.01× and 8.88×. See the throughput CSVs below for every comparator.

### Small requests

Python o200k encoding times, microseconds, median / p95 of the per-input averages. Each size uses one random snippet per history, 249 snippets in total. Repetitions per snippet are max(1, floor(8192 / target bytes)). UTF-8 fragments at the edges are dropped. All results are warm and exclude model setup. These percentiles describe variation across snippets, not a service's tail latency.

| Target size | FringeBPE ARM | tiktoken ARM | FringeBPE x86 | tiktoken x86 |
|---|---:|---:|---:|---:|
| 16 B | 0.13 / 0.18 | 0.83 / 1.38 | 0.26 / 0.39 | 1.48 / 2.43 |
| 64 B | 0.36 / 0.50 | 2.42 / 3.87 | 0.70 / 1.06 | 4.28 / 6.93 |
| 256 B | 1.37 / 1.78 | 9.81 / 13.41 | 2.53 / 3.38 | 16.13 / 21.60 |
| 1 KiB | 5.76 / 7.24 | 40.02 / 54.67 | 10.57 / 13.08 | 63.43 / 83.02 |
| 4 KiB | 26.17 / 34.42 | 164.69 / 208.92 | 46.90 / 56.95 | 263.57 / 342.57 |
| 16 KiB | 109.75 / 129.53 | 685.67 / 828.26 | 206.24 / 241.15 | 1086.68 / 1375.19 |

### Fresh processes and peak RSS

Medians across ten fresh processes per engine and model, alternating order. Startup covers construction plus a first call on the previous 132,009-byte SWE-agent fixture. Python imports, process launch and input preparation are excluded from timing. Python reads and hashes the full TKB2 image, while the native C path maps a trusted precompiled file. The tiktoken vocabulary files are locally cached. OS page caches were uncontrolled. This measures fresh **process** behavior, not cold disk latency.

| o200k interface | Load + first call ARM / x86, ms | Peak after first call ARM / x86, MiB | Peak after 25 MB ARM / x86, MiB |
|---|---:|---:|---:|
| Native count · FringeBPE | 1.04 / 1.94 | 14.0 / 14.6 | 38.4 / 39.0 |
| Native count · quicktok | 178.10 / 346.65 | 70.1 / 70.0 | 100.3 / 103.7 |
| Python list · FringeBPE | 10.63 / 23.24 | 29.8 / 30.8 | 313.4 / 313.6 |
| Python list · tiktoken | 127.49 / 303.84 | 95.3 / 96.7 | 388.4 / 387.6 |

Peak RSS is the total process high-water mark and includes input storage, touched mapped pages and Python output objects where applicable. Python loads the complete 25 MB agent corpus into a single string for this test. Count and list outputs have different memory requirements. Only counts were checked during startup measurements.

## Provenance and replay

- ARM used an Apple M3 Pro with Docker Desktop, pinned to guest CPU 3. x86 used a [GitHub-hosted run](https://github.com/reybahl/fringebpe/actions/runs/50688060731) reporting an AMD EPYC 7763 with AVX2, pinned to guest CPU 0. Both used Linux VMs, GCC/G++ 12.2 with -O3 -march=native and Python 3.12.16. No physical core isolation, bare-metal replication or frequency control is implied.
- The first complete documents reaching 25 million bytes came from monology/pile-uncopyrighted (4,617 documents), CodeParrot clean validation (2,505 Python files) and Common Crawl CC-MAIN-2024-10 (3,194 conversions, 3,158 distinct payloads). We followed [quicktok's source selection](https://github.com/dmatth1/quicktok/blob/a4ce3870278313f87f92bc82ef03ad61219e0e60/bench/fetch_corpus.py) and retained the original ordering and duplicates. Upstream's published corpora have no matching hashes to verify identity.
- [SWE-smith](https://huggingface.co/datasets/SWE-bench/SWE-smith-trajectories) ticks shard 0 supplies raw serialized messages. Fixed-seed shuffle, one history per task ID, round-robin across repository prefixes, exact message deduplication, 249 distinct histories across 120 repository prefixes. The [manifest](../../scale/manifest.json) records actual sizes and digests. No third-party corpus payloads are committed.
- To reproduce from the project root, use `CPU=0 release/scale/measure.sh` with uv, Docker, Git, curl and Python 3.12. Choose an available Linux CPU. The [manual workflow](../../../.github/workflows/scale.yml) uses the same procedure. ARM ran the stages separately on the existing equivalent image with the same source and input hashes. For the summary tables, run `duckdb < ../../../release/scale/summary.sql` from `.scratch/scale/results`, or pass the contents of [summary.sql](../../scale/summary.sql) to DuckDB's Python API. The statistics use linearly interpolated quartiles.
- Device-specific files contain raw trials, reference counts, mismatch logs, platform information and summaries. All 30 large rounds, 249 six-round session pairs, 32 Python windows and six request sizes per model are included. Within-machine timing variation is not a confidence interval over new machines or new datasets.

| Records | ARM | x86 |
|---|---|---|
| Native IDs and per-history trials | [raw](arm64/native.csv) · [histories](arm64/histories.csv) | [raw](x86_64/native.csv) · [histories](x86_64/histories.csv) |
| Python list trials | [raw](arm64/python.csv) · [latency](arm64/latency.csv) | [raw](x86_64/python.csv) · [latency](x86_64/latency.csv) |
| Both throughput comparisons | [table](arm64/throughput.csv) | [table](x86_64/throughput.csv) |
| Process memory and startup | [raw](arm64/cold.csv) · [summary](arm64/startup.csv) | [raw](x86_64/cold.csv) · [summary](x86_64/startup.csv) |
| Environment | [ARM](arm64/platform.txt) | [x86](x86_64/platform.txt) |
