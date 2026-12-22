import { createHash } from "node:crypto";
import { readFileSync, existsSync } from "node:fs";
import { createRequire } from "node:module";
import { fileURLToPath } from "node:url";
import { encoder, hashes, validateName } from "./api.mjs";
import { instantiate } from "./wasm.mjs";

const require = createRequire(import.meta.url);
const cache = new Map();
let wasm;
let binding;

function resolveNative(required) {
  if (binding !== undefined) {
    if (!binding && required) throw nativeError;
    return binding;
  }
  const target = process.platform + "-" + process.arch;
  const paths = [
    new URL("./prebuilds/" + target + "/fringe.node", import.meta.url),
    new URL("./build/fringe.node", import.meta.url),
  ];
  const file = paths.find(existsSync);
  if (file) {
    try {
      binding = require(fileURLToPath(file));
      return binding;
    } catch (err) {
      // A compatible architecture alone does not guarantee a compatible libc.
      nativeError = err;
    }
  } else {
    nativeError = new Error("No FringeBPE native addon for " + target);
  }
  binding = null;
  if (required) throw nativeError;
  return null;
}

let nativeError;
export function getEncoding(name, backend = "auto") {
  validateName(name);
  if (backend !== "auto" && backend !== "native" && backend !== "wasm")
    throw new RangeError("Unknown backend");
  const native = backend === "wasm" ? null : resolveNative(backend === "native");
  backend = native ? "native" : "wasm";
  const key = backend + ":" + name;
  if (cache.has(key)) return cache.get(key);
  const bytes = readFileSync(new URL("../" + name + ".tkb", import.meta.url));
  if (createHash("sha256").update(bytes).digest("hex") !== hashes[name])
    throw new Error("Model digest mismatch");
  let instance;
  if (native) {
    instance = encoder(name, backend, native.bindImage(bytes));
  } else {
    wasm ??= new WebAssembly.Module(readFileSync(new URL("build/fringe.wasm", import.meta.url)));
    instance = instantiate(name, wasm, bytes);
  }
  cache.set(key, instance);
  return instance;
}
