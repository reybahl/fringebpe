import itertools
from array import array

import tiktoken

from bench import corpora, speed
from check import NAMES, Lab
from study import model


def run(name):
    e = tiktoken.get_encoding(name)
    variants = ["lab", "WALK", "NO_TWO", "NO_RUN", "NO_GREEDY", "SCALAR"]
    labs = [Lab(name, "./" + k + ".so") for k in variants]
    _, p = model(name)
    pairs = array("I", itertools.chain.from_iterable(p))
    labs[1].set_walk(pairs, len(p))
    if name == NAMES[0]:
        print("name,corpus," + ",".join(variants))
    for key, s in corpora().items():
        b = s.encode()
        ref = e.encode_ordinary(s)
        row = []
        for lab in labs:
            assert lab.encode(b) == ref
            row.append(speed(lambda: lab.f(lab.ptr, b, len(b), None, 0, 0), len(b)))
        print(name, key, *row, sep=",", flush=True)


for name in NAMES:
    run(name)
