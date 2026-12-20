import csv
import gc
import random
import resource
import sys
import time
from pathlib import Path

import rs_bpe
import tiktoken
import tokendagger
from workloads import pin, texts

import fringebpe

cpu = pin()
rng = random.Random(22120)
writer = csv.writer(sys.stdout)
writer.writerow(
    "model corpus trial order engine bytes ids reps wall_ns cpu_ns involuntary cpu".split()
)


def run(fn, text, n):
    switches = resource.getrusage(resource.RUSAGE_THREAD).ru_nivcsw
    t0 = time.thread_time_ns()
    w = time.perf_counter_ns()
    for _ in range(n):
        fn(text)  # Drop the fresh list here, including its integer references.
    wall = time.perf_counter_ns() - w
    elapsed = time.thread_time_ns() - t0
    return (
        wall,
        elapsed,
        resource.getrusage(resource.RUSAGE_THREAD).ru_nivcsw - switches,
    )


for name in ("cl100k_base", "o200k_base"):
    ref = tiktoken.get_encoding(name)
    dag = tokendagger.Tokenizer(
        name=name,
        pat_str=ref._pat_str,
        mergeable_ranks=ref._mergeable_ranks,
        special_tokens=ref._special_tokens,
    )
    rs = getattr(rs_bpe.openai, name)()
    lab = fringebpe.Encoder(Path(name + ".tkb").read_bytes())
    funcs = {
        "tiktoken": ref.encode_ordinary,
        "TokenDagger": dag.encode_ordinary,
        "rs-bpe": rs.encode,
        "fringebpe": lab.encode_ordinary,
    }
    for key, s in texts().items():
        expected = ref.encode_ordinary(s)
        reps = {}
        for engine, fn in funcs.items():
            result = fn(s)
            assert (
                type(result) is list and all(type(v) is int for v in result) and result == expected
            ), (name, key, engine)
            assert fn(s) is not result
            reps[engine] = max(1, round(10000000 / (run(fn, s, 3)[0] / 3)))
        size = len(s.encode())
        gc.collect()
        gc.disable()
        # Eight randomized Latin squares balance each engine over the four positions.
        orders = []
        for _ in range(8):
            engines = list(funcs)
            rng.shuffle(engines)
            orders.extend(engines[i:] + engines[:i] for i in range(4))
        rng.shuffle(orders)
        for t, order in enumerate(orders):
            for pos, engine in enumerate(order):
                fn = funcs[engine]
                fn(s)
                writer.writerow(
                    [
                        name,
                        key,
                        t,
                        pos,
                        engine,
                        size,
                        len(expected),
                        reps[engine],
                        *run(fn, s, reps[engine]),
                        cpu,
                    ]
                )
        gc.enable()
        assert pin() == cpu
