# FringeBPE for JavaScript

Local preview for Node 22.12+ and modern browsers. The portable tarball has zero npm dependencies at runtime. It uses the same C11 core and bundled models as the CPython release. The Node package defaults to the native addon if built, or falls back to WebAssembly.

## Node

Install the local tarball with `npm install ./fringebpe-0.1.0-rc.1.tgz`. Then in an ES module run

```js
import { getEncoding } from 'fringebpe';

const enc = getEncoding('o200k_base');
console.log(enc.backend);
console.log(enc.encode('abcde')); // [26682, 613]
console.log(enc.count('abcde'));  // 2
const ids = enc.encodeUint32('hello');
const dst = new Uint32Array(16);
const n = enc.encodeInto('Hello, world!', dst);
console.log(dst.subarray(0, n));
const counter = enc.createCounter();
counter.append('The cat');
counter.append('s');
console.log(counter.count()); // 2
```

For native mode, use `npm run build:native --prefix node_modules/fringebpe` on macOS or Linux with Bash, a C11 compiler and Node development headers. Set NODE_INCLUDE to the directory containing node_api.h if your installation puts headers elsewhere. Restart Node and pass `'native'` as the second argument to require the addon. Pass `'wasm'` to force WASM.

## Browser

Serve the packaged directory as static assets over HTTPS or localhost. Keep the two TKB files at its root and the JavaScript and WASM files in their original subdirectories.

```js
import { loadEncoding } from 'fringebpe/wasm';
const enc = await loadEncoding('cl100k_base', new URL('/assets/fringebpe/', location.href));
console.log(enc.encode('Hello, world!'));
```

The browser fetches only the selected vocabulary and the WebAssembly binary. For direct unbundled ESM, import the served js/wasm.mjs URL and omit the base URL. The page must allow WebAssembly compilation. Load trusted code and models only.

## Contract

- Both loaders verify the model's SHA-256 digest. The Node loader caches one encoder per encoding and backend. Each keeps scratch space up to the largest request. WASM has its own growing linear memory. Use workers for CPU-heavy work because the calls are synchronous.
- The default is ordinary text, including literal special markers. Optional allow and deny masks follow bpe.h. Bits 0–4 select endoftext, endofprompt, fim_prefix, fim_middle and fim_suffix respectively. Only bits 0–1 apply to o200k. Deny takes precedence and throws. JavaScript strings use standard UTF-8 conversion with U+FFFD for lone surrogates.
- encode and encodeUint32 return independent storage. encodeInto needs at least one uint32 slot per UTF-8 byte. The returned count marks the valid prefix. Other slots may be scratch. Discard output on error.
- createCounter returns a separate append-only counter. It retains the unresolved text tail and replays it on each call. Long inputs without a safe checkpoint may require a full recount. Counts can stay the same or decrease after an append.
- This preview implements encoding, counting and incremental counting. Decoding, custom vocabularies and chat-template accounting are outside this API.
