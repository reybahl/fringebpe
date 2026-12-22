import { encoder, hashes, validateName } from "./api.mjs";

const utf8 = new TextEncoder();
const decode = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });

// No module imports, WASI calls, filesystem or network access inside WASM.
// One instance owns one model. Views are reacquired after any memory growth.
export function instantiate(name, module, model) {
  const { memory, tokenize, advance, _initialize, __heap_base } = new WebAssembly.Instance(module)
    .exports;
  _initialize();
  const base = Math.ceil(__heap_base.value / 16) * 16;
  const meta = base + model.byteLength;
  const input = meta + 8;
  function reserve(end) {
    if (end > 0x7fffffff) throw new RangeError("Input too large for WASM");
    const extra = end - memory.buffer.byteLength;
    if (extra > 0) memory.grow(Math.ceil(extra / 65536));
  }
  reserve(input);
  new Uint8Array(memory.buffer, base, model.byteLength).set(model);

  function write(text) {
    reserve(input + text.length * 3);
    const { read, written } = utf8.encodeInto(text, new Uint8Array(memory.buffer, input));
    if (read !== text.length) throw new Error("Incomplete UTF-8 conversion");
    return written;
  }
  function valid(k) {
    if (k < 0) throw new Error("disallowed special token");
    return k;
  }
  function ids(text, allow, deny, target) {
    const n = write(text);
    if (target && target.length < n) throw new RangeError("Need one slot per UTF-8 byte");
    const start = Math.ceil((input + n) / 4) * 4;
    reserve(start + n * 4);
    const k = valid(tokenize(base, input, n, start, allow, deny));
    const view = new Uint32Array(memory.buffer, start, k);
    if (!target) return view.slice();
    target.set(view);
    return k;
  }
  return encoder(name, "wasm", {
    ids,
    into: ids,
    count(text, allow, deny) {
      const n = write(text);
      return valid(tokenize(base, input, n, 0, allow, deny));
    },
    checkpoint(text, allow, deny) {
      const n = write(text);
      const k = valid(advance(base, input, n, allow, deny, meta, meta + 4));
      const [cut, committed] = new Uint32Array(memory.buffer, meta, 2);
      const rest = decode.decode(new Uint8Array(memory.buffer, input + cut, n - cut));
      return [k, committed, rest];
    },
  });
}

// Serve the package directory over HTTPS or localhost. Load only the selected
// vocabulary. The executable URL must refer to trusted application assets.
export async function loadEncoding(name, baseURL = new URL("../", import.meta.url)) {
  validateName(name);
  const fetchBytes = async (file) => {
    const response = await fetch(new URL(file, baseURL));
    if (!response.ok) throw new Error(`Cannot load ${file} (${response.status})`);
    return response.arrayBuffer();
  };
  const [binary, image] = await Promise.all([
    fetchBytes("js/build/fringe.wasm"),
    fetchBytes(name + ".tkb"),
  ]);
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", image));
  if (Array.from(hash, (x) => x.toString(16).padStart(2, "0")).join("") !== hashes[name])
    throw new Error("Model digest mismatch");
  return instantiate(name, await WebAssembly.compile(binary), new Uint8Array(image));
}
