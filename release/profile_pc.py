import collections, subprocess, re, sys
from pathlib import Path
from workloads import pin

pin()
src = Path("bpe.c").read_text().splitlines()
print("model,corpus,samples,scanner_pct,trie_pct,compat_pct,emission_pct,other_pct")
for name in ("cl100k_base", "o200k_base"):
    for k in ("english", "code", "agent", "base64"):
        pc = collections.Counter(
            subprocess.check_output(
                ["/tmp/sample", name + ".tkb", "/tmp/corpus/" + k], text=True
            ).split()
        )
        frames = subprocess.check_output(
            ["addr2line", "-afiC", "-e", "/tmp/sample", *pc], text=True
        )
        rows = collections.Counter()
        for block in re.split(r"(?m)^0x", frames)[1:]:
            addr, *stack = block.splitlines()
            weight = pc[addr.lstrip("0")]
            part = "other"
            for func, file in zip(stack[::2], stack[1::2]):
                if "quicktok" in sys.argv:
                    if any(
                        f in func for f in ("is_valid_token_pair", "ivtp_", "pl_get")
                    ):
                        part = "compat"
                        break
                    if any(
                        f in func for f in ("next_match", "odd_lookup", "next_prefix")
                    ):
                        part = "trie"
                        break
                    if "pretok" in file or (
                        "quicktok.cpp:" in file
                        and 210 <= int(file.split(":")[-1].split()[0]) <= 388
                    ):
                        part = "scanner"
                        break
                    if "bpe.hpp:" in file:
                        num = int(file.split(":")[-1].split()[0])
                        if num in (270, 303):
                            part = "emission"
                        elif 255 <= num <= 305:
                            part = "other"
                        else:
                            continue
                        break
                    continue
                func = func.split(".")[0]
                if func in (
                    "compatible",
                    "longest",
                    "word",
                    "run",
                    "next_piece",
                    "ascii_piece",
                    "cls",
                    "contract",
                    "letters",
                ):
                    part = {"compatible": "compat", "longest": "trie"}.get(
                        func, "scanner"
                    )
                    break
                if "/bpe.c:" in file:
                    line = src[int(file.split(":")[-1].split()[0]) - 1]
                    if "out[" in line or "if (out)" in line:
                        part = "emission"
                        break
            rows[part] += weight
        n = sum(rows.values())
        assert n == sum(pc.values())
        print(
            name,
            k,
            n,
            *[
                round(100 * rows[a] / n, 2)
                for a in ("scanner", "trie", "compat", "emission", "other")
            ],
            sep=",",
            flush=True
        )
