# FringeBPE

A zero-dependency C11 tokenizer for OpenAI’s `cl100k_base` and `o200k_base`. Encode UTF-8 text into token IDs, count tokens without allocating an output array, or reuse a committed prefix as a prompt grows.

[Release guide](RELEASING.md) · [Benchmarks on ARM and x86](release/results/scale/README.md) · [Methodology and tests](release/README.md) · [Algorithm](RESEARCH.md) · [Prior art](release/NOVELTY.md)

## Try it with Python

Install [FringeBPE on PyPI](https://pypi.org/project/fringebpe/) from your application environment. Both encodings ship in the package and run offline.

```sh
python -m pip install fringebpe
```

```python
import fringebpe

enc = fringebpe.get_encoding("o200k_base")
assert enc.encode_ordinary("Hello, world!") == [13225, 11, 2375, 0]
assert enc.count_ordinary("Hello, world!") == 4
```

Version 0.1.0 includes wheels for standard CPython 3.10–3.15 on Linux x86-64 and ARM64 (manylinux), macOS Apple Silicon and Windows x86-64. Other platforms may need a source build. See the [MIT license](LICENSE) and [third-party notices](release/pypi/NOTICE.txt).

## Build the extension from a checkout

The in-tree Makefile builds the low-level `Encoder` extension directly. If you have built it locally, run the PyPI example outside the checkout to avoid shadowing the installed package.

The repository includes both compiled vocabularies. Building the extension requires a C compiler, Make, and CPython 3.10+ with development headers. Run these commands from the repository root.

```sh
make python PY=python3 CC=cc ARCH=
python3 - <<'PY'
from pathlib import Path
from fringebpe import Encoder

enc = Encoder(Path("o200k_base.tkb").read_bytes())
text = "Hello, world!"
ids = enc.encode_ordinary(text)
print(ids)
assert enc.count_ordinary(text) == len(ids)
PY
```

The binding returns a fresh Python `list[int]`. It checks the model digest when you construct the encoder. Keep the encoder around for repeated calls. Use `encode_masks` for registered special tokens. The bit assignments are in [bpe.h](bpe.h).

## Try Node.js and WebAssembly

The [JavaScript package](js/README.md) exposes typed arrays, ordinary arrays, caller buffers, counting and incremental counts. It includes prebuilt Node-API addons for macOS and Linux on x64 and ARM64 and Windows on x64. If the runtime cannot load a native addon, the default loader uses WebAssembly. Build both targets from a checkout with Node 22, a C compiler, uv and the Python development environment below.

```sh
make test-js
node --input-type=module -e 'import { getEncoding } from "./js/index.mjs"; console.log(getEncoding("o200k_base").encode("abcde"))'
```

[Node and Chrome benchmarks](release/results/javascript/README.md) compare both backends with the npm libraries gpt-tokenizer, tiktoken and js-tiktoken. See the [npm release instructions](js/RELEASING.md) to assemble and test the cross-platform package.

## Use the C core

Compile [bpe.c](bpe.c) with `-std=c11 -O3 -DASCII_DISPATCH` and include [bpe.h](bpe.h). The core expects valid UTF-8 and a trusted, aligned, little-endian TKB2 image. Verify the [model hashes](models.sha256) before using files from another source.

[driver.c](driver.c) shows how to map the model and provide caller-owned output storage on POSIX systems.

```sh
make driver CC=cc ARCH=-DASCII_DISPATCH
./driver cl100k_base.tkb README.md count 1
```

## How it works

Two candidate tokens can each be valid on their own and still conflict when placed side by side. FringeBPE compiles these conflicts into rectangles in two orderings of the vocabulary. A shared lookup table checks a join without replaying the merge history. When a greedy parse fails, a right-to-left pass recovers the exact segmentation.

![One merge creates a rectangle of incompatible token pairs](release/rectangle.svg)

## Evidence and limits

The release candidate targets tiktoken 0.14.0. Both scanner builds passed the [Linux ASan and UBSan differential tests](release/results/final-sanitizers.log). In [four 25 MB workloads](release/results/scale/README.md), FringeBPE encoded o200k agent histories at **1.35× quicktok throughput on an M3 Pro and 1.48× on an AMD EPYC 7763** with preallocated native buffers. Both machines used one pinned Linux virtual CPU. On the same data split into 32 Python-list calls, the medians were 5.31× and 5.21× tiktoken. The smallest native advantage was 1.02× on The Pile with cl100k on ARM.

![Speedups on individual SWE-smith histories](release/results/scale/history-wins.svg)

The [earlier small-buffer study](release/README.md) includes the scanner ablation, profiling and smaller test inputs.

To rerun the large study, use `CPU=0 release/scale/measure.sh` with uv installed. To reproduce the earlier tests, benchmarks and profiles, run `CPU=3 release/reproduce.sh` with Git, curl, Python 3 and Docker. Choose a CPU ID available on your Linux host or VM.

## Development checks

Run `make test-c` with a C11 compiler and the bundled models. It works offline without Python. The [reference encoder](tests/reference.c) rebuilds the vocabulary from one-byte trie edges and replays merges in priority order. It checks every vocabulary entry, every byte pair, and 50,000 sampled token pairs per model. The [scanner](tests/scanner.c) and [streaming](tests/streaming.c) suites check piece boundaries, special-token policies, and reuse across chunk boundaries.

The Python suite compares results with official tiktoken independently of the bundled model data. Use Python 3.12 for the development tools.

```sh
uv sync --locked --inexact --python 3.12
make quality
TEST_CPYTHON=1 make test
```

`make quality` checks clang-format, strict C warnings, Clang's static analyzer, Ruff formatting and linting, and ty. It builds the CLI and CPython extension, then tests ownership and error paths. `make format` applies formatting and safe Ruff fixes. The differential suite uses the official tiktoken vocabularies and may download them on the first run.

The [Linux sanitizer script](release/sanitize.sh) runs both scanner variants. It uses process-exit LeakSanitizer for a standalone C executable and a live leak check after releasing the Python models and collecting cycles. Reference-count and retained-memory tests complement the leak checks. The full differential suite runs under ASan and UBSan with exit-time leak detection disabled for the Python interpreter and third-party dependencies. See the [Docker instructions](release/README.md#linux-reproduction).
