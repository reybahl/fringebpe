"""Build the quicktok-sized samples and a task-distinct SWE-smith corpus."""

import gzip
import hashlib
import io
import json
import random
import sys
from collections import defaultdict
from pathlib import Path

import pyarrow.parquet as pq  # ty: ignore[import-not-found]
import zstandard  # ty: ignore[import-not-found]

root = Path(sys.argv[1])
out = root / "corpus"
out.mkdir(exist_ok=True)
meta = {}


def documents(name):
    with (root / (name + ".raw")).open("rb") as src:
        if name == "pile":
            with zstandard.ZstdDecompressor().stream_reader(src) as z:
                for line in io.BufferedReader(z):
                    yield json.loads(line)["text"]
        elif name == "code":
            with gzip.open(src) as f:
                for line in f:
                    yield json.loads(line)["content"]
        else:
            with gzip.open(src) as f:
                for line in f:
                    if not line.startswith(b"WARC/"):
                        continue
                    headers = {}
                    for field in f:
                        if not field.strip():
                            break
                        key, value = field.split(b":", 1)
                        headers[key.lower()] = value.strip()
                    payload = f.read(int(headers[b"content-length"]))
                    if headers[b"warc-type"] == b"conversion":
                        yield payload.decode("utf8", "ignore")


def agents():
    table = pq.read_table(root / "swe.parquet", columns=["instance_id", "messages"])
    order = list(range(table.num_rows))
    random.Random(22120).shuffle(order)
    groups = defaultdict(list)
    seen = set()
    for i in order:
        task = table["instance_id"][i].as_py()
        if task not in seen:
            seen.add(task)
            groups[task.split(".")[0]].append(i)
    while groups:
        for repo in list(groups):
            i = groups[repo].pop()
            if not groups[repo]:
                del groups[repo]
            yield repo, table["messages"][i].as_py()


def build(name):
    seen = set()
    repos = set()
    offsets = [0]
    stream = agents() if name == "agent" else (("", x) for x in documents(name))
    with (out / name).open("wb") as f:
        for repo, text in stream:
            b = text.encode()
            h = hashlib.sha256(b).digest()
            if name == "agent":
                if h in seen:
                    continue
                repos.add(repo)
            seen.add(h)
            f.write(b + b"\n\n")
            offsets.append(f.tell())
            if f.tell() >= 25_000_000 and (name != "agent" or len(seen) >= 100):
                break
    assert offsets[-1] >= 25_000_000
    meta[name] = dict(
        size=offsets[-1],
        docs=len(offsets) - 1,
        distinct=len(seen),
        sha256=hashlib.sha256((out / name).read_bytes()).hexdigest(),
    )
    if repos:
        meta[name]["repositories"] = len(repos)
        (out / "offsets").write_text(" ".join(map(str, offsets)))
    print(name, meta[name])


for kind in ["agent", "code", "pile", "crawl"]:
    build(kind)
(out / "manifest.json").write_text(json.dumps(meta, indent=2) + "\n")
