import os, csv, statistics as stats, collections, pathlib

root = pathlib.Path(os.environ.get("RESULTS", pathlib.Path(__file__).parent / "results"))


def quart(vals):
    return stats.quantiles(vals, n=4, method="inclusive")


def summary():
    with open(root / "summary.csv", "w") as f, open(root / "paired.csv", "w") as pp:
        wr = csv.writer(f)
        pair = csv.writer(pp)
        wr.writerow(
            "api model corpus engine n mb_s_q1 mb_s_median mb_s_q3 mb_s_iqr thread_median wall_loss_median_pct switches".split()
        )
        pair.writerow(
            "api model corpus numerator denominator n q1 median q3 wins".split()
        )
        for api, n, eng in [
            ("native", 30, ["baseline", "ascii", "quicktok"]),
            ("python", 32, ["fringebpe", "tiktoken", "rs-bpe", "TokenDagger"]),
        ]:
            rows = collections.defaultdict(lambda: collections.defaultdict(dict))
            with open(root / (api + ".csv")) as inp:
                cpu = None
                for r in csv.DictReader(inp):
                    t = int(r["trial"])
                    d = rows[r["model"], r["corpus"]][r["engine"]]
                    if cpu is None:
                        cpu = r["cpu"]
                    assert t not in d and r["cpu"] == cpu
                    d[t] = r
            for (model, corpus), group in rows.items():
                assert set(group) == set(eng)
                rates = {}
                for engine, d in group.items():
                    assert set(d) == set(range(n))
                    assert set(
                        collections.Counter(x["order"] for x in d.values()).values()
                    ) == {n // len(eng)}

                    def speed(col):
                        return [
                            int(d[i]["bytes"])
                            * int(d[i]["reps"])
                            * 1000
                            / int(d[i][col])
                            for i in range(n)
                        ]

                    q = quart(speed("wall_ns"))
                    rates[engine] = speed("wall_ns")
                    wr.writerow(
                        [
                            api,
                            model,
                            corpus,
                            engine,
                            n,
                            *[
                                round(v, 3)
                                for v in q
                                + [
                                    q[2] - q[0],
                                    stats.median(speed("cpu_ns")),
                                    100
                                    * stats.median(
                                        1 - int(r["cpu_ns"]) / int(r["wall_ns"])
                                        for r in d.values()
                                    ),
                                ]
                            ],
                            sum(int(r["involuntary"]) for r in d.values()),
                        ]
                    )
                for a, b in (
                    [
                        ("ascii", "quicktok"),
                        ("ascii", "baseline"),
                        ("baseline", "quicktok"),
                    ]
                    if api == "native"
                    else [("fringebpe", b) for b in eng[1:]]
                ):
                    ratios = [x / y for x, y in zip(rates[a], rates[b])]
                    pair.writerow(
                        [
                            api,
                            model,
                            corpus,
                            a,
                            b,
                            n,
                            *[round(v, 4) for v in quart(ratios)],
                            sum(x > 1 for x in ratios),
                        ]
                    )


if __name__ == "__main__":
    summary()
