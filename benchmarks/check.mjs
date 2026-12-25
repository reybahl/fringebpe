// Regression check for the shared SQL summaries, not another language harness.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import assert from "node:assert/strict";

const repo = fileURLToPath(new URL("../", import.meta.url));
const csv = (file) => {
  const [header, ...lines] = fs.readFileSync(file, "utf8").trim().split(/\r?\n/),
    keys = header.split(",");
  return lines.map((line) =>
    Object.fromEntries(line.split(",").map((value, i) => [keys[i], value])),
  );
};
for (const [bad, missing] of [
  [false, false],
  [true, false],
  [false, true],
  [true, true],
]) {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), "fringebpe-summary-"));
  try {
    const native = ["model,corpus,sample,trial,position,engine,bytes,tokens,wall_ns,cpu_ns"],
      python = ["model,corpus,sample,position,engine,bytes,tokens,wall_ns,reps,exact"];
    for (let i = 0; i < 2; i++) {
      native.push(`o200k_base,agent,-1,${i},0,fringebpe,120,12,10,10`);
      if (!(missing && i === 1)) native.push(`o200k_base,agent,-1,${i},1,quicktok,120,12,20,20`);
      for (const corpus of ["agent", "request_16"]) {
        python.push(`o200k_base,${corpus},${i},0,fringebpe,120,12,10,1,1`);
        python.push(
          `o200k_base,${corpus},${i},1,tiktoken,120,12,${bad && i === 1 ? "0,1,0" : "40,1,1"}`,
        );
      }
    }
    fs.writeFileSync(path.join(folder, "native.csv"), native.join("\n") + "\n");
    fs.writeFileSync(path.join(folder, "python.csv"), python.join("\n") + "\n");
    const run = spawnSync(
      "uv",
      [
        "run",
        "--no-project",
        "--python",
        "3.12",
        "--with",
        "duckdb==1.4.3",
        "python",
        "benchmarks/summarize.py",
        "scale",
        folder,
      ],
      { cwd: repo, encoding: "utf8" },
    );
    assert.equal(run.status, 0, run.stderr);
    for (const [api, failed, ratio] of [
      ["python", bad, 4],
      ["native", missing, 2],
    ]) {
      const row = csv(path.join(folder, "throughput.csv")).find((r) => r.api === api);
      assert.equal(+row.pairs, 2);
      assert.equal(+row.failures, +failed);
      if (failed)
        for (const key of ["reference_mbs", "q1", "median_ratio", "q3", "wins"])
          assert.equal(row[key], "");
      else assert.equal(+row.median_ratio, ratio);
    }
    const latency = csv(path.join(folder, "latency.csv")).find((r) => r.engine === "tiktoken");
    assert.equal(+latency.failures, +bad);
    assert.equal(Boolean(latency.median_us), !bad);
    assert.equal(Boolean(latency.p95_us), !bad);
  } finally {
    fs.rmSync(folder, { recursive: true });
  }
}
console.log("Complete runs score normally; wrong/missing outputs suppress the whole comparison.");
