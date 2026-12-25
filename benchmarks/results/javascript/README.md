# Node and browser benchmarks

[Results, conditions and reproduction](../README.md). Comparisons include native Node, Node/browser WASM, npm tiktoken, gpt-tokenizer and js-tiktoken.

Raw data: [Node M3](arm64/) · [Node AMD EPYC 9V45](x86_64/) · [Chrome M3](chrome/).

## Appending to a growing prompt

The recorded append suite compares incremental APIs and separately compares each engine with its own full recount. FringeBPE is append-only; gpt-tokenizer also supports edits. Initial setup is excluded.

Run `make bench-js` or `make bench-browser` from the repository root. Outputs and summaries stay under .scratch/js.
