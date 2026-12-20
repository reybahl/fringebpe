# Exact BPE release candidate

[Complete median and quartile tables](TABLES.md) · [Prior-art audit](NOVELTY.md) · [Algorithm and representation](../RESEARCH.md) · [Sanitizer run](results/final-sanitizers.log)

**Headline.** Across two pinned runs on the same Apple M3 Pro, the specialized scanner brought o200k source to 1.39–1.47× and SWE-agent histories to 1.39–1.46× quicktok's native throughput. On cl100k source, the first run was a tie. Treat the two sets as repeated measurements on this system. Generalizing these numbers to other processors or unrelated workloads would require independent replication.

![Five-token conflict rectangle for a self-merge](rectangle.svg)

## The matched tests

We ran Linux arm64 under Docker Desktop, GCC and G++ 12.2, CPython 3.12.16, tiktoken 0.14.0, rs-bpe 0.1.0, TokenDagger 0.1.1 from source and quicktok 0.4.0. The Docker cpuset and the Linux affinity mask both select **vCPU 3**. macOS decides where the hypervisor thread runs. There is no guarantee of one physical performance core or fixed frequency.

The common corpus includes 100,405 bytes of Python/Rust, three public SWE-agent histories with 62 role/content records, constructed tool JSONL and minified JSON, seeded base64, a repeated mixed-script fixture and a repeated technical README. A second run added 150,503 bytes of unrepeated English prose from [Lewis Carroll, Alice’s Adventures in Wonderland](https://www.gutenberg.org/ebooks/11), Chapter I through THE END, LF-normalized. See [hashes and byte lengths](results/replication/corpus.json). All payloads were kept warm. No initialization, file I/O, model verification, UTF-8 generation of native inputs or reference checking was timed.

**Native.** [native.cc](native.cc) calls three C-linkage entry points in the same executable. quicktok's published allocating C ABI copies the result. The adapter instead calls its unmodified public C++ vector overload with a preallocated vector cleared between calls. All three engines get the same input bytes and their own pre-touched n-slot uint32 output. Pointers and capacities are checked outside timing. No returned array is copied. Internal scratch strategies and vector push overhead remain part of the engines. Each result is compared byte-for-byte with official uint32 IDs before timing and after each batch. Each engine is timed in 30 rounds, using all six order permutations in each of five randomized blocks.

**CPython.** [pyfringe.c](pyfringe.c) releases the GIL while reading immutable UTF-8 and model storage. It materializes every ID with PyLong_FromUnsignedLong and returns a new PyList. All engines in [python_lists.py](python_lists.py) receive the same warmed Python str. All return exact list objects with exact int elements and equal IDs. The timed loop includes creation and disposal. tiktoken and TokenDagger use encode_ordinary, rs-bpe uses encode, and the new extension uses encode_ordinary. Cyclic GC is disabled during the 32 rounds, with normal reference counting. Eight shuffled Latin squares balance order.

**Statistics.** Both suites calibrate repetitions per engine for roughly 10 ms of work per batch, minimum one call, and do one warmup immediately before each batch. Reported decimal MB/s uses wall time and UTF-8 byte length. Q1 and Q3 use inclusive interpolation. IQR is Q3 minus Q1. Speedups are medians of within-round ratios. No trials were discarded from either reported run. Quartiles measure timing variability on a fixed input and do not describe variation across documents.

### Native throughput ratios against quicktok

Cells show median [Q1, Q3]. Run 1 used the original seven workloads. Run 2 included independent prose and reran all seven. All numbers are for encoding IDs. The older count-only numbers in the prototype report have different API and scheduling conditions.

| Workload | cl100k run 1 | cl100k run 2 | o200k run 1 | o200k run 2 |
|---|---:|---:|---:|---:|
| Technical README | 1.035 [1.029, 1.046] | 1.047 [1.040, 1.070] | 1.335 [1.324, 1.351] | 1.428 [1.412, 1.452] |
| Source | 1.002 [0.986, 1.013] | 1.046 [1.030, 1.063] | 1.385 [1.356, 1.403] | 1.473 [1.445, 1.501] |
| Agent | 1.077 [1.058, 1.089] | 1.128 [1.121, 1.130] | 1.392 [1.388, 1.399] | 1.456 [1.450, 1.462] |
| Carroll prose | — | 1.110 [1.065, 1.149] | — | 1.426 [1.342, 1.479] |

### Python lists on SWE-agent histories

Median decimal MB/s [Q1, Q3] from the second run.

| Model | fringebpe | tiktoken | TokenDagger | rs-bpe |
|---|---:|---:|---:|---:|
| cl100k | 191.9 [190.9, 195.3] | 19.3 [19.1, 19.4] | 15.9 [15.9, 15.9] | 41.4 [40.7, 41.6] |
| o200k | 175.0 [169.4, 180.8] | 28.8 [27.1, 29.3] | 15.0 [14.2, 15.4] | 37.8 [36.9, 38.7] |

[Run 1 native](results/native.csv) · [Python](results/python.csv) · [Summary](results/summary.csv) · [Paired ratios](results/paired.csv)

[Run 2 native](results/replication/native.csv) · [Python](results/replication/python.csv) · [Summary](results/replication/summary.csv) · [Paired ratios](results/replication/paired.csv)

## Diagnosis and the one optimization

Each profile samples at least 6,500 interrupted program counters per input with a 137 µs interval, in a separate optimized debug-symbol build. Linux addr2line maps samples through inlined frames. Source-line attribution is approximate, especially around stores, branches and dependent loads. “Emission” includes recognized output tests and writes. “Other” includes loop control, DP, unassigned inlines and library code. quicktok uses its pair memo in the compatibility column. The table below shows percentages for the original C kernel.

| Model and input | Scanner | Trie | Compatibility | Emission | Other |
|---|---:|---:|---:|---:|---:|
| cl README | 47.3 | 32.4 | 5.3 | 2.8 | 12.3 |
| cl source | 56.7 | 28.5 | 3.3 | 1.7 | 9.8 |
| cl agent | 52.5 | 30.3 | 3.8 | 2.7 | 10.8 |
| o README | 53.2 | 29.0 | 4.6 | 1.9 | 11.3 |
| o source | 60.7 | 25.7 | 3.5 | 1.7 | 8.5 |
| o agent | 58.9 | 26.9 | 3.5 | 1.9 | 9.0 |

[Baseline profile](results/profile-baseline.csv) · [Specialized scanner](results/profile-ascii.csv) · [quicktok](results/profile-quicktok.csv)

**Why the small gap.** Both engines handle a single-token piece without a pair check. The scanner and trie together account for about 80–86% of baseline samples here. Even deleting 5% of total time entirely gives only about 1.05×. On cl source quicktok spent 41.9% of samples scanning, 35.0% in trie work and 2.5% on validity. Its existing ASCII scanner and two-byte trie set a high baseline. On o agent, the corresponding shares were 53.3%, 25.1% and 3.3%. Shares alone do not measure absolute time or hardware stalls.

**One change.** Compile with -DASCII_DISPATCH. At an ASCII start the scanner handles digit triples, contractions, prefix words and punctuation directly. For o200k ASCII, upper and lower are disjoint. A nonempty uppercase run followed by zero or more lowercase letters has the same endpoint as trying both alternatives in priority order. The code collapses the trials into one pass. When Unicode can change the result, it retries the original Unicode scanner from the unchanged piece start. Whitespace still uses the original rules. The trie, pair table and emission are identical. Both versions are linked into the benchmark. The Python target enables the change, and the original C build remains available for comparisons.

In run 2 this improved o200k source by **23.5%**, agent histories by **24.9%**, and the technical README by **14.1%** relative to the original C path. cl100k gains were **7.8%, 7.3% and 6.2%** respectively. On o agent the scanner share fell from 58.9% to 47.4%. The mixed-script fixture regressed by **4.8% cl / 2.6% o** as the extra dispatch frequently falls back. No second optimization was added.

**Variance.** Fixed buffers remove repeated output allocation from the native comparison. Single-vCPU affinity, balanced orders and longer trials reduce scheduling and order noise. For the README, source and agent workloads, 32 of 540 native batches in run 1 and 37 of 540 in run 2 recorded an involuntary context switch. The 95th percentile of (wall − thread CPU)/wall was just 0.061% and 0.035%. Small negative values reflect the clocks being sampled at slightly different instants. Guest descheduling alone cannot explain the between-run swings. Host scheduling, cache residency and frequency remain plausible, unmeasured factors. In particular, the old macOS measurements lack the counters needed to identify a single historical cause. The cl source implementation won only 15/30 pairs in run 1 and 26/30 in run 2. A universal lead would overstate the evidence. There were no hardware PMU measurements.

## Correctness and reproducibility

[Final Linux ASan + UBSan log](results/final-sanitizers.log) · [macOS optimized checks](results/macos-check.log)

Per Linux build, 414,350 raw-piece cases and 202,948 whole inputs passed, including every Unicode scalar in four batched contexts, plus 30,000 append updates. [The extra corpus](adversarial.py) passed 26,967 valid UTF-8 inputs, 6,000 binary pieces, 64 concurrent calls across the two models and rejection checks for bad images and arguments. It covers mutations at run thresholds, partial special tokens, merged punctuation, script boundaries and embedded NULs. The original and ASCII builds both passed. The C core and CPython extension were compiled with both sanitizers. Upstream wheels and the interpreter were ordinary binaries. LeakSanitizer was disabled for the Python process. The timing lines in the sanitizer log are diagnostic only. Finite differential tests do not establish universal equivalence.

### Local binding

From the bpe-lab root, use Python 3.10 or later with development headers. The current machine already has a working extension in the local environment.

~~~sh
make python PY=python3 CC=cc ARCH=-march=native
~~~

On Apple Silicon use ARCH=-mcpu=native. The core requires no third-party library. The binding accepts immutable bytes of either supplied model, checks its SHA-256 once, and holds a strong reference. The full image load and check are excluded from benchmarks. This API does not make the original microsecond mmap claim for Python startup.

~~~python
from pathlib import Path
from fringebpe import Encoder

enc = Encoder(Path("o200k_base.tkb").read_bytes())
ids = enc.encode_ordinary("abcde")
assert type(ids) is list and all(type(x) is int for x in ids)
assert enc.count_ordinary("abcde") == len(ids)
assert enc.encode_masks("<|endoftext|>", 1, 0) == [199999]
~~~

The masks are defined in [bpe.h](../bpe.h). This is an ordinary-encoding and registered-special API for valid Unicode strings. No generic tiktoken wrapper or arbitrary dictionaries are implied.

### Linux reproduction

Run from the bpe-lab root with Git, curl, Docker, Python 3 and a working CA trust store. Set CPU to one available Linux CPU ID. Docker Desktop must expose at least four vCPUs for the default of 3. A bare-metal Linux Docker host with a reserved core is preferable for a paper.

~~~sh
CPU=3 release/reproduce.sh
~~~

The script checks out pinned repositories when missing, verifies model and corpus hashes, builds [the image](Dockerfile), tests with [both sanitizers](sanitize.sh), runs the comparisons and profiles each engine. It writes into release/results/replay by default. The two recorded runs are preserved. The second run is the current eight-corpus protocol. Rebuilding uses the pinned Python image digest and compiler distribution. Dependency packages from apt and transitive pip dependencies can change. See [build metadata](results/replication/build.txt). For a sanitizer-only replay after the image is built, run the following command.

~~~sh
CPU=3 release/container.sh bash release/sanitize.sh
~~~

For attribution, see [the prior-art audit](NOVELTY.md). The two most important precedents are Vieira et al.'s canonical-bigram conflict test and Jiang and Gong's ordered DFS intervals. The geometric index remains a candidate engineering contribution.

### Current memory checks

The archived logs above describe the measured release candidate. The current [sanitizer script](sanitize.sh) additionally runs [standalone C tests](../tests/native.c) with exact-size buffers and LeakSanitizer on exit. The [CPython ownership test](../tests/ownership.py) checks model and input reference counts, measures retained allocations after warmup, and invokes LeakSanitizer after model disposal and garbage collection while the interpreter is live. This isolates the extension from allocations retained during Python shutdown. The historical throughput measurements have not been regenerated for the maintenance changes.
