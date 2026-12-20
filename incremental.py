import ctypes as C
import mmap
import random
from pathlib import Path
from statistics import median
from time import perf_counter_ns as tick

import tiktoken

from check import NAMES, SPECIAL, Lab


def micros(fn, n):
    times = []
    for _i in range(11):
        start = tick()
        for _j in range(n):
            fn()
        times.append((tick() - start) / n / 1000)
    return round(median(times), 2)


def mapping(name):
    trials = []
    for _i in range(301):
        t = tick()
        with open(name + ".tkb", "rb") as stream:
            m = mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ)
            assert m[:4] == b"TKB2" and int.from_bytes(m[8:12], "little") == len(m)
        trials.append((tick() - t) / 1000)
        m.close()
    print(
        name,
        "warm open+map+header us p50,p95",
        round(median(trials), 2),
        round(sorted(trials)[285], 2),
    )


def run(name):
    e = tiktoken.get_encoding(name)
    lab = Lab(name)
    adv = lab.lib.advance
    adv.argtypes = [
        C.c_void_p,
        C.c_char_p,
        C.c_size_t,
        C.c_uint32,
        C.c_uint32,
        C.c_void_p,
        C.c_void_p,
    ]
    adv.restype = C.c_size_t
    cut, pre = C.c_size_t(), C.c_size_t()

    def update(b, allow=0):
        return adv(lab.ptr, b, len(b), allow, 0, C.byref(cut), C.byref(pre))

    rng = random.Random(456)
    for _ in range(2500):
        s = ""
        off = 0
        total = 0
        for _j in range(6):
            s += "".join(
                rng.choices(
                    list("aA字1٣\t\n\r /'\u0301\u2028~") + SPECIAL + ["<|endof", "text|>"],
                    k=rng.randrange(1, 14),
                )
            )
            b = s.encode()
            n = update(b[off:], 31)
            ref = e.encode(s, allowed_special="all")
            assert total + n == len(ref), (s, off, pre.value)
            off += cut.value
            total += pre.value
            assert lab.encode(b[:off], allow=31) + lab.encode(b[off:], allow=31) == ref
    print(name, "15000 streaming updates OK")
    s = (Path("references/agent.jsonl").read_text() + "\n") * 4
    ids = e.encode_ordinary(s)

    def prefix(k):
        return e.decode_bytes(ids[:k]).decode(errors="ignore").encode()

    old = prefix(100000)
    initial = update(old)
    off = cut.value
    committed = pre.value
    assert initial == len(e.encode_ordinary(old.decode()))
    print("initial count,bytes,replayed bytes", initial, len(old), len(old) - off)
    for k in (50, 200, 500):
        b = prefix(100000 + k)
        assert b.startswith(old)
        tail = b[off:]
        ref = e.encode_ordinary(b.decode())
        assert len(ref) == committed + update(tail)
        assert lab.encode(b[:off]) + lab.encode(tail) == ref
        inc = micros(lambda: update(tail), 1000)
        full = micros(lambda: lab.f(lab.ptr, b, len(b), None, 0, 0), 10)
        print(
            name,
            "delta tokens,delta bytes,incremental us,full us,speedup",
            len(ref) - initial,
            len(b) - len(old),
            inc,
            full,
            round(full / inc, 1),
        )


for name in NAMES:
    mapping(name)
    run(name)
