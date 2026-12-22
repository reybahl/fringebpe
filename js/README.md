# FringeBPE

Tokenize text into OpenAI-compatible IDs, count tokens, or keep a running count as a prompt grows. FringeBPE uses a C11 core with native Node-API binaries and a standalone WebAssembly fallback. Both vocabularies are bundled. There are no runtime dependencies, install scripts, or model downloads on first use in Node.

## Node.js and Bun

```sh
npm install fringebpe
# or
bun add fringebpe
```

```js
import { getEncoding } from "fringebpe";

const enc = getEncoding("o200k_base");
console.log(enc.backend);                 // "native" or "wasm"
console.log(enc.encode("abcde"));         // [26682, 613]
console.log(enc.count("Hello, world!"));  // 4

const counter = enc.createCounter();
counter.append("The cat");
counter.append("s");
console.log(counter.count());             // 2
```

The first call verifies and loads the requested model. Later calls reuse the encoder. Supported names are `o200k_base` and `cl100k_base`. TypeScript declarations are included.

| Target | Native binaries |
| --- | --- |
| macOS | Apple Silicon and Intel |
| Linux | ARM64 and x64 (glibc) |
| Windows | x64 |

Use Node 22.12+ or a current Bun release. If a native binary is absent or the runtime cannot load it, the default loader tries WASM. To force a backend, pass `"native"` or `"wasm"` as the second argument. Forced native mode reports load failures.

## Browser

Serve the package assets over HTTPS or localhost. A direct ES module import can load the matching WebAssembly binary and the selected vocabulary from the same package version.

```html
<script type="module">
  import { loadEncoding } from "https://cdn.jsdelivr.net/npm/fringebpe@0.1.0/js/wasm.mjs";
  const enc = await loadEncoding("cl100k_base");
  console.log(enc.encode("Hello, world!")); // [9906, 11, 1917, 0]
</script>
```

When bundling, copy the two `.tkb` files and `js/build/fringe.wasm` to a static directory, preserving those paths. Pass its absolute URL with a trailing slash.

```js
import { loadEncoding } from "fringebpe/wasm";

const assets = new URL("/assets/fringebpe/", location.href);
const enc = await loadEncoding("o200k_base", assets);
```

Use a trusted source for the module and assets. The browser needs WebAssembly SIMD, Web Crypto and permission to compile WASM. The binary is about 9 KB. The selected model adds 6.91 MB for cl100k or 15.33 MB for o200k before compression. Encoding runs locally.

## API

- `encode(text)` returns a new number array.
- `encodeUint32(text)` returns a new Uint32Array that stays valid across later calls.
- `encodeInto(text, target)` returns the number of IDs written. Supply a Uint32Array with at least one slot per UTF-8 byte. Only the returned prefix is valid. Discard output on error.
- `count(text)` returns the token count without producing an ID list.
- `createCounter()` returns an independent append-only counter. `append(chunk)` returns the new total, `count()` reads it and `reset()` clears the state. The unresolved tail is replayed, so long strings without a safe boundary can require a full recount. Adding text can leave the count unchanged or reduce it.

These methods treat special-token literals as ordinary text by default. The encoder methods accept optional allow and deny bitmasks after their required arguments. Bits 0–4 correspond to endoftext, endofprompt, fim_prefix, fim_middle and fim_suffix. Only the first two apply to o200k. Denial takes precedence and throws. For example, `enc.encode("<|endoftext|>", 1)` recognizes the end-of-text marker. Use a deny mask of 31 to reject any registered marker.

Each backend retains scratch space up to the largest request. Encoding is synchronous, so consider a worker for large inputs. JavaScript strings use UTF-8 with U+FFFD for unpaired surrogates. The package targets tiktoken 0.14.0 ordinary encoding. It does not decode tokens, apply chat templates, or estimate provider-specific billing.

## License

MIT. See LICENSE and NOTICE.txt for the project license and the bundled data notices.
