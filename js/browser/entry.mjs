import { getEncoding } from "js-tiktoken";
import * as gptCl from "gpt-tokenizer/encoding/cl100k_base";
import * as gptO from "gpt-tokenizer/encoding/o200k_base";
import * as tik from "tiktoken/init";
import { loadEncoding } from "../wasm.mjs";
import { bench, matches, methods, parse } from "../bench/shared.mjs";

const base = new URL("/", location.href);
async function bytes(key) {
  const response = await fetch(key);
  if (!response.ok) throw Error(key + " " + response.status);
  return response.arrayBuffer();
}
let encoders;
window.initialize = async (name) => {
  const ours = await loadEncoding(name, base);
  const test = new Uint8Array(await bytes("/fixture/fuzz"));
  let checked = 0;
  for (const { text, ids } of parse(test)) {
    if (!matches(ours.encodeUint32(text), ids) || ours.count(text) !== ids.length)
      throw Error("Browser differential failure " + name + " " + checked);
    checked++;
  }
  await tik.init(async (imports) =>
    WebAssembly.instantiate(await bytes("/tiktoken.wasm"), imports),
  );
  const lib = tik.get_encoding(name);
  encoders = {
    wasm: methods("wasm", ours),
    "gpt-tokenizer": methods("gpt-tokenizer", name === "o200k_base" ? gptO : gptCl),
    tiktoken: methods("tiktoken", lib),
    "js-tiktoken": methods("js-tiktoken", getEncoding(name)),
  };
  const warm = "Hello, world! def foo(x): return x + 9\n文 😀".repeat(30);
  for (let i = 0; i < 24; i++)
    for (const m of Object.values(encoders)) {
      m.array(warm);
      m.typed?.(warm);
      m.count?.(warm);
      m.into?.(warm, new Uint32Array(2048));
    }
  return { name, checked, isolated: crossOriginIsolated };
};
window.measure = async (key) => {
  const output = [];
  const data = new Uint8Array(await bytes("/fixture/" + key));
  bench(parse(data), encoders, (line) => output.push(line), key);
  return output;
};
