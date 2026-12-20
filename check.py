import ctypes as C
import itertools
import mmap
import os
import random
import sys
from pathlib import Path
from typing import Literal, overload

import tiktoken

NAMES = ["cl100k_base", "o200k_base"]
SPECIAL = [
    "<|endoftext|>",
    "<|endofprompt|>",
    "<|fim_prefix|>",
    "<|fim_middle|>",
    "<|fim_suffix|>",
]


class Lab:
    def __init__(self, name, path="./lab.so"):
        self.binding = None
        if os.getenv("TEST_CPYTHON"):
            import fringebpe

            self.binding = fringebpe.Encoder(Path(name + ".tkb").read_bytes())
        self.lib = C.CDLL(path)
        self.lib.tokenize.argtypes = [
            C.c_void_p,
            C.c_char_p,
            C.c_size_t,
            C.c_void_p,
            C.c_uint32,
            C.c_uint32,
        ]
        self.lib.tokenize.restype = C.c_size_t
        self.lib.raw_piece.argtypes = [C.c_void_p, C.c_char_p, C.c_size_t, C.c_void_p]
        self.lib.raw_piece.restype = C.c_size_t
        self.lib.pair_ok.argtypes = [C.c_void_p, C.c_uint32, C.c_uint32]
        with open(name + ".tkb", "rb") as f:
            self.mapping = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_COPY)
        self.ptr = C.addressof(C.c_char.from_buffer(self.mapping))
        self.f = self.lib.tokenize

    def set_walk(self, pairs, size: int) -> None:
        self.lib.set_walk.argtypes = [C.c_void_p, C.c_uint32]
        self.lib.set_walk.restype = None
        if pairs.itemsize != 4 or len(pairs) != 2 * size or size > 200000:
            raise ValueError("invalid walk table")
        self.lib.set_walk(pairs.buffer_info()[0], size)

    @overload
    def encode(
        self, b: bytes, raw: bool = False, allow: int = 0, deny: Literal[0] = 0
    ) -> list[int]: ...
    @overload
    def encode(
        self, b: bytes, raw: bool = False, allow: int = 0, deny: int = 0
    ) -> list[int] | None: ...

    def encode(
        self, b: bytes, raw: bool = False, allow: int = 0, deny: int = 0
    ) -> list[int] | None:
        out = (C.c_uint32 * len(b))()
        func = self.lib.raw_piece if raw else self.f
        args = [] if raw else [allow, deny]
        n = func(self.ptr, b, len(b), out, *args)
        assert n == func(self.ptr, b, len(b), None, *args)
        if self.binding is not None and not raw:
            s = b.decode()
            if n == C.c_size_t(-1).value:
                try:
                    self.binding.encode_masks(s, allow, deny)
                except ValueError:
                    pass
                else:
                    raise AssertionError("special was accepted")
            else:
                ids = (
                    self.binding.encode_masks(s, allow, deny)
                    if allow | deny
                    else self.binding.encode_ordinary(s)
                )
                assert type(ids) is list and ids == out[:n]
                if not (allow | deny):
                    assert self.binding.count_ordinary(s) == n
        if n == C.c_size_t(-1).value:
            assert deny and not raw
            return None
        assert n <= len(b)
        return out[:n]


def test(name):
    lab = Lab(name, os.getenv("LIB", "./lab.so"))
    e = tiktoken.get_encoding(name)
    raw = e._core_bpe.encode_single_piece
    rng = random.Random(20261220)
    vocab = list(e._mergeable_ranks)
    count = 0

    def check(b):
        nonlocal count
        v = lab.encode(b, True)
        ref = raw(b)
        assert v == ref, (name, b[:100], v[:40], ref[:40])
        count += 1

    for b in vocab:
        check(b)
    for _ in range(50000):
        a, b = rng.choices(vocab, k=2)
        check(a + b)
        assert lab.lib.pair_ok(lab.ptr, e._mergeable_ranks[a], e._mergeable_ranks[b]) == (
            raw(a + b) == [e._mergeable_ranks[a], e._mergeable_ranks[b]]
        )
    for _ in range(5000):
        check(rng.randbytes(rng.randrange(1, 512)))
    for c in range(256):
        for k in (127, 128, 129, 511, 512, 513, 777, 4097):
            check(bytes([c]) * k)
    print(name, "raw", count, flush=True)
    count = 0

    def normal(s, allow=0, deny=0):
        nonlocal count
        v = lab.encode(s.encode(), False, allow, deny)
        if allow | deny:

            def sets(mask: int) -> set[str]:
                return {
                    t for i, t in enumerate(SPECIAL) if mask >> i & 1 and t in e.special_tokens_set
                }

            try:
                ref = e.encode(s, allowed_special=sets(allow), disallowed_special=sets(deny))
            except ValueError:
                ref = None
        else:
            ref = e.encode_ordinary(s)
        assert ref == v, (name, s[:220], ref and ref[:60], v and v[:60])
        count += 1

    atoms = list("Aa3'\t\r\n _/字\u0301\u00a0ſ🙂")
    for length in range(1, 5):
        for x in itertools.product(atoms, repeat=length):
            normal("".join(x))
    for a in SPECIAL:
        for b in ("", " A", "\r\n   ", "<|fim_prefix|>", "\u0301A", "a\0"):
            for i in range(32):
                normal(b + a + b, i, 31 ^ i)
    for a in (
        "a",
        " ",
        "-",
        "🙂",
        "\n",
        "\u0301",
        "4",
        "abc123",
        "𐐀",
        "中AA",
        "\r\n  ",
    ):
        for n in (15, 16, 17, 31, 32, 33, 99, 100, 101, 511, 512, 513, 2049):
            normal(a * n)
    atoms += [
        "👩🏽‍💻",
        "",
        "🇮🇳",
        "العَرَبِيَّة",
        "٥",
        "Ⅷ",
        "¼",
        "\u0085",
        "x'ſ",
        "'LL",
        "'Re",
        "\0",
        "\U0001c89a",
        "\U0001e5d0",
        "\u1c89",
        "\u2028",
        "\u200d",
        "\U0010ffff",
    ]
    for _ in range(25000):
        s = "".join(rng.choices(atoms, k=rng.randrange(80)))
        normal(s)
        if rng.random() < 0.15:
            c = rng.randrange(0x110000)
            if not 0xD800 <= c <= 0xDFFF:
                normal(s + chr(c) + "a")
    if "--unicode" in sys.argv:
        for i in range(0, 0x110000, 256):
            if 0xD800 <= i <= 0xDFFF:
                continue
            for context in ("a{}A", " {}9", "\n{} ", "x'{}b"):
                normal("|".join(context.format(chr(k)) for k in range(i, i + 256)))
    print(name, "whole inputs", count, flush=True)


if __name__ == "__main__":
    for name in NAMES:
        test(name)
