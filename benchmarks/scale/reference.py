import hashlib
import json
from array import array
from pathlib import Path

import tiktoken

root = Path("/corpus")
for key, details in json.loads(Path("benchmarks/scale/manifest.json").read_text()).items():
    b = (root / key).read_bytes()
    assert hashlib.sha256(b).hexdigest() == details["sha256"]
    for name in ["cl100k_base", "o200k_base"]:
        ids = array("I", tiktoken.get_encoding(name).encode_ordinary(b.decode()))
        (root / (name + "-" + key)).write_bytes(ids.tobytes())
        print(name, key, len(b), len(ids))
        if key == "agent":
            offsets = list(map(int, (root / "offsets").read_text().split()))
            with (root / (name + "-sessions")).open("wb") as f:
                for i, j in zip(offsets, offsets[1:]):
                    sub = array(
                        "I", tiktoken.get_encoding(name).encode_ordinary(b[i : j - 2].decode())
                    )
                    f.write(array("I", [len(sub)]).tobytes())
                    f.write(sub.tobytes())
