// Shared, dependency-free SVG renderer. Read measurements; never rewrite them.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const root = fileURLToPath(new URL("../", import.meta.url));
const options = {
  scale: "benchmarks/results/scale/arm64",
  node: "benchmarks/results/javascript/arm64",
  browser: "benchmarks/results/javascript/chrome",
  out: "benchmarks/results",
};
for (let i = 2; i < process.argv.length; i += 2) {
  const key = process.argv[i].replace(/^--/, "");
  if (!(key in options) || !process.argv[i + 1])
    throw Error("Expected --scale/--node/--browser/--out directory");
  options[key] = process.argv[i + 1];
}
const resolve = (value) => path.resolve(root, value);
const csv = (file) => {
  const [header, ...lines] = fs.readFileSync(file, "utf8").trim().split(/\r?\n/);
  const keys = header.split(",");
  return lines.map((line) => {
    const values = line.split(",");
    assert.equal(values.length, keys.length);
    return Object.fromEntries(keys.map((key, i) => [key, values[i]]));
  });
};
const number = (row, key) => {
  if (+row.failures > 0 || row[key] === "" || row[key] === undefined) return null;
  const n = +row[key];
  assert.ok(Number.isFinite(n) && n > 0);
  return n;
};
const escape = (value) =>
  String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;");
const C = {
  bg: "#0a0a0a",
  text: "#f5f5f5",
  muted: "#999",
  border: "#333",
  green: "#b3df9b",
  wasm: "#8fbd7c",
  gray: "#606060",
};
const text = (
  value,
  x,
  y,
  size = 24,
  color = C.text,
  anchor = "start",
  weight = 400,
  mono = false,
) =>
  `<text x="${x}" y="${y}" fill="${color}" font-family="${mono ? "ui-monospace,Menlo,monospace" : "system-ui,-apple-system,Arial,sans-serif"}" font-size="${size}" font-weight="${weight}" text-anchor="${anchor}">${escape(value)}</text>`;
const rect = (x, y, w, h, color, radius = 0, stroke = null) =>
  `<rect x="${x}" y="${y}" width="${w.toFixed(3)}" height="${h}" rx="${radius}" fill="${color}"${stroke ? ` stroke="${stroke}"` : ""}/>`;
function figure(file, title, units, panels) {
  const width = 1200,
    margin = 48,
    gap = 28,
    panelWidth = (width - 2 * margin - gap) / 2;
  const rows = Math.ceil(panels.length / 2);
  const heights = Array.from(
    { length: rows },
    (_, row) =>
      90 + 49 * Math.max(...panels.slice(row * 2, row * 2 + 2).map(([, items]) => items.length)),
  );
  const tops = heights.map(
    (_, row) => 122 + heights.slice(0, row).reduce((a, b) => a + b, 0) + row * gap,
  );
  const height = 122 + heights.reduce((a, b) => a + b, 0) + (rows - 1) * gap + 60;
  const svg = [
    `<svg xmlns="http://www.w3.org/2000/svg" role="img" width="${width}" height="${height}" viewBox="0 0 ${width} ${height}">`,
    `<title>${escape(title)}</title>`,
    `<desc>${escape(units)}. Independent zero-based linear panel scales. Green: FringeBPE; gray: competing libraries.</desc>`,
    rect(0, 0, width, height, C.bg),
    text(title, margin, 52, 34, C.text, "start", 600),
    text(units, margin, 88, 23, C.muted),
  ];
  panels.forEach(([heading, items], index) => {
    const x = margin + (index % 2) * (panelWidth + gap),
      y = tops[Math.floor(index / 2)],
      panelHeight = heights[Math.floor(index / 2)];
    svg.push(
      rect(x, y, panelWidth, panelHeight, C.bg, 14, C.border),
      text(heading, x + 20, y + 38, 28, C.text, "start", 600),
    );
    const max = Math.max(1, ...items.map(([, n]) => n ?? 0)) * 1.08;
    items.forEach(([label, n, color], i) => {
      const top = y + 72 + i * 49,
        precision =
          units.startsWith("Microseconds") && n < 1
            ? 3
            : units.startsWith("Microseconds") && n < 10
              ? 2
              : 1;
      svg.push(
        text(label, x + 20, top, 22),
        text(
          n === null ? "Not plotted" : n.toFixed(precision),
          x + panelWidth - 20,
          top,
          n === null ? 20 : 26,
          color === C.gray ? C.muted : color,
          "end",
          500,
          true,
        ),
      );
      if (n !== null)
        svg.push(
          rect(x + 20, top + 10, panelWidth - 40, 11, "#181818"),
          rect(x + 20, top + 10, ((panelWidth - 40) * n) / max, 11, color),
        );
    });
  });
  svg.push(
    text("o200k_base · median · independent panel scales", margin, height - 24, 20, C.muted),
    "</svg>",
  );
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, svg.join("\n") + "\n");
  console.log(file);
}
const model = "o200k_base",
  scale = csv(path.join(resolve(options.scale), "throughput.csv")),
  node = csv(path.join(resolve(options.node), "rates.csv")),
  browser = csv(path.join(resolve(options.browser), "rates.csv"));
function nativeRows(api, corpus) {
  const rows = scale.filter((r) => r.api === api && r.model === model && r.corpus === corpus);
  const names = api === "python" ? ["tiktoken", "rs-bpe", "TokenDagger"] : ["quicktok"];
  assert.equal(rows.length, names.length);
  assert.equal(new Set(rows.map((r) => r.fringe_mbs)).size, 1);
  return [
    ["FringeBPE", +rows[0].fringe_mbs, C.green],
    ...names.map((name) => [
      name === "tiktoken" ? "tiktoken (Python)" : name,
      number(
        rows.find((r) => r.against === name),
        "reference_mbs",
      ),
      C.gray,
    ]),
  ];
}
function jsRows(source, engine, corpus) {
  const rows = source.filter((r) => r.model === model && r.corpus === corpus && r.mode === "array");
  return [engine, "tiktoken", "gpt-tokenizer", "js-tiktoken"].map((name, i) => [
    ["FringeBPE", "npm tiktoken (WASM)", "gpt-tokenizer", "js-tiktoken"][i],
    number(
      rows.find((r) => r.engine === name),
      "median_mbs",
    ),
    i ? C.gray : C.green,
  ]);
}
const out = resolve(options.out);
figure(path.join(out, "throughput.svg"), "Tokenization throughput", "MB/s · higher is better", [
  ["Python", nativeRows("python", "agent")],
  ["Node native", jsRows(node, "native", "agent")],
  ["Node WASM", jsRows(node, "wasm", "agent")],
  ["Browser WASM", jsRows(browser, "wasm", "agent")],
  ["Native C", nativeRows("native", "agent")],
]);
figure(
  path.join(out, "across-text.svg"),
  "Across different text · Python",
  "MB/s · higher is better",
  [
    ["agent", "Conversations"],
    ["code", "Python code"],
    ["pile", "General text"],
    ["crawl", "Web text"],
  ].map(([key, label]) => [label, nativeRows("python", key)]),
);
const updates = csv(path.join(resolve(options.node), "increments.csv")),
  engines = [
    ["native", "FringeBPE native", C.green],
    ["wasm", "FringeBPE WASM", C.wasm],
    ["gpt-tokenizer", "gpt-tokenizer", C.gray],
  ];
figure(
  path.join(out, "javascript/javascript-append.svg"),
  "Counting a growing prompt · Node",
  "Microseconds per update · lower is better",
  [50, 200, 500].map((target) => [
    `Target +${target} tokens`,
    engines.map(([name, label, color]) => [
      label,
      number(
        updates.find((r) => r.model === model && +r.target === target && r.engine === name),
        "median_us",
      ),
      color,
    ]),
  ]),
);
figure(
  path.join(out, "javascript/javascript-crossover.svg"),
  "Small Node inputs",
  "Microseconds per call · lower is better",
  [16, 64, 256, 1024, 4096, 16384].map((size) => [
    size < 1024 ? `Target ${size} bytes` : `Target ${size / 1024} KiB`,
    engines.map(([name, label, color]) => [
      label,
      number(
        node.find(
          (r) =>
            r.model === model &&
            r.corpus === "req" + size &&
            r.mode === "array" &&
            r.engine === name,
        ),
        "median_us",
      ),
      color,
    ]),
  ]),
);
