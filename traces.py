"""Fetch three public SWE-agent traces. Keep only role/content histories in benchmarks."""

import json, urllib.request as api, pathlib, hashlib

root = pathlib.Path("references")
pin = root / "swe-agent.json"
if not pin.exists():
    tree = json.load(
        api.urlopen(
            "https://api.github.com/repos/SWE-agent/SWE-agent/git/trees/main?recursive=1"
        )
    )
    paths = [
        i["path"]
        for i in tree["tree"]
        if (
            i["path"].startswith("tests/test_data/trajectories/")
            or "__function_calling__install-1/" in i["path"]
        )
        and i["path"].endswith(
            (
                "pydicom__pydicom-1458.traj",
                "marshmallow-code__marshmallow-1867.traj",
                "swe-agent__test-repo-i1.traj",
            )
        )
    ]
    assert len(paths) == 3, paths
    pin.write_text(json.dumps(dict(sha=tree["sha"], files=paths), indent=2))
spec = json.loads(pin.read_text())
docs = []
for p in spec["files"]:
    path = root / pathlib.Path(p).name
    if not path.exists():
        path.write_bytes(
            api.urlopen(
                "https://raw.githubusercontent.com/SWE-agent/SWE-agent/"
                + spec["sha"]
                + "/"
                + p
            ).read()
        )
    data = json.loads(path.read_bytes())
    docs.extend(
        json.dumps(
            dict(role=m["role"], content=m.get("content")),
            ensure_ascii=False,
            separators=(",", ":"),
        )
        for m in data["history"]
    )
body = "\n".join(docs).encode()
(root / "agent.jsonl").write_bytes(body)
print(len(docs), len(body), hashlib.sha256(body).hexdigest())
