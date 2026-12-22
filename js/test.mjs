import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { getEncoding } from "./index.mjs";
import { parse, matches } from "./bench/shared.mjs";

assert.throws(() => getEncoding("../anything"), RangeError);
for (const model of ["o200k_base", "cl100k_base"]) {
  const fixture = readFileSync(process.argv[2] + "/" + model + "-fuzz");
  for (const mode of ["wasm", "native"]) {
    const e = getEncoding(model, mode);
    const target = new Uint32Array(500000);
    const first = e.encodeUint32("abcde");
    let checked = 0;
    for (const { text, ids } of parse(fixture)) {
      assert(matches(e.encode(text), ids), String(checked));
      assert(matches(e.encodeUint32(text), ids));
      assert.equal(e.count(text), ids.length);
      const k = e.encodeInto(text, target);
      assert(matches(target.subarray(0, k), ids));
      checked++;
    }
    assert.deepEqual([...first], model === "o200k_base" ? [26682, 613] : [13997, 451]);
    assert.deepEqual(e.encode("<|endoftext|>", 1), [model === "o200k_base" ? 199999 : 100257]);
    assert.throws(() => e.count("<|endoftext|>", 1, 1));
    assert.throws(() => e.encodeInto("字", new Uint32Array(2)), RangeError);
    assert.throws(() => e.encode(null), TypeError);
    assert.throws(() => e.count("", 32), RangeError);
    for (const bad of ["x\ud800", "\udc00", "y\ud800a", "a\ud800\ud800"]) {
      assert.deepEqual(e.encode(bad), e.encode(bad.toWellFormed()));
      assert.equal(e.count(bad), e.count(bad.toWellFormed()));
    }
    const streaming = e.createCounter(31);
    const text = "123a!\r\n/字\u0301😀\0\ufeff<|endoftext|>2X\nfoo\uD800\uDC00";
    for (let i = 0; i < text.length; i++)
      assert.equal(streaming.append(text[i]), e.count(text.slice(0, i + 1), 31));
    streaming.reset();
    assert.equal(streaming.count(), 0);
    const guarded = e.createCounter(0, 1);
    const count = guarded.append("42!abc<|endof");
    assert.throws(() => guarded.append("text|>"));
    assert.equal(guarded.count(), count);
    assert.equal(guarded.append("abc"), e.count("42!abc<|endofabc"));
    console.log(model, mode, checked, "oracle inputs and API tests passed");
  }
}
