import { toArray } from "../api.mjs";

export function* parse(data) {
  const decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  let pos = 0;
  while (pos < data.length) {
    const size = view.getUint32(pos, true),
      n = view.getUint32(pos + 4, true);
    pos += 8;
    const text = decoder.decode(data.subarray(pos, pos + size));
    pos += Math.ceil(size / 4) * 4;
    if (pos + n * 4 > data.length) throw Error("truncated fixture");
    const ids = new Uint32Array(data.buffer, data.byteOffset + pos, n);
    pos += n * 4;
    yield { text, ids, size };
  }
}

export function matches(got, ref) {
  if (got.length !== ref.length) return false;
  for (let i = 0; i < got.length; i++) if (got[i] !== ref[i]) return false;
  return true;
}

export function methods(name, lib) {
  const ordinary = { disallowedSpecial: new Set() };
  switch (name) {
    case "js-tiktoken":
      return { array: (s) => lib.encode(s, [], []) };
    case "tiktoken":
      return {
        array: (s) => toArray(lib.encode_ordinary(s)),
        typed: (s) => lib.encode_ordinary(s),
      };
    case "gpt-tokenizer":
      return {
        array: (s) => lib.encode(s, ordinary),
        count: (s) => lib.countTokens(s, ordinary),
        counter: () => lib.createIncrementalCounter(ordinary),
      };
    default:
      return {
        array: lib.encode,
        typed: lib.encodeUint32,
        count: lib.count,
        into: lib.encodeInto,
        counter: lib.createCounter,
      };
  }
}

export function shuffle(values, seed = 22121) {
  const a = values.slice();
  for (let i = a.length - 1; i > 0; i--) {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    const j = seed % (i + 1);
    [a[i], a[j]] = [a[j], a[i]];
  }
  return a;
}

// Rotate first position across matched inputs. Time one implementation at a
// time. Validate the returned output after the timer, including every ID.
export function bench(records, engines, emit, key, sessionRounds = 1) {
  const target = new Uint32Array(2 ** 21);
  const small = key.startsWith("req");
  const modes = ["array", "typed", "count", "into"];
  let i = 0;
  for (const { text, ids, size } of records) {
    const reps = small ? Math.max(1, Math.floor(2048 / size)) : 1;
    const rounds = key === "sessions" ? sessionRounds : 1;
    for (let trial = 0; trial < rounds; trial++) {
      for (const mode of shuffle(modes, i * 117 + trial)) {
        const names = Object.keys(engines).filter((n) => engines[n][mode]);
        const order = shuffle(names, 873 + 47 * Math.floor((i * rounds + trial) / names.length));
        for (let j = 0; j < order.length; j++) {
          const name = order[(j + i * rounds + trial) % order.length];
          const fn = engines[name][mode];
          let got,
            elapsed,
            exact = false,
            error = "";
          try {
            const t = performance.now();
            if (mode === "into") {
              for (let r = 0; r < reps; r++) got = fn(text, target);
            } else {
              for (let r = 0; r < reps; r++) got = fn(text);
            }
            elapsed = Math.round((performance.now() - t) * 1e6);
            exact =
              mode === "count"
                ? got === ids.length
                : mode === "into"
                  ? got === ids.length && matches(target.subarray(0, got), ids)
                  : (mode === "typed" ? got instanceof Uint32Array : Array.isArray(got)) &&
                    matches(got, ids);
            if (!exact) error = "mismatch";
          } catch (e) {
            error = e.name;
          }
          if (!exact && (name === "native" || name === "wasm"))
            throw Error([key, i, mode, name, error].join("/"));
          emit(
            [key, i, trial, mode, name, size, ids.length, reps, exact ? elapsed : 0, error].join(
              ",",
            ),
          );
          got = null;
        }
      }
    }
    i++;
  }
}
