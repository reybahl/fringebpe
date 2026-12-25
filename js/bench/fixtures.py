"""Official Python tiktoken oracle. Fixtures stay local and never enter the npm package."""

import hashlib
import json
import random
import struct
import sys
from array import array
from pathlib import Path

import tiktoken

corpus, out = map(Path, sys.argv[1:3])
assert sys.byteorder == "little" and tiktoken.__version__ == "0.14.0"
out.mkdir(exist_ok=True, parents=True)
manifest = json.loads(Path("benchmarks/scale/manifest.json").read_text())


def emit(key, texts, enc):
    count = 0
    with (out / f"{enc.name}-{key}").open("wb") as f:
        for text in texts:
            b = text.encode()
            ids = array("I", enc.encode_ordinary(text))
            f.write(struct.pack("<II", len(b), len(ids)))
            f.write(b)
            f.write(bytes(-len(b) % 4))
            f.write(ids.tobytes())
            count += 1
    print(enc.name, key, count, flush=True)


def fuzz():
    rng = random.Random(22122026)
    atoms = list("aAB89/' _!\t\r\n\x00é字🙂٣¼ſ\u0301\u200d\ufeff") + [
        "👩🏽‍💻",
        "🇮🇳",
        "العَرَبِيَّة",
        "<|endoftext|>",
        "<|fim_middle|>",
        "abcde",
        "we'ſ",
        "中AV",
    ]
    for unit in atoms:
        for n in (0, 1, 3, 15, 16, 17, 31, 32, 33, 99, 100, 127, 128, 129, 511, 512, 513, 4096):
            yield unit * n
    for _ in range(5000):
        yield "".join(rng.choices(atoms, k=rng.randrange(100)))


for model in ("cl100k_base", "o200k_base"):
    ref = tiktoken.get_encoding(model)
    emit("fuzz", fuzz(), ref)
    if "--smoke" in sys.argv:
        continue
    for key, info in manifest.items():
        b = (corpus / key).read_bytes()
        assert hashlib.sha256(b).hexdigest() == info["sha256"]
        s = b.decode()
        emit(key, (s[i * len(s) // 32 : (i + 1) * len(s) // 32] for i in range(32)), ref)
    raw = (corpus / "agent").read_bytes()
    marks = list(map(int, (corpus / "offsets").read_text().split()))
    docs = [raw[a : b - 2] for a, b in zip(marks, marks[1:])]
    assert len(docs) == 249
    emit("sessions", (d.decode() for d in docs), ref)
    rng = random.Random(75319)
    for size in [16, 64, 256, 1024, 4096, 16384]:

        def snippets(width):
            for doc in docs:
                start = rng.randrange(len(doc) - width + 1)
                yield doc[start : start + width].decode("utf8", "ignore")

        emit(f"req{size}", snippets(size), ref)
    ids = ref.encode_ordinary(raw[:900000].decode("utf8", "ignore"))

    def prefix(k):
        return ref.decode_bytes(ids[:k]).decode("utf8", "ignore")

    cases = []
    for step in (50, 200, 500):
        base = prefix(100000)
        initial = len(ref.encode_ordinary(base))
        chunks = []
        old = base
        for i in range(1, 33):
            current = prefix(100000 + i * step)
            assert current.startswith(old)
            chunks.append([current[len(old) :], len(ref.encode_ordinary(current))])
            old = current
        cases.append(dict(base=base, initial=initial, chunks=chunks, step=step))
    (out / (model + "-append.json")).write_text(json.dumps(cases))
