import concurrent.futures
import random
from pathlib import Path

import tiktoken

import fringebpe
from check import NAMES, SPECIAL, Lab

for bad in (b"", b"TKB2", b"\x00" * 6913280):
    try:
        fringebpe.Encoder(bad)
    except ValueError:
        pass
    else:
        raise AssertionError("bad image")
for name in NAMES:
    lab = Lab(name)
    enc = tiktoken.get_encoding(name)
    seed = 814377
    rng = random.Random(seed)
    count = 0

    def check(s, mask=0):
        global count
        specials = {
            t for i, t in enumerate(SPECIAL) if t in enc.special_tokens_set and mask >> i & 1
        }
        ref = enc.encode(s, allowed_special=specials, disallowed_special=())
        got = lab.encode(s.encode(), allow=mask)
        assert got == ref, (seed, count, repr(s[:100]), got[:15], ref[:15])
        count += 1

    for n in (
        0,
        1,
        2,
        3,
        7,
        8,
        15,
        16,
        17,
        31,
        32,
        33,
        63,
        64,
        65,
        98,
        99,
        100,
        101,
        127,
        128,
        129,
        255,
        256,
        257,
        511,
        512,
        513,
        1023,
        1024,
        1025,
        4096,
        16384,
    ):
        for unit in (
            "a",
            "A",
            "-",
            "/",
            "\t",
            "\n",
            "_",
            " ",
            "AA中",
            "\u0301",
            "\u00a0",
            "😄",
            "abcde",
            "0",
            "\r\n",
            "字",
        ):
            s = unit * n
            check(s)
            check(s[: n // 2] + "!" + s[n // 2 :])
        for t in (
            "中" + "A" * n + "a",
            "\n" + " " * n + "ſ",
            "!\r\n" + "/" * n + "A",
            "a" * n + "'ſ",
            "ABC" + "D" * n + "𐐨",
        ):
            check(t)
    atoms = (
        list("0'Aa\t\n\r/ _\x00|<>字\u0301ſ٣")
        + [
            "\u0085",
            "\u200d",
            "👩‍💻",
            "🇯🇵",
            "\U0010ffff",
            "\u2029",
            "\u2028",
            "العَرَبِيَّة",
            "'<|",
            "abcde",
        ]
        + SPECIAL
    )
    for _ in range(12000):
        s = "".join(rng.choices(atoms, k=rng.randrange(0, 80)))
        i = rng.randrange(len(s) + 1)
        s = s[:i] + rng.choice(atoms) * rng.choice([1, 2, 3, 16, 127, 128, 513]) + s[i:]
        check(s, rng.randrange(32))
    for special in enc.special_tokens_set:
        for i in range(len(special) + 1):
            for a in ("", "\0", " ", "字", special):
                check(special[:i] + a + special[i:], 31)
    for _ in range(3000):
        b = rng.randbytes(rng.randrange(1, 160))
        b = (b * rng.randrange(1, 15))[:1800]
        assert lab.encode(b, True) == enc._core_bpe.encode_single_piece(b)
    obj = lab.binding
    assert obj is not None, "Set TEST_CPYTHON=1 to run the binding checks"
    for arg, typ in [
        (None, TypeError),
        (b"abc", TypeError),
        ("\ud800", UnicodeEncodeError),
    ]:
        try:
            obj.encode_ordinary(arg)  # ty: ignore[invalid-argument-type]  # exercise the C type check
        except typ:
            pass
        else:
            raise AssertionError("bad argument")
    case = Path("references/agent.jsonl").read_text()
    want = enc.encode_ordinary(case)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for result in pool.map(obj.encode_ordinary, [case] * 32):
            assert result == want and type(result) is list and all(type(i) is int for i in result)
    print(name, count, "adversarial UTF-8 + 3000 raw + 32 threaded passed, seed", seed)
