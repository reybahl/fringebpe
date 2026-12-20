"""Paired, interleaved count-only trials. Independent warm models."""

import itertools
import random
from array import array
from pathlib import Path
from statistics import median
from time import perf_counter as clock

import tiktoken

from bench import corpora, qt
from check import NAMES, Lab
from study import model


def run(name):
    e = tiktoken.get_encoding(name)
    labs = [Lab(name, "./" + k + ".so") for k in ("lab", "WALK", "SCALAR")]
    _, p = model(name)
    pairs = array("I", itertools.chain.from_iterable(p))
    labs[1].set_walk(pairs, len(p))
    with qt(name) as (enc, cnt):
        rng = random.Random(32)
        data = corpora()
        data["english"] = Path("references/tiktoken/README.md").read_text() * 40
        for key, s in data.items():
            b = s.encode()
            n = len(b)
            ref = e.encode_ordinary(s)
            assert enc(b, True) == ref and cnt(b) == len(ref)
            for lab in labs:
                assert lab.encode(b) == ref
            functions = [lambda lab=lab: lab.f(lab.ptr, b, n, None, 0, 0) for lab in labs] + [
                lambda: cnt(b)
            ]
            order = list(range(len(functions)))
            k = []
            for f in functions:
                start = clock()
                for _ in range(3):
                    f()
                k.append(max(1, round(0.003 * 3 / (clock() - start))))
            trials = []
            for t in range(17):
                rng.shuffle(order)
                v = [0.0] * len(functions)
                for j in order:
                    f = functions[j]
                    start = clock()
                    for _ in range(k[j]):
                        f()
                    v[j] = n * k[j] / 1e6 / (clock() - start)
                trials.append(v)
                print(name, key, t, *[round(x, 2) for x in v], sep=",", file=log)
            ratios = sorted(x[0] / x[3] for x in trials)
            print(
                name,
                key,
                *[round(median(x), 2) for x in zip(*trials)],
                *[round(ratios[i], 3) for i in [1, 8, 15]],
                sep=",",
                flush=True,
            )


with open("trials.csv", "w") as log:
    print("model,corpus,trial,c,walk,scalar,quicktok", file=log)
    print("model,corpus,c,walk,scalar,quicktok,c_qt_lo,c_qt_median,c_qt_hi")
    for name in NAMES:
        run(name)
