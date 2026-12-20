"""Render the complete matched comparisons from a summarize.py output."""

import csv, os
from pathlib import Path

p = Path(os.environ.get("RESULTS", Path(__file__).parent / "results" / "replication"))
rows = list(csv.DictReader((p / "summary.csv").open()))
ratios = list(csv.DictReader((p / "paired.csv").open()))
names = {
    "english": "Technical README",
    "code": "Python and Rust",
    "agent": "SWE-agent",
    "min_json": "Minified JSON",
    "tool_jsonl": "Tool JSONL",
    "prose": "Carroll prose",
    "multilingual": "Mixed scripts",
    "base64": "Base64",
}
print("# Matched results by model and workload\n")
print(
    "Median decimal MB/s with the first and third quartiles in brackets. Ratios are medians of within-round ratios. The interquartile range is Q3 minus Q1 and is also reported explicitly in [summary.csv](results/replication/summary.csv).\n"
)
for api in ("native", "python"):
    engines = (
        ["baseline", "ascii", "quicktok"]
        if api == "native"
        else ["fringebpe", "tiktoken", "TokenDagger", "rs-bpe"]
    )
    print(
        "## "
        + (
            "Native preallocated IDs, 30 rounds"
            if api == "native"
            else "Python lists, 32 rounds"
        )
        + "\n"
    )
    for model in ("cl100k_base", "o200k_base"):
        print("### " + model + "\n")
        headers = (
            ["Workload"]
            + engines
            + (["ascii / quicktok", "ascii / baseline"] if api == "native" else [])
        )
        print("| " + " | ".join(headers) + " |")
        print("|---|" + "---:|" * (len(headers) - 1))
        for k, title in names.items():
            rs = [
                r
                for r in rows
                if (r["api"], r["model"], r["corpus"]) == (api, model, k)
            ]
            if not rs:
                continue
            rates = {
                r["engine"]: "{:.1f} [{:.1f}, {:.1f}]".format(
                    *[float(r[x]) for x in ("mb_s_median", "mb_s_q1", "mb_s_q3")]
                )
                for r in rs
            }
            vals = [title] + [rates[e] for e in engines]
            if api == "native":
                for denominator in ("quicktok", "baseline"):
                    (r,) = [
                        r
                        for r in ratios
                        if (r["model"], r["corpus"], r["numerator"], r["denominator"])
                        == (model, k, "ascii", denominator)
                    ]
                    vals.append(
                        "{:.3f} [{:.3f}, {:.3f}]".format(
                            *[float(r[x]) for x in ("median", "q1", "q3")]
                        )
                    )
            print("| " + " | ".join(vals) + " |")
        print()
