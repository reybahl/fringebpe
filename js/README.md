# FringeBPE for JavaScript

Install with `npm install fringebpe`, `pnpm add fringebpe`, or `bun add fringebpe`. Node 22.12+ and current Bun use a native addon when available, with a standalone WASM fallback. Both models are bundled; no install scripts or model downloads are needed in Node. See the [quick start](../README.md#javascript).

## Browser

Serve the package assets over HTTPS or localhost:

```js
import { loadEncoding } from "fringebpe/wasm";

const enc = await loadEncoding(
  "o200k_base",
  new URL("/assets/fringebpe/", location.href)
);
console.log(enc.encode("Hello, world!"));
```

Copy cl100k_base.tkb, o200k_base.tkb and js/build/fringe.wasm to that directory, preserving paths. Only the selected model is fetched and hash-checked. Browser use needs WebAssembly SIMD and Web Crypto. Code is about 9 KB; the uncompressed model is 6.91 MB for cl or 15.33 MB for o.

## API

| Method | Result |
|---|---|
| encode(text) | Fresh number array |
| encodeUint32(text) | Owned Uint32Array, valid across later calls |
| encodeInto(text, target) | IDs written; supply one Uint32 slot per UTF-8 byte |
| count(text) | Count without an ID list |
| createCounter() | Independent append-only counter: append(chunk), count(), reset() |

`getEncoding(name, "native" | "wasm" | "auto")` can select a backend; forced native mode reports load failures. Supported names are cl100k_base and o200k_base. TypeScript declarations are included.

The counter keeps a safe prefix and replays the tail. An append may revisit the whole input and may leave the count unchanged or reduce it. It does not support arbitrary edits.

Encoder methods and createCounter accept optional allow/deny masks, defaulting to ordinary text. Bits 0–4 select endoftext, endofprompt, fim_prefix, fim_middle and fim_suffix; only the first two apply to o. Denial takes precedence and throws.

Strings use UTF-8 with U+FFFD for unpaired surrogates. Calls are synchronous and retain scratch space up to the largest request; use a worker for large inputs. Discard partial encodeInto output on error.

No decoding, chat templates or provider billing estimates. [Benchmarks and reproduction](../benchmarks/results/README.md). MIT; see the packaged LICENSE and NOTICE.txt.
