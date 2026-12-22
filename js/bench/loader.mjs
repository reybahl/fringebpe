import { methods } from "./shared.mjs";

export const names = ["native", "wasm", "gpt-tokenizer", "tiktoken", "js-tiktoken"];
export async function open(name, model) {
  switch (name) {
    case "native":
    case "wasm":
      return (await import("../index.mjs")).getEncoding(model, name);
    case "tiktoken":
      return (await import("tiktoken")).get_encoding(model);
    case "js-tiktoken":
      return (await import("js-tiktoken")).getEncoding(model);
    case "gpt-tokenizer":
      return import("gpt-tokenizer/encoding/" + model);
    default:
      throw Error(name);
  }
}
export async function load(model) {
  const result = {};
  for (const n of names) result[n] = methods(n, await open(n, model));
  return result;
}
