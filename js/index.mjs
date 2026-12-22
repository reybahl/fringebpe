import { createHash } from "node:crypto";
import { readFileSync, existsSync } from "node:fs";
import { createRequire } from "node:module";
import { encoder, hashes, validateName } from "./api.mjs";
import { instantiate } from "./wasm.mjs";

const require = createRequire(import.meta.url);
const cache = new Map();
let wasm;

export function getEncoding(name, backend = "auto") {
  validateName(name);
  if (backend === "auto")
    backend = existsSync(new URL("build/fringe.node", import.meta.url)) ? "native" : "wasm";
  if (backend !== "native" && backend !== "wasm") throw new RangeError("Unknown backend");
  const key = backend + ":" + name;
  if (cache.has(key)) return cache.get(key);
  const bytes = readFileSync(new URL("../" + name + ".tkb", import.meta.url));
  if (createHash("sha256").update(bytes).digest("hex") !== hashes[name])
    throw new Error("Model digest mismatch");
  let instance;
  if (backend === "native") {
    const binding = require("./build/fringe.node");
    instance = encoder(name, backend, binding.bindImage(bytes));
  } else {
    wasm ??= new WebAssembly.Module(readFileSync(new URL("build/fringe.wasm", import.meta.url)));
    instance = instantiate(name, wasm, bytes);
  }
  cache.set(key, instance);
  return instance;
}
