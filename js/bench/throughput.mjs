import { readFileSync } from "node:fs";
import { load } from "./loader.mjs";
import { parse, bench } from "./shared.mjs";
const [model, dir] = process.argv.slice(2);
const enc = await load(model);
const warm = "Hello, world! def foo(x): return x + 9\n文 😀".repeat(30);
for (let i = 0; i < 24; i++)
  for (const m of Object.values(enc)) {
    m.array(warm);
    m.typed?.(warm);
    m.count?.(warm);
    m.into?.(warm, new Uint32Array(2048));
  }
for (const key of [
  "agent",
  "code",
  "pile",
  "crawl",
  "sessions",
  "req16",
  "req64",
  "req256",
  "req1024",
  "req4096",
  "req16384",
]) {
  console.error(new Date().toISOString(), model, key);
  const data = readFileSync(dir + "/" + model + "-" + key);
  const output = [];
  global.gc?.();
  bench(parse(data), enc, (line) => output.push(model + "," + line), key);
  console.log(output.join("\n"));
}
