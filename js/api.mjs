export const hashes = Object.freeze({
  cl100k_base: "58cc0596477cca84651b239a613a07d782be36da0b0585a05d9294cdc0063f5c",
  o200k_base: "3fe1635636557bc0c6bab2d069d8390bdeabd819a238995b7957aa93a5853bb7",
});

export function validateName(name) {
  if (typeof name !== "string" || !Object.hasOwn(hashes, name))
    throw new RangeError("Expected cl100k_base or o200k_base");
}

// Older Bun versions can silently discard a trailing unpaired high surrogate
// in both Node-API and TextEncoder.encodeInto. Match the Web UTF-8 conversion.
// In append(), keep the original trailing unit in case its mate arrives later.
const utf8Input = typeof Bun === "undefined" ? (text) => text : (text) => text.toWellFormed();

function check(text, allow, deny) {
  if (typeof text !== "string") throw new TypeError("Expected a string");
  for (const mask of [allow, deny]) {
    if (!Number.isInteger(mask) || mask < 0 || mask > 31)
      throw new RangeError("Special token masks must be integers from 0 to 31");
  }
}

// A predictable conversion for every library in the number[] benchmark.
export function toArray(ids) {
  if (Array.isArray(ids)) return ids;
  // oxlint-disable-next-line unicorn/no-new-array -- Preallocate the output length before filling it.
  const result = new Array(ids.length);
  for (let i = 0; i < ids.length; ++i) result[i] = ids[i];
  return result;
}

export function encoder(name, backend, core) {
  function encodeUint32(text, allow = 0, deny = 0) {
    check(text, allow, deny);
    return core.ids(utf8Input(text), allow, deny);
  }

  return Object.freeze({
    name,
    backend,
    encodeUint32,
    encode(text, allow = 0, deny = 0) {
      return toArray(encodeUint32(text, allow, deny));
    },
    count(text, allow = 0, deny = 0) {
      check(text, allow, deny);
      return core.count(utf8Input(text), allow, deny);
    },
    encodeInto(text, target, allow = 0, deny = 0) {
      check(text, allow, deny);
      if (!(target instanceof Uint32Array)) throw new TypeError("Expected Uint32Array");
      return core.into(utf8Input(text), allow, deny, target);
    },
    createCounter(allow = 0, deny = 0) {
      check("", allow, deny);
      let pending = "",
        committed = 0,
        total = 0;
      return Object.freeze({
        append(chunk) {
          if (typeof chunk !== "string") throw new TypeError("Expected a string");
          const text = pending + chunk;
          const [n, saved, rest] = core.checkpoint(utf8Input(text), allow, deny);
          // A JS chunk may end halfway through a surrogate pair. Keep the original
          // high surrogate in the uncommitted tail so an append can complete it.
          const c = text.charCodeAt(text.length - 1);
          pending = c >= 0xd800 && c <= 0xdbff ? rest.slice(0, -1) + text.at(-1) : rest;
          total = committed + n;
          committed += saved;
          return total;
        },
        count: () => total,
        reset() {
          pending = "";
          committed = total = 0;
        },
      });
    },
  });
}
