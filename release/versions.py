"""Check the two package manifests before building or publishing stable tags."""

import json
import re
import sys
from pathlib import Path
from urllib.request import urlopen

import tomllib

REPO = "reybahl/fringebpe"
NAME = "fringebpe"
NPM = f"https://registry.npmjs.org/{NAME}"
PYPI = f"https://pypi.org/pypi/{NAME}/json"


def stable(value: str) -> tuple[int, ...]:
    if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", value):
        raise ValueError(f"Expected a stable X.Y.Z version, got {value!r}")
    return tuple(map(int, value.split(".")))


def version(py: dict, js: dict, tag: str) -> str:
    value = py["version"]
    stable(value)
    if py["name"] != NAME or js["name"] != NAME:
        raise ValueError("Unexpected package name")
    if js["version"] != value or (tag and tag != f"v{value}"):
        raise ValueError(f"Version mismatch: tag={tag!r}, npm={js['version']}, PyPI={value}")
    if js["repository"]["url"] != f"git+https://github.com/{REPO}.git":
        raise ValueError("npm repository must match the Trusted Publisher")
    return value


def registry(url: str) -> dict:
    with urlopen(url, timeout=30) as response:
        return json.load(response)


def check_new(value: str, npm: dict, pypi: dict) -> None:
    for name, latest, known in (
        ("npm", npm["dist-tags"]["latest"], npm["versions"]),
        ("PyPI", pypi["info"]["version"], pypi["releases"]),
    ):
        if value in known or stable(value) <= stable(latest):
            raise ValueError(f"Refusing {value} on {name} (latest {latest})")


if __name__ == "__main__":
    py = tomllib.loads(Path("release/pypi/pyproject.toml").read_text())["project"]
    js = json.loads(Path("js/package.json").read_text())
    tag = sys.argv[1] if len(sys.argv) > 1 else ""
    value = version(py, js, tag)
    if tag:
        check_new(value, registry(NPM), registry(PYPI))
    print(value)
