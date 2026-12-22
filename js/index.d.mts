export type EncodingName = "cl100k_base" | "o200k_base";
export type Backend = "native" | "wasm";
export interface Counter {
  append(chunk: string): number;
  count(): number;
  reset(): void;
}
export interface Encoding {
  readonly name: EncodingName;
  readonly backend: Backend;
  encode(text: string, allow?: number, deny?: number): number[];
  encodeUint32(text: string, allow?: number, deny?: number): Uint32Array;
  /** Supply at least one slot per UTF-8 byte. Only the returned prefix is defined. */
  encodeInto(text: string, target: Uint32Array, allow?: number, deny?: number): number;
  count(text: string, allow?: number, deny?: number): number;
  createCounter(allow?: number, deny?: number): Counter;
}
export function getEncoding(name: EncodingName, backend?: Backend | "auto"): Encoding;
