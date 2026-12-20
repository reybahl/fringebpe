import tiktoken, collections


def model(name):
    e = tiktoken.get_encoding(name)
    r = e._mergeable_ranks
    tok = sorted(r, key=r.get)
    assert list(map(r.get, tok)) == list(range(len(tok)))
    parents = []
    for i, t in enumerate(tok):
        if i < 256:
            assert len(t) == 1
            parents.append((i, i))
            continue
        seq = [t[j : j + 1] for j in range(len(t))]
        while len(seq) > 2:
            rank, k = min(
                (r.get(a + b, 10**9), j) for j, (a, b) in enumerate(zip(seq, seq[1:]))
            )
            assert rank < i, (t, seq, rank)
            seq[k : k + 2] = [tok[rank]]
        a, b = map(r.get, seq)
        assert max(a, b) < i
        parents.append((a, b))
    return tok, parents
