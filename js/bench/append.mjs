import { readFileSync } from "node:fs";
import { open } from "./loader.mjs";
import { methods, shuffle } from "./shared.mjs";
import assert from "node:assert/strict";

console.log("model,engine,mode,target,step,total,delta,ns");
for (const model of ["o200k_base", "cl100k_base"]) {
  const traces = JSON.parse(readFileSync(process.argv[2] + "/" + model + "-append.json", "utf8"));
  const enc = {};
  for (const n of ["gpt-tokenizer", "wasm", "native"]) enc[n] = methods(n, await open(n, model));
  for (const { base, initial, chunks, step } of traces) {
    const counters = {};
    for (const [n, api] of Object.entries(enc)) {
      const c = api.counter();
      assert.equal(c.append(base), initial);
      assert.equal(api.count(base), initial);
      counters[n] = c;
    }
    let text = base,
      total = initial;
    const rows = [];
    for (const [i, [chunk, want]] of chunks.entries()) {
      text += chunk;
      for (const n of shuffle(Object.keys(enc), step + i * 193)) {
        for (const mode of i % 2 ? ["append", "recount"] : ["recount", "append"]) {
          const start = process.hrtime.bigint();
          const got = mode === "append" ? counters[n].append(chunk) : enc[n].count(text);
          const elapsed = process.hrtime.bigint() - start;
          assert.equal(got, want, model + " " + n + " " + mode + " " + step + " " + i);
          rows.push([model, n, mode, step, i, want, want - total, elapsed].join(","));
        }
      }
      total = want;
    }
    console.log(rows.join("\n"));
  }
}
