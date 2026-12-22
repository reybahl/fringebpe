# FringeBPE in Node.js and Chrome

On the o200k SWE-smith corpus, the native Node-API binding achieved **3.45×** the throughput of gpt-tokenizer on ARM and **3.34×** on x86. The same C core compiled to WASM achieved **3.28×** and **3.24×** inside Node and **3.07×** in headless Chrome. All five implementations returned the same ordinary IDs for the agent data. These ratios concern encoding into JavaScript arrays, with no model inference or network requests in the timer.

![Agent corpus throughput by runtime](javascript-speed.svg)

## Large inputs

Each cell below is the median of 32 within-window throughput ratios relative to **gpt-tokenizer 4.1.2**, the fastest competing npm implementation on the agent corpus. Each 25 MB corpus was covered once in consecutive, disjoint windows split at Unicode character offsets. Windows are different inputs, not 32 repeats of an entire file.

| Model and corpus | Node native ARM | Node WASM ARM | Node native x86 | Node WASM x86 | Chrome WASM ARM |
|---|---:|---:|---:|---:|---:|
| o200k · SWE-smith | 3.45× | 3.28× | 3.34× | 3.24× | 3.07× |
| o200k · CodeParrot | 5.45× | 5.49× | 5.41× | 4.54× | 7.03× |
| o200k · The Pile | 5.71× | 5.95× | 5.35× | 4.73× | 6.31× |
| o200k · Common Crawl | 10.89× | 9.92× | 8.55× | 7.45× | 11.53× |
| cl100k · SWE-smith | 3.44× | 3.45× | 3.49× | 3.33× | 2.87× |
| cl100k · CodeParrot | 6.16× | 5.82× | 5.42× | 5.12× | 6.88× |
| cl100k · The Pile | 5.18× | 4.85× | 5.11× | 4.78× | 5.85× |
| cl100k · Common Crawl | 10.64× | 10.77× | 10.48× | 9.92× | 12.36× |

The middle 50% for native Node on o200k agents was 3.04–4.10× on ARM and 2.61–4.18× on x86. Common Crawl was much less uniform, with the ARM native middle half spanning 2.75–14.83×. Its high median is a poor estimate for unrelated workloads. Source content and input selection are described in the [earlier study](../scale/README.md#provenance-and-replay).

### Separate agent histories

We also timed all 249 histories separately. Each history was measured once per implementation and output type. Median ratios against gpt-tokenizer on o200k were 3.14× native ARM (249 faster), 2.83× native x86 (248 faster), and 2.93× browser WASM (248 faster). These are individual timings and are noisier than the repeated native C comparison. A second pass through previously seen text can benefit existing merge caches.

### What does a different API cost?

Median MB/s on the o200k SWE-smith windows.

| Output | Node native ARM | Node WASM ARM | Node native x86 | Node WASM x86 | Chrome WASM |
|---|---:|---:|---:|---:|---:|
| New number array | 120.1 | 115.3 | 98.3 | 88.3 | 135.0 |
| New Uint32Array | 138.6 | 133.2 | 115.6 | 104.4 | 145.3 |
| Caller-supplied Uint32Array | 137.0 | 136.6 | 119.7 | 108.6 | 153.3 |
| Count only | 140.1 | 138.1 | 120.0 | 107.8 | 146.6 |

For count only, gpt-tokenizer's dedicated countTokens reached 42.1, 38.1 and 56.7 MB/s on Node ARM, Node x86 and Chrome respectively. Native vs countTokens was 3.32× and 3.19×, Chrome WASM 2.66×. No encoding-and-length fallback is passed off as a dedicated count API.

**Package names matter.** The native Node result against the npm package tiktoken 1.0.22 was 29.58× on ARM and 20.23× on x86 for the ordinary array comparison. That package uses WASM and is different from the official Python tiktoken 0.14.0 used as the correctness oracle. Comparing newly owned Uint32Arrays instead gave 33.44× and 24.28×. Use the gpt-tokenizer comparison as the more conservative headline.

## When the native binding loses

![Latency crossover by snippet length](javascript-crossover.svg)

At 16 bytes on o200k, the x86 median call times were 0.496 μs native, 0.223 μs WASM and 0.275 μs gpt-tokenizer. Native won only 5/249 pairs against gpt-tokenizer. By 1 KiB it won 241/249. On ARM, WASM was also ahead of native at 16 bytes. Crossing the binding boundary and preparing a JS array can matter more than the tokenizer kernel on tiny inputs. This experiment does not isolate those costs.

## Appending to a growing prompt

![Append-only token counting](javascript-append.svg)

Each trace starts at 100,000 tokens of SWE-smith messages. For each target size we made 32 successive updates, checked every total against the official encoder, alternated the order of full recount vs incremental count, and shuffled the three engines. All o200k 200-token and 500-token updates hit their targets exactly. A few other deltas differ by one because a decoded prefix can end inside a character or be retokenized differently. Actual deltas are logged. No initial prefix indexing or prompt assembly is timed.

| o200k target | Native ARM μs | WASM ARM μs | gpt-tokenizer ARM μs | Native x86 μs | WASM x86 μs | gpt-tokenizer x86 μs |
|---|---:|---:|---:|---:|---:|---:|
| 50 | 21.0 | 20.2 | 155.9 | 22.1 | 27.1 | 223.4 |
| 200 | 33.7 | 28.4 | 165.3 | 48.4 | 31.0 | 223.3 |
| 500 | 42.8 | 51.9 | 224.5 | 30.4 | 36.2 | 266.8 |

For the 200-token trace the native median paired ratio was 6.97× / 7.83× vs gpt-tokenizer’s own incremental API, and 86.55× / 62.16× vs recounting with native FringeBPE. The latter is a within-library comparison. Non-monotone timings reflect changing replay lengths, JS allocation, warmup and scheduling. One trace per target size is illustrative. FringeBPE handles append-only updates, whereas gpt-tokenizer also supports arbitrary edits. With no safe boundary, an append may revisit the entire prompt.

## Startup and memory

Seven new Node processes per engine/model. Figures are medians of import plus encoder initialization and a first ordinary array encode of the first SWE-smith history. Process launch and reading the prompt are outside the timer. Peak RSS includes Node, model data and returned arrays. OS disk caches were uncontrolled. Browser fetch, decompression and cold page load were not measured.

| o200k engine | ARM ms | ARM peak MiB | x86 ms | x86 peak MiB |
|---|---:|---:|---:|---:|
| FringeBPE native | 14.7 | 61.6 | 20.5 | 71.0 |
| FringeBPE WASM | 20.8 | 78.3 | 37.9 | 86.5 |
| gpt-tokenizer | 88.0 | 112.9 | 122.7 | 121.1 |
| tiktoken (npm) | 260.6 | 157.4 | 353.4 | 148.8 |
| js-tiktoken | 385.5 | 208.5 | 534.8 | 213.6 |

The standalone WASM code is 8,932 bytes and has zero imports. A browser must also load a model image (6.91 MB cl100k or 15.33 MB o200k, uncompressed) and the small JS wrapper. The portable npm preview bundles both models, about 7.7 MB compressed. Both backends keep high-water scratch space, so measure memory on your actual maximum request size.

## How to audit the comparison

- Node 22.23.4, Linux arm64 VM on Apple M3 Pro and [hosted Linux x86-64 VM](https://github.com/reybahl/fringebpe/actions/runs/50971490710) reporting AMD EPYC 9V45, one pinned guest vCPU each. Headless Chrome 159 on macOS Apple Silicon was unpinned. The same WASM binary ran in all environments. Do not interpret Chrome vs Node throughput as isolated browser overhead. The ARM Node throughput scripts ran before a formatting pass, which explains source hash differences in the platform files.
- Each engine was warmed with a short mixed string. Input decoding from fixtures is outside timing. Conversion of the JavaScript string into UTF-8, the native or WASM call and creating the requested output are timed. A shared JS loop converts the typed results of FringeBPE and npm tiktoken into ordinary arrays in array mode. gpt-tokenizer and js-tiktoken already return arrays. Typed mode compares owned Uint32Arrays. The native buffer path writes directly to the caller. The WASM buffer path copies from linear memory. We left each library's normal caches enabled.
- The harness shuffles API order, then rotates library order within blocks. Different modes can benefit from seeing the same text. The 249 snippets per target size use one offset per history. UTF-8 fragments at the ends are discarded. Each input is repeated max(1, floor(2048 / bytes)) times per timed batch. The latency percentiles describe input-level averages, not end-to-end service tail latency. The last returned value per batch is checked after timing. GC and JIT activity during a timed call count toward its cost.
- Python tiktoken 0.14.0 provides ordinary IDs. FringeBPE passed every timed check, plus 5,558 deterministic differential inputs per encoding per backend. We also tested special masks, denied input, output ownership, embedded NULs, and surrogate pairs split across appends. js-tiktoken 1.0.21 failed 21 of 256 large array windows on each host (4 CodeParrot, 10 Pile, 7 Crawl across the two encodings). The same windows failed on each host. The summaries suppress comparisons on any affected corpus/model instead of scoring the surviving subset. No other engine mismatched in this timing suite. Finite tests do not guarantee universal equality.
- A Linux Node-API prototype called a same-named glibc function during an append test. We isolated the native symbols and verified the corrected build under ASan and UBSan. The earlier failed smoke test produced no performance numbers.

### Raw data

| Test | ARM Node | x86 Node | Chrome |
|---|---|---|---|
| All calls | [trials](arm64/throughput.csv) | [trials](x86_64/throughput.csv) | [trials](chrome/throughput.csv) |
| Median and p95 | [rates](arm64/rates.csv) | [rates](x86_64/rates.csv) | [rates](chrome/rates.csv) |
| Paired ratios and quartiles | [ratios](arm64/ratios.csv) | [ratios](x86_64/ratios.csv) | [ratios](chrome/ratios.csv) |
| Updates | [raw](arm64/append.csv) · [summary](arm64/increments.csv) | [raw](x86_64/append.csv) · [summary](x86_64/increments.csv) | — |
| Startup | [raw](arm64/startup.csv) · [summary](arm64/memory.csv) | [raw](x86_64/startup.csv) · [summary](x86_64/memory.csv) | — |
| Environment | [platform](arm64/platform.txt) | [platform](x86_64/platform.txt) | [platform](chrome/platform.txt) |

### Reproduce

From a checkout with Python 3.12, uv, Bash, Node 22 with headers, npm, GCC and curl, run the following on Linux. This fetches pinned data and creates about 540 MB of local fixtures plus the raw corpus. The [manual workflow](../../../.github/workflows/javascript.yml) runs the same protocol. The Node scripts never upload text.

~~~sh
bash js/bench/run.sh
cd .scratch/js/results
duckdb < ../../../js/bench/summary.sql
duckdb < ../../../js/bench/process.sql
~~~

For Chrome use the same fixtures after the Node run. Set CHROME to a Chrome executable. The runner serves assets over loopback on a random port. Browser startup and fixture requests are excluded.

~~~sh
npm ci --prefix js/browser --ignore-scripts
node js/browser/run.mjs "$CHROME" .scratch/js/fixtures .scratch/js/chrome
cd .scratch/js/chrome
duckdb < ../../../js/bench/summary.sql
~~~

The [API preview](../../../js/README.md) includes a standalone package build. No npm publication is required to try it.
