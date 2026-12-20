from study import model
import collections


def order(p, side):
    # side=1 for right fringe of left token, side=0 for left fringe of right token
    kids = [[] for _ in p]
    pos = [0] * len(p)
    end = pos.copy()
    size = pos.copy()
    i = 0
    for j in range(256, len(p)):
        kids[p[j][side]].append(j)

    def visit(u):
        nonlocal i
        pos[u] = i
        i += 1
        for j in reversed(kids[u]):
            visit(j)
        size[u] = i - pos[u]

    for u in range(256):
        visit(u)
    run = [i + 1 for i in pos]
    for j in range(len(p) - 1, 255, -1):
        a, b = p[j][side], p[j][1 - side]
        if side == 0:
            run[a] += size[j]
        end[j] = run[b]
        if side == 1:
            run[a] += size[j]
    bounds = {0, len(p)}
    for j in range(256, len(p)):
        bounds.update((pos[p[j][1 - side]], end[j]))
    idx = {b: i for i, b in enumerate(sorted(bounds))}
    import bisect

    keys = sorted(bounds)
    return (
        [bisect.bisect_right(keys, x) - 1 for x in pos],
        [idx.get(x, 0) for x in end],
        len(idx) - 1,
    )


def build(name):
    tok, p = model(name)
    x, r, n = order(p, 1)
    y, s, m = order(p, 0)
    print(name, n, m, flush=True)
    rows = [[] for i in range(n)]
    for j in range(256, len(p)):
        a, b = p[j]
        iv = (y[b], s[j])
        for k in range(x[a], r[j]):
            rows[k].append(iv)
    dedup = {}
    spans = []
    rowids = []
    area = 0
    for row in rows:
        union = []
        for l, h in sorted(row):
            if not union or union[-1] < l:
                union.extend((l, h))
            elif union[-1] < h:
                union[-1] = h
        key = tuple(union)
        area += sum(h - l for l, h in zip(union[::2], union[1::2]))
        if key not in dedup:
            dedup[key] = len(spans)
            spans.append(key)
        rowids.append(dedup[key])
    stats = sorted(len(z) // 2 for z in spans)
    print(
        "unique rows",
        len(spans),
        "intervals",
        sum(stats),
        "quantiles",
        [stats[int(q * (len(stats) - 1))] for q in (0.5, 0.9, 0.99, 1)],
        "bad cells",
        area,
        flush=True,
    )
    return tok, p, [rowids[i] for i in x], y, spans


if __name__ == "__main__":
    for name in ("cl100k_base", "o200k_base"):
        build(name)
