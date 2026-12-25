# FringeBPE

A C11 tokenizer for OpenAI’s `cl100k_base` and `o200k_base` vocabularies. Encode the same token IDs as tiktoken for valid UTF-8 text, count without an output list, or update a count as text is appended. Models are bundled; encoding runs offline.

[PyPI](https://pypi.org/project/fringebpe/) · [npm](https://www.npmjs.com/package/fringebpe) · [C API](bpe.h)

## Python

```sh
uv add fringebpe
```

Or with pip: `python -m pip install fringebpe`.

```python
import fringebpe

enc = fringebpe.get_encoding("o200k_base")
enc.encode_ordinary("Hello, world!")  # [13225, 11, 2375, 0]
enc.count_ordinary("Hello, world!")  # 4
```

[Python API and packaging](python/README.md). Wheels cover CPython 3.10–3.15 on Linux, macOS Apple Silicon, and Windows x64.

## JavaScript

```sh
npm install fringebpe
# or
pnpm add fringebpe
# or
bun add fringebpe
```

```js
import { getEncoding } from "fringebpe";

const enc = getEncoding("o200k_base");
enc.encode("Hello, world!"); // [13225, 11, 2375, 0]
enc.count("Hello, world!");  // 4

const counter = enc.createCounter();
counter.append("The cat");
counter.append("s"); // 2 tokens for "The cats"
```

Node and Bun use native bindings with a WASM fallback. [Browser use and JavaScript API](js/README.md).

## C

Compile [bpe.c](bpe.c) with `-std=c11 -O3 -DASCII_DISPATCH` and include [bpe.h](bpe.h). Supply valid UTF-8, a trusted aligned model image, and caller-owned output storage—or NULL for counting. Verify [model hashes](models.sha256). [driver.c](driver.c) is a POSIX example.

The library encodes and counts; it does not decode IDs, apply chat templates, or calculate provider billing. Registered special tokens use explicit allow/deny masks.

## Benchmarks

![Tokenization throughput across runtimes](benchmarks/results/throughput.svg)

On the o200k SWE-smith workload: **5.31× vs Python tiktoken**, **29.6× vs npm tiktoken / 3.45× vs gpt-tokenizer** in native Node, and **3.07× vs gpt-tokenizer** in Chrome.

With cl100k_base, the same workload reached **8.65× vs Python tiktoken**. The browser WASM binary is **8.9 KB**, with model files shipped separately.

[Results, conditions, raw data, and reproduction](benchmarks/results/README.md). These are separate runtime/API comparisons, not a ranking of runtimes.

## Build, test, benchmark

Install a C11 compiler, Make, [uv](https://docs.astral.sh/uv/), and Node 22.12+ for JavaScript and formatting.

```sh
uv sync --locked --python 3.12
make test                 # native, Python, scanner/append correctness, release guards
make test-js              # native Node and WASM against Python tiktoken
make bench                # quick local C benchmark on README.md
```

Full measured workloads: `make bench-scale` (C/Python, Docker), `make bench-js`, `make bench-browser`, or `make bench-all`. Downloads and results stay in .scratch. `make charts` regenerates the published figures from their CSVs.

`make lint` checks Python with Ruff and JavaScript with Oxlint and oxfmt; `make quality` adds static analysis and tests. `make format` formats the code. `make test-full` adds exhaustive differential/Unicode checks; `make sanitize` checks native bounds with ASan/UBSan on Linux/CI. `make tables` rebuilds model images.

MIT. See [third-party notices](NOTICE.txt). Run installed-package examples outside this checkout to avoid shadowing the package with the development extension.
