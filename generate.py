"""Offline generator. Only generated .tkb files are needed at runtime."""

import array
import base64
import hashlib
import struct
import sys
from pathlib import Path

import tiktoken
import unicodedata2 as ud

from geometry import build


def classify(c):
    k = ud.category(chr(c))
    ws = c in range(9, 14) or c == 133 or k[0] == "Z"
    return (
        (k[0] == "L")
        | ((k[0] == "N") << 1)
        | (ws << 2)
        | ((k in ("Lu", "Lt", "Lm", "Lo") or k[0] == "M") << 3)
        | ((k in ("Ll", "Lm", "Lo") or k[0] == "M") << 4)
        | ((c in (10, 13)) << 5)
    )


def unicode():
    assert ud.unidata_version == "16.0.0"
    pages = {}
    ids = []
    for i in range(0, 0x110000, 256):
        page = bytes(map(classify, range(i, i + 256)))
        ids.append(pages.setdefault(page, len(pages)))
    print("unicode pages", len(pages))
    return array.array("H", ids).tobytes(), b"".join(pages)


def tiles(spans):
    # Hash-cons blocks of the truth table bottom-up. 16-bit column space.
    masks = {}
    mid = {}
    hi = {}
    rows = []
    for iv in spans:
        raw = bytearray(8192)
        for a, b in zip(iv[::2], iv[1::2]):
            lo = a >> 3
            end = (b - 1) >> 3
            if lo == end:
                raw[lo] |= ((1 << (b - a)) - 1) << (a & 7)
            else:
                raw[lo] |= 255 << (a & 7) & 255
                raw[lo + 1 : end] = b"\xff" * (end - lo - 1)
                raw[end] |= (1 << (((b - 1) & 7) + 1)) - 1

        def intern(blob, size, d):
            return [d.setdefault(blob[i : i + size], len(d)) for i in range(0, len(blob), size)]

        v = intern(bytes(raw), 8, masks)
        w = intern(struct.pack("<1024I", *v), 64, mid)
        rows.extend(intern(struct.pack("<64I", *w), 64, hi))
    print("tiles", len(masks), len(mid), len(hi), max(rows), flush=True)

    def pack(d):
        indices = array.array("I", b"".join(d))
        if max(indices) < 65536:
            return array.array("H", indices).tobytes()
        return indices.tobytes()

    return array.array("I", rows).tobytes(), pack(hi), pack(mid), b"".join(masks)


def trie(tok):
    # unique bases, occupied edge checked by low input byte, inherited best id
    children = [{}]
    best = [None]
    for i, t in sorted(enumerate(tok), key=lambda x: len(x[1])):
        u = 0
        for c in t:
            if c not in children[u]:
                children[u][c] = len(children)
                children.append({})
                best.append(best[u])
            u = children[u][c]
        best[u] = i
    prev = [0] * len(tok)
    for i, t in enumerate(tok):
        u = 0
        for c in t[:-1]:
            u = children[u][c]
        prev[i] = best[u] or 0
    # Keep a moving cursor per degree to bound construction time.
    base = [0] * len(children)
    used = set()
    occupied = set()
    cursors = {}
    for u in sorted(range(len(children)), key=lambda i: -len(children[i])):
        ch = children[u]
        if not ch:
            break
        d = min(len(ch), 8)
        start = cursors.get(d, 1)
        j = start
        while j in used or any(j + c in occupied for c in ch):
            j += 1
        cursors[d] = j + 1
        used.add(j)
        base[u] = j
        occupied.update(j + c for c in ch)
    assert max(used) < 1 << 24
    out = bytearray((max(used) + 256) * 8)
    for u, ch in enumerate(children):
        for c, v in ch.items():
            struct.pack_into(
                "<II",
                out,
                8 * (base[u] + c),
                (base[v] << 8) | c,
                (len(tok[best[v]]) << 24) | (best[v] + 1),
            )
    print("trie", len(children), len(out) // 8, flush=True)
    fast = bytearray(65536 * 8)
    for c, u in children[0].items():
        for d in range(256):
            v = children[u].get(d)
            info = (
                (base[v] << 8, (len(tok[best[v]]) << 24) | (best[v] + 1))
                if v is not None
                else (0, (1 << 24) | (best[u] + 1))
            )
            struct.pack_into("<II", fast, 8 * (256 * c + d), *info)
    out.extend(bytes(-len(out) % 128))
    out.extend(fast)
    return base[0], out, prev


def make(name, uc):
    tok, p, x, y, spans = build(name)
    # These are format constraints shared with the C suffix DP and tile reader.
    if max(map(len, tok)) > 128 or max(x + y) >= 65536:
        raise ValueError("vocabulary does not fit TKB2")
    root, edges, prev = trie(tok)
    meta = b"".join(
        struct.pack("<HHI", x[i], y[i], (len(t) << 24) | prev[i]) for i, t in enumerate(tok)
    )
    e = tiktoken.get_encoding(name)
    runs = array.array(
        "I", [e._core_bpe.encode_single_piece(bytes([c]) * 1024)[0] for c in range(256)]
    )
    data = bytearray(128)
    offsets = []
    top, hi, mid, masks = tiles(spans)
    if (
        len(masks) // 8 > 65536
        or len(mid) % 32
        or len(hi) != (64 if name[0] == "o" else 32) * (max(array.array("I", top)) + 1)
    ):
        raise ValueError("incompatible TKB2 radix widths")
    for section in (edges, meta, top, hi, mid, masks, *uc, runs.tobytes()):
        data.extend(bytes(-len(data) % 128))
        offsets.append(len(data))
        data.extend(section)
        print(len(section), end=" ")
    print(name, "total", len(data))
    path = Path("references", name + ".tiktoken")
    assert {
        base64.b64decode(a): int(b)
        for a, b in (line.split() for line in path.read_bytes().splitlines())
    } == e._mergeable_ranks
    struct.pack_into(
        "<4s15I32s",
        data,
        0,
        b"TKB2",
        2,
        len(data),
        len(tok),
        int(name[0] == "o"),
        root,
        len(spans),
        *offsets,
        hashlib.sha256(path.read_bytes()).digest(),
    )
    Path(name + ".tkb").write_bytes(data)


if __name__ == "__main__":
    assert sys.byteorder == "little" and tiktoken.__version__ == "0.14.0"
    uc = unicode()
    for name in ("cl100k_base", "o200k_base"):
        make(name, uc)
