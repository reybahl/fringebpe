from check import *
from statistics import median
from time import perf_counter as clock
import json, base64, rs_bpe, tokendagger, platform


def corpora():
    root = Path("references/tiktoken")
    code = "\n".join(
        p.read_text()
        for p in sorted(root.rglob("*"))
        if p.suffix in (".py", ".rs") and ".git" not in p.parts
    )
    records = [
        {
            "role": "tool",
            "tool_call_id": f"call_{i:05d}",
            "content": {
                "file": "src/lib.rs",
                "line": i * 12,
                "output": "\n".join(code.splitlines()[12 * i : 12 * i + 12]),
            },
        }
        for i in range(len(code.splitlines()) // 12)
    ]
    trace = "\n".join(json.dumps(r, separators=(",", ":")) for r in records)
    rng = random.Random(42)
    return dict(
        agent=Path("references/agent.jsonl").read_text(),
        code=code,
        tool_jsonl=trace,
        min_json=json.dumps(records, separators=(",", ":")),
        base64=base64.b64encode(rng.randbytes(98304)).decode(),
        multilingual=(
            "日本語を話します。你好世界！ الْعَرَبِيَّةُ ١٢٣٤٥ علی 🚴🏽‍♀️ 👩‍💻 🇯🇵\n"
            * 1500
        ),
        single_word="".join(rng.choices("abcdefghijklmnopqrstuvwxyz", k=65536)),
        hyphen="-" * 65536,
        spaces=" " * 65536,
    )


def qt(name):
    q = C.CDLL(
        "references/quicktok/build/libquicktok."
        + ("dylib" if platform.system() == "Darwin" else "so")
    )
    q.qt_load_dir.argtypes = [C.c_char_p, C.c_char_p, P, Z]
    q.qt_load_dir.restype = P
    err = C.create_string_buffer(512)
    ptr = q.qt_load_dir(b"references/quicktok/data", name.encode(), err, 512)
    assert ptr, err.value
    q.qt_count.argtypes = [P, C.c_char_p, Z]
    q.qt_count.restype = Z
    q.qt_encode.argtypes = [P, C.c_char_p, Z, P, P]
    q.qt_ids_free.argtypes = [P]

    def encode(b, check=False):
        ids = C.POINTER(I)()
        k = Z()
        assert q.qt_encode(ptr, b, len(b), C.byref(ids), C.byref(k)) == 0
        result = ids[: k.value] if check else k.value
        q.qt_ids_free(ids)
        return result

    return encode, lambda b: q.qt_count(ptr, b, len(b))


def speed(fn, n):
    t = clock()
    fn()
    dt = clock() - t
    k = min(5000, max(1, round(0.005 / dt)))
    times = []
    for _ in range(7):
        t = clock()
        for i in range(k):
            fn()
        times.append((clock() - t) / k)
    return round(n / median(times) / 1e6, 2)


def bench(name):
    e = tiktoken.get_encoding(name)
    lab = Lab(name, os.getenv("LIB", "./lab.so"))
    rs = getattr(rs_bpe.openai, name)()
    td = tokendagger.Tokenizer(
        name=e.name,
        pat_str=e._pat_str,
        mergeable_ranks=e._mergeable_ranks,
        special_tokens=e._special_tokens,
    )
    enc, cnt = qt(name)
    if name == NAMES[0]:
        print("model,corpus,bytes,tokens,tiktoken_list,dagger_list,rs_list,rs_count,qt_ids,qt_count,c_ids,c_count")
    for key, s in corpora().items():
        b = s.encode()
        n = len(b)
        out = (I * n)()
        ref = e.encode_ordinary(s)
        assert lab.encode(b) == ref

        def timed(fn, expected):
            try:
                if fn() != expected:
                    return "mismatch"
                return speed(fn, n)
            except Exception as exc:
                return type(exc).__name__

        qok = enc(b, True) == ref
        print(
            name,
            key,
            n,
            len(ref),
            timed(lambda: e.encode_ordinary(s), ref),
            (
                timed(lambda: td.encode_ordinary(s), ref)
                if key not in ("hyphen", "spaces", "single_word")
                else "skip"
            ),
            timed(lambda: rs.encode(s), ref),
            timed(lambda: rs.count(s), len(ref)),
            timed(lambda: enc(b), len(ref)) if qok else "mismatch",
            timed(lambda: cnt(b), len(ref)) if qok else "mismatch",
            timed(lambda: lab.f(lab.ptr, b, n, out, 0, 0), len(ref)),
            timed(lambda: lab.f(lab.ptr, b, n, None, 0, 0), len(ref)),
            sep=",",
            flush=True,
        )


if __name__ == "__main__":
    for name in NAMES:
        bench(name)
