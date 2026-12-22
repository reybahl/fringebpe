import { openSync, readSync, closeSync } from "node:fs";
import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { names, open } from "./loader.mjs";
import { methods, parse, matches, shuffle } from "./shared.mjs";

const [dir, model, engine] = process.argv.slice(2);
if (!engine) {
  console.log("model,engine,trial,load_ns,first_ns,pre_kib,load_kib,peak_kib");
  for (const name of ["o200k_base", "cl100k_base"])
    for (let i = 0; i < 7; i++) {
      for (const n of shuffle(names, i * 971)) {
        const r = spawnSync(process.execPath, [fileURLToPath(import.meta.url), dir, name, n, i], {
          encoding: "utf8",
        });
        if (r.status !== 0) throw Error(r.stderr);
        process.stdout.write(r.stdout);
      }
    }
} else {
  const fd = openSync(dir + "/" + model + "-sessions", "r");
  const data = Buffer.alloc(2 ** 20);
  const bytes = readSync(fd, data);
  closeSync(fd);
  const { text, ids } = parse(data.subarray(0, bytes)).next().value;
  const peak = () => process.resourceUsage().maxRSS;
  const before = peak(),
    time = process.hrtime.bigint();
  const lib = await open(engine, model),
    api = methods(engine, lib);
  const end = process.hrtime.bigint(),
    loaded = peak();
  const start = process.hrtime.bigint();
  const got = api.array(text);
  const finish = process.hrtime.bigint(),
    after = peak();
  if (!matches(got, ids)) throw Error("First encode mismatch " + engine);
  console.log(
    [model, engine, process.argv[5], end - time, finish - start, before, loaded, after].join(","),
  );
  lib.free?.();
}
