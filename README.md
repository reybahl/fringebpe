# FringeBPE

A dependency-free C11 tokenizer for OpenAI’s `cl100k_base` and `o200k_base` encodings. Encode text into token IDs, count tokens without allocating an output list, or update a count as a prompt grows. Both vocabularies ship with the library and work offline.

[Python](https://pypi.org/project/fringebpe/) · [npm](https://www.npmjs.com/package/fringebpe) · [C API](bpe.h) · [Algorithm](docs/algorithm.md) · [Related work](docs/related-work.md) · [MIT license](LICENSE)

## Python

```sh
python -m pip install fringebpe
```

```python
import fringebpe

enc = fringebpe.get_encoding("o200k_base")
assert enc.encode_ordinary("Hello, world!") == [13225, 11, 2375, 0]
assert enc.count_ordinary("Hello, world!") == 4
```

The [Python package](release/pypi/README.md) includes wheels for standard CPython 3.10–3.15 on Linux x86-64 and ARM64 (manylinux), macOS Apple Silicon and Windows x86-64. Other platforms may need a C11 compiler and Python development headers.

## JavaScript and TypeScript

```sh
npm install fringebpe
```

```js
import { getEncoding } from "fringebpe";

const enc = getEncoding("o200k_base");
console.log(enc.encode("Hello, world!")); // [13225, 11, 2375, 0]
console.log(enc.count("Hello, world!"));  // 4

const counter = enc.createCounter();
counter.append("The cat");
console.log(counter.append("s")); // 2 tokens for "The cats"
```

Node.js and Bun load a native addon when available and fall back to WebAssembly. See the [JavaScript API](js/README.md) for browser use, typed arrays and incremental counting.

The Python and JavaScript examples treat special-token markers as ordinary text. Use Python’s `encode_masks` or JavaScript’s optional allow and deny masks for registered special tokens. The library handles encoding and counting only. It does not decode token IDs or apply chat templates.

## C

Compile [bpe.c](bpe.c) with `-std=c11 -O3 -DASCII_DISPATCH` and include [bpe.h](bpe.h). The core requires valid UTF-8 and a trusted, aligned, little-endian TKB2 image. Verify the [model hashes](models.sha256) before loading images from another source.

The [POSIX example](driver.c) maps the model and provides caller-owned output storage.

```sh
make driver CC=cc ARCH=-DASCII_DISPATCH
./driver cl100k_base.tkb README.md count 1
```

## How it works

Both `abcd` and `e` are o200k tokens, but encoding `abcde` gives `abc` and `de`. The merge that creates `de` takes the last byte of `abcd` before that token can form.

FringeBPE precomputes which pairs can coexist. At runtime it checks the boundaries of a greedy tokenization and uses a right-to-left pass to repair a failed piece. The [algorithm guide](docs/algorithm.md) explains the conflict rectangles, compressed lookup table and correctness argument.

## Benchmarks

On a 25 MB sample of SWE-smith agent histories, native o200k encoding reached **1.35× quicktok throughput on Apple M3 Pro and 1.48× on AMD EPYC 7763**. Both used preallocated output and one pinned Linux virtual CPU. The smallest measured lead was 1.02× on The Pile with cl100k on ARM.

![Native o200k speedups on individual SWE-smith histories](release/results/scale/history-wins.svg)

- [C and Python](release/results/scale/README.md) covers four 25 MB corpora, 249 individual histories, small requests and peak memory.
- [Node.js and Chrome](release/results/javascript/README.md) compares native and WASM backends with three npm libraries.
- [Scanner performance](release/README.md) measures how ASCII dispatch affects short inputs and mixed scripts.

Each report includes the methodology, raw measurements and reproduction commands.

## Development

Run `make test-c` with a C11 compiler and the bundled models. The [native reference encoder](tests/reference.c) checks the vocabulary and merge order offline. The [scanner](tests/scanner.c) and [streaming](tests/streaming.c) tests cover piece boundaries, special tokens and incremental updates.

For the full development toolchain, install Clang, Make, [uv](https://docs.astral.sh/uv/) and Node.js 22.12 or newer.

```sh
uv sync --locked --inexact --python 3.12
make quality
TEST_CPYTHON=1 make test
make test-js
```

`make quality` runs formatting checks, strict compiler warnings, static analysis, Python linting and type checking, and ownership tests. Use `make format` to apply formatting. The differential tests use tiktoken 0.14.0 and may download the official vocabulary files on first use. See [Linux sanitizer checks](release/README.md#linux-reproduction) for memory testing.

The in-tree `make python` target builds the low-level `Encoder` extension. Run the installed Python example outside the checkout to avoid shadowing the package.

See [third-party notices](release/pypi/NOTICE.txt) for the bundled data.
