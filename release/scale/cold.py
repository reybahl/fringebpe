"""Startup after importing one library. Include CPython list construction in first call."""

import resource
import sys
from pathlib import Path
from time import perf_counter_ns as clock

engine, name, trial = sys.argv[1:]
prompt = Path("references/agent.jsonl").read_text()
if engine == "tiktoken":
    import tiktoken

    def init():
        return tiktoken.get_encoding(name)
elif engine == "fringebpe":
    import fringebpe

    def init():
        return fringebpe.Encoder(Path(name + ".tkb").read_bytes())
else:
    raise ValueError(engine)


def peak():
    return resource.getrusage(resource.RUSAGE_SELF).ru_maxrss


base = peak()
t = clock()
enc = init()
u = clock()
ids = enc.encode_ordinary(prompt)
v = clock()
first_peak = peak()
cl = name.startswith("cl")
assert len(ids) == (34984 if cl else 35212)
del ids
text = Path("/corpus/agent").read_bytes().decode()
ids = enc.encode_ordinary(text)
assert len(ids) == (7349495 if cl else 7400013)
print("python_list", name, engine, trial, u - t, v - u, base, first_peak, peak(), sep=",")
