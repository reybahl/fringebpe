import type { Encoding, EncodingName } from "./index.mjs";
export function loadEncoding(name: EncodingName, baseURL?: URL | string): Promise<Encoding>;
