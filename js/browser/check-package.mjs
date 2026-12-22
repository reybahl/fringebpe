// Serve only allowlisted assets from the installed npm tarball, with no bundler.
import { chromium } from "playwright-core";
import { createServer } from "node:http";
import { once } from "node:events";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import assert from "node:assert/strict";

const [chrome, root, fixtures] = process.argv.slice(2);
const models = ["o200k_base", "cl100k_base"];
const assets = new Map();
for (const f of [
  "js/wasm.mjs",
  "js/api.mjs",
  "js/build/fringe.wasm",
  ...models.map((m) => m + ".tkb"),
]) {
  assets.set("/pkg/" + f, readFileSync(join(root, f)));
}
assets.set("/shared.mjs", readFileSync(new URL("../bench/shared.mjs", import.meta.url)));
assets.set("/api.mjs", assets.get("/pkg/js/api.mjs"));
for (const name of models) assets.set("/" + name, readFileSync(join(fixtures, name + "-fuzz")));
const requested = [];
const server = createServer((req, res) => {
  const path = req.url;
  requested.push(path);
  if (path === "/") {
    res.setHeader("Content-Type", "text/html; charset=utf-8");
    return res.end("<!doctype html><title>FringeBPE package test</title>");
  }
  if (!assets.has(path)) return res.writeHead(404).end();
  res.setHeader(
    "Content-Type",
    path.endsWith(".mjs") ? "text/javascript" : "application/octet-stream",
  );
  res.end(assets.get(path));
});
server.listen(0, "127.0.0.1");
await once(server, "listening");
let browser;
try {
  browser = await chromium.launch({ executablePath: chrome, headless: true });
  const page = await browser.newPage();
  await page.goto("http://127.0.0.1:" + server.address().port);
  for (const model of models) {
    requested.length = 0;
    const count = await page.evaluate(async (name) => {
      const { loadEncoding } = await import("/pkg/js/wasm.mjs");
      const { parse, matches } = await import("/shared.mjs");
      const enc = await loadEncoding(name);
      const rows = new Uint8Array(await (await fetch("/" + name)).arrayBuffer());
      let count = 0;
      for (const { text, ids } of parse(rows)) {
        if (!matches(enc.encode(text), ids) || enc.count(text) !== ids.length)
          throw Error("mismatch " + count);
        count++;
      }
      return count;
    }, model);
    assert.equal(count, 5558);
    assert.deepEqual(
      requested.filter((path) => path.endsWith(".tkb")),
      ["/pkg/" + model + ".tkb"],
    );
    console.log(browser.version(), model, count, "browser cases passed");
  }
} finally {
  await browser?.close();
  server.close();
}
