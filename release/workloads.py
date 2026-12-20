import hashlib
import json
import os
from pathlib import Path

import tiktoken

from bench import corpora


def pin():
    cpu = int(os.environ.get("CPU", "3"))
    os.sched_setaffinity(0, {cpu})
    assert os.sched_getaffinity(0) == {cpu}
    return cpu


def texts():
    c = corpora()
    c["english"] = Path("references/tiktoken/README.md").read_text() * 40
    c["prose"] = Path("release/alice.txt").read_text()
    return {
        k: c[k]
        for k in (
            "english",
            "code",
            "agent",
            "tool_jsonl",
            "min_json",
            "base64",
            "multilingual",
            "prose",
        )
    }


if __name__ == "__main__":
    from array import array

    root = Path("/tmp/corpus")
    root.mkdir(exist_ok=True)
    meta = {}
    for k, s in texts().items():
        b = s.encode()
        (root / k).write_bytes(b)
        meta[k] = [len(b), hashlib.sha256(b).hexdigest()]
        for name in ("cl100k_base", "o200k_base"):
            ids = tiktoken.get_encoding(name).encode_ordinary(s)
            (root / (name + "-" + k)).write_bytes(array("I", ids).tobytes())
    print(json.dumps(meta, indent=2))
