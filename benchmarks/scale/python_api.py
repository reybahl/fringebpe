"""Matched list[int] batches. Each large corpus is covered once in 32 distinct windows."""

import csv
import gc
import json
import random
import sys
import time
from pathlib import Path

import rs_bpe
import tiktoken
import tokendagger

import fringebpe

root = Path("/corpus")
rng = random.Random(22037)
writer = csv.writer(sys.stdout)
writer.writerow("model corpus sample position engine bytes tokens wall_ns reps exact".split())


def cases():
    for key in json.loads(Path("benchmarks/scale/manifest.json").read_text()):
        s = (root / key).read_bytes().decode()
        for i in range(32):
            yield key, i, s[i * len(s) // 32 : (i + 1) * len(s) // 32], 1
    raw = (root / "agent").read_bytes()
    marks = list(map(int, (root / "offsets").read_text().split()))
    for size in [16, 64, 256, 1024, 4096, 16384]:
        for i, (a, b) in enumerate(zip(marks, marks[1:])):
            if b - a - 2 < size:
                continue
            start = rng.randrange(a, b - size - 1)
            text = raw[start : start + size].decode("utf8", "ignore")
            yield f"request_{size}", i, text, max(1, 8192 // size)


def run(model):
    e = tiktoken.get_encoding(model)
    td = tokendagger.Tokenizer(
        name=model,
        pat_str=e._pat_str,
        mergeable_ranks=e._mergeable_ranks,
        special_tokens=e._special_tokens,
    )
    lab = fringebpe.Encoder(Path(model + ".tkb").read_bytes())
    funcs = {
        "fringebpe": lab.encode_ordinary,
        "tiktoken": e.encode_ordinary,
        "rs-bpe": getattr(rs_bpe.openai, model)().encode,
        "TokenDagger": td.encode_ordinary,
    }
    order = list(funcs)
    for key, i, s, reps in cases():
        if i == 0:
            print(model, key, file=sys.stderr)
        if i % 4 == 0:
            rng.shuffle(order)
        expected = e.encode_ordinary(s)
        size = len(s.encode())
        for pos, engine in enumerate(order):
            fn = funcs[engine]
            try:
                got = fn(s)
                exact = type(got) is list and got == expected
                del got
            except Exception:
                exact = False
            if engine in ("fringebpe", "tiktoken") and not exact:
                raise ValueError((model, key, i, engine))
            elapsed = 0
            if exact:
                start = time.perf_counter_ns()
                for _ in range(reps):
                    fn(s)
                elapsed = time.perf_counter_ns() - start
            writer.writerow(
                [model, key, i, pos, engine, size, len(expected), elapsed, reps, int(exact)]
            )
        order = order[1:] + order[:1]


for model in ["cl100k_base", "o200k_base"]:
    gc.collect()
    gc.disable()
    run(model)
    gc.enable()
