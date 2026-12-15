"""Verify a Studio 0.4 evidence folder. Python 3.9+, standard library only."""
import hashlib
import json
from pathlib import Path
import re
import sys


def require(ok, message):
    if not ok:
        raise ValueError(message)


def verify(folder):
    directory = Path(folder)
    record = json.loads((directory / "run.json").read_bytes())
    schema = json.loads((Path(__file__).resolve().parents[1] / "contracts" / "run.schema.json").read_text())
    require(set(record) == set(schema["required"]), "unexpected or missing fields")
    for key, spec in schema["properties"].items():
        if "const" in spec:
            require(record[key] == spec["const"], key)
        if "enum" in spec:
            require(record[key] in spec["enum"], key)
        if "pattern" in spec:
            require(re.fullmatch(spec["pattern"], record[key]), key)
    require(record["run"] == directory.name, "wrong folder")
    hashes = record["sha256"]
    require(set(hashes) == set(schema["properties"]["sha256"]["required"]), "missing evidence")
    for name, digest in hashes.items():
        require(hashlib.sha256((directory / name).read_bytes()).hexdigest() == digest, name)
    def scores(group):
        lines = (directory / group / "results.tsv").read_text().splitlines()
        rows = [tuple(map(int, line.split())) for line in lines]
        require([r[0] for r in rows] == [30, 60, 120], group)
        return rows
    before = scores("before")
    require([r[1] for r in before] == [720, 360, 180] and before[-1][-1] == -1, "reference")
    passed = all(359 <= duration <= 361 and end > 0 for _, duration, end in scores("after"))
    require(record["verdict"] == ("pass" if passed else "fail"), "verdict")
    print("Verified", record["run"], record["verdict"], record["commit"])


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python tools/verify.py PATH_TO_RUN")
    verify(sys.argv[1])
