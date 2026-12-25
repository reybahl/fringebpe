# Benchmarks

These are end-to-end encoding comparisons, not model inference or a ranking of runtimes. The figures use o200k_base on the M3 Pro; the raw results include both vocabularies and the x86 replications.

## Against the alternatives

![Median tokenization throughput](throughput.svg)

Python: **5.31× vs tiktoken**. Native Node: **29.6× vs npm tiktoken (WASM)** and **3.45× vs gpt-tokenizer**. Browser WASM: **3.07× vs gpt-tokenizer**. Speedups are medians of matched-input ratios; they are not derived by dividing the separate throughput medians plotted above.

## Different text

![Python throughput across four text types](across-text.svg)

Median paired speedup against each runtime’s main alternative:

| Text | Python / tiktoken | Node native / gpt-tokenizer | Browser / gpt-tokenizer | C / quicktok |
|---|---:|---:|---:|---:|
| Conversations | 5.31× | 3.45× | 3.07× | 1.35× |
| Python code | 4.61× | 5.45× | 7.03× | 1.40× |
| General text | 3.67× | 5.71× | 6.31× | 1.05× |
| Web text | 3.48× | 10.89× | 11.53× | 1.61× |

## Growing prompts

![Incremental counting latency](javascript/javascript-append.svg)

Both APIs reuse history. Native Node’s median paired advantage for the +200-token trace was **6.97× vs gpt-tokenizer’s incremental counter**; **86.55× vs FringeBPE’s own full recount** is a separate within-library comparison. Ratios of the displayed median latencies need not equal those paired ratios.

## Small inputs

![Node latency by input size](javascript/javascript-crossover.svg)

The native binding can lose on tiny strings. For o200k 16-byte snippets on M3 Pro, its median paired ratio versus gpt-tokenizer was **0.86×**. Larger inputs amortize call/output overhead.

## Conditions and data

- Sources: SWE-smith trajectories, CodeParrot clean validation, The Pile, Common Crawl. Each large corpus is about 25 MB; Python/JS use 32 disjoint windows, native C 30 paired whole-buffer rounds.
- Python returns fresh lists; JS returns fresh number arrays; native C uses preallocated uint32 buffers. Model initialization is excluded. Native and Python ran in pinned Linux VMs; Chrome 159 ran headless on macOS.
- Python tiktoken 0.14.0, rs-bpe 0.1.0, TokenDagger 0.1.1; npm tiktoken 1.0.22, gpt-tokenizer 4.1.2, js-tiktoken 1.0.21; quicktok 0.4.0. FringeBPE passed every timed correctness check. Failed competitor outputs remain recorded but their affected comparisons are not scored.
- The append test starts with one 100,000-token history and makes 32 updates per target. Setup/prompt assembly is excluded. FringeBPE is append-only; gpt-tokenizer also supports edits.
- Small-input medians cover 249 warm snippets per size, not service tail latency. Native C won 248/249 individual o200k SWE-smith histories on M3 Pro.
- Replicated on Linux AMD EPYC 7763 for C/Python and 9V45 for Node. These sampled workloads are not universal speed guarantees.

Raw CSVs and platform records: [C/Python M3](scale/arm64/) · [C/Python AMD](scale/x86_64/) · [Node M3](javascript/arm64/) · [Node AMD](javascript/x86_64/) · [Chrome](javascript/chrome/).

## Reproduce

After `uv sync --locked --python 3.12`:

```sh
make bench                 # quick local C check on README.md, no corpus download
make bench-scale           # complete C/Python suite; Docker required
make bench-js              # complete native/WASM Node suite
make bench-browser         # Chrome; auto-detected or set CHROME
make bench-all             # all measured workloads
make charts                # rebuild published figures from their CSVs
```

Reproduction tooling lives in [benchmarks/](../). The full suites fetch pinned public inputs, validate IDs, write raw CSVs and create summaries under .scratch. Published raw measurements are never overwritten. Matching the published conditions requires the stated VM/runtime setup; local smoke timings are not headline results.
