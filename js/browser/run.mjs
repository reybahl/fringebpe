import { build } from "esbuild";
import { chromium } from "playwright-core";
import { createServer } from "node:http";
import { createReadStream, writeFileSync, appendFileSync, mkdirSync } from "node:fs";
import { once } from "node:events";
import { resolve } from "node:path";

const [chrome, fixtures, dir] = process.argv.slice(2);
mkdirSync(dir, { recursive: true });
const { outputFiles } = await build({
  entryPoints: ["js/browser/entry.mjs"],
  platform: "browser",
  bundle: true,
  format: "esm",
  nodePaths: [resolve("js/bench/node_modules")],
  write: false,
  minify: true,
});
const keys = ["agent", "code", "pile", "crawl", "sessions"];
const assets = new Map([
  ["/js/build/fringe.wasm", "js/build/fringe.wasm"],
  ["/tiktoken.wasm", "js/bench/node_modules/tiktoken/tiktoken_bg.wasm"],
]);
const server = createServer((req, res) => {
  res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
  res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
  if (req.url === "/") {
    res.setHeader("Content-Type", "text/html; charset=utf-8");
    res.end(
      '<!doctype html><title>FringeBPE host</title><script type="module" src="/app.js"></script>',
    );
  } else if (req.url === "/app.js") {
    res.setHeader("Content-Type", "application/javascript");
    res.end(outputFiles[0].contents);
  } else if (assets.has(req.url)) {
    res.setHeader("Content-Type", "application/octet-stream");
    createReadStream(assets.get(req.url))
      .on("error", () => res.destroy())
      .pipe(res);
  } else {
    res.writeHead(404);
    res.end();
  }
});
server.listen(0, "127.0.0.1");
await once(server, "listening");
const browser = await chromium.launch({ headless: true, executablePath: chrome });
try {
  writeFileSync(
    dir + "/platform.txt",
    browser.version() + " " + process.platform + " " + process.arch + "\n",
  );
  const csv = dir + "/throughput.csv";
  writeFileSync(csv, "model,corpus,sample,trial,mode,engine,bytes,tokens,reps,ns,error\n");
  for (const name of ["o200k_base", "cl100k_base"]) {
    const page = await browser.newPage();
    page.on("pageerror", (err) => console.error(err));
    for (const k of ["fuzz", ...keys]) assets.set("/fixture/" + k, fixtures + "/" + name + "-" + k);
    assets.set("/" + name + ".tkb", name + ".tkb");
    await page.goto("http://127.0.0.1:" + server.address().port + "/");
    const detail = await page.evaluate((n) => window.initialize(n), name);
    console.log(detail);
    appendFileSync(dir + "/platform.txt", JSON.stringify(detail) + "\n");
    for (const k of keys) {
      console.log(new Date().toISOString(), name, k);
      const rows = await page.evaluate((key) => window.measure(key), k);
      appendFileSync(csv, rows.map((x) => name + "," + x + "\n").join(""));
    }
    await page.close();
  }
} finally {
  await browser.close();
  server.close();
}
