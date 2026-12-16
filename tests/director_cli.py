"""Rehearse and independently reconstruct the proposed frame on the same renderer."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
source = Path(__file__).resolve().parents[1] / "engine/examples/Lantern-Quay.dscene"


def run(*args, code=0):
    p = subprocess.run([exe, *args], timeout=120, capture_output=True)
    if p.returncode != code or b"Validation Error" in p.stdout + p.stderr:
        raise RuntimeError((args, p.returncode, p.stdout, p.stderr))


with tempfile.TemporaryDirectory(prefix="Scene Director ") as tmp:
    root = Path(tmp)
    scene = root / "locked.dscene"
    scene.write_text(source.read_text().replace("scene.end", "scene.protect altar tree\nscene.end"))
    original = scene.read_bytes()
    folder = root / "demo"
    run("--rehearse", scene, folder)
    assert original == scene.read_bytes()
    info = json.loads((folder / "mission.json").read_text())
    assert info["author"] == "script" and info["free"] == 1954
    before, = folder.glob("original-*")
    proposal, = folder.glob("round-*/proposal.dpatch")
    after, = folder.glob("round-*/tested-*")
    assert (before / "view.dview").read_bytes() == (after / "view.dview").read_bytes()
    assert (before / "frame.bmp").read_bytes() != (after / "frame.bmp").read_bytes()
    assert "6 added / 0 modified / 0 removed" in (after / "changes.txt").read_text()
    assert not (folder / "decision.txt").exists()
    run("--rehearse", scene, folder, code=1)
    run("--apply", scene, proposal, root / "replayed", "800", "450")
    assert (after / "frame.bmp").read_bytes() == (root / "replayed/frame.bmp").read_bytes()
    run("--check", after / "scene.dscene", proposal, root / "stale", code=1)
    full = root / "full.dscene"
    full.write_text("DSCENE 1\nscene.empty\n" + "".join(
        f'entity.define n{i} - cube {i%32-16} {i//1024} {i//32%32-16} 0 0 0 .5 .5 .5 1 mint 1 "Block"\n'
        for i in range(2048)) + "scene.end\n")
    run("--run", full, root / "full", "800", "450")
    assert len(json.loads((root / "full/entities.json").read_text())["entities"]) == 2048
    assert json.loads((root / "full/result.json").read_text())["triangles"] == 2048 * 12 + 1

    # Four matched cameras, separate timings and an untouched original.
    def top_left(bitmap):
        data = bitmap.read_bytes()
        assert len(data) == 54 + 1600 * 900 * 4
        return b"".join(data[54+y*6400:54+y*6400+3200] for y in range(450))

    assert top_left(after / "original-matched.bmp") == (before / "frame.bmp").read_bytes()[54:]
    assert top_left(after / "views.bmp") == (after / "frame.bmp").read_bytes()[54:]
    for folder in (before, after):
        assert len(list(folder.glob("camera-*.dview"))) == 4
        samples = (folder / "timings.csv").read_text().splitlines()
        assert len(samples) == 10 and samples[0] == "sample,render_ms,readback_ms"
        assert all(float(value) >= 0 for row in samples[1:] for value in row.split(",")[1:])
        assert json.loads((folder / "survey.json").read_text())["overlapCount"] > 0
    run("--continuity", scene, root / "recovery")
    saved = json.loads((root / "recovery/continuity.json").read_text())
    assert saved["locks"] == 1 and saved["pixelsMatch"] and saved["entities"] == 94
    assert saved["revision"] == "80b16d7daa77455a"
    assert (root / "recovery/before.dscene").read_bytes() == (root / "recovery/restored.dscene").read_bytes()
    run("--continuity", scene, root / "recovery", code=1)
    assert original == scene.read_bytes()
    run("--continuity", full, root / "capacity")
    run("--apply", source, source.with_name("Starfall.dpatch"), root / "array", "800", "450")
    assert len(json.loads((root / "array/entities.json").read_text())["entities"]) == 186
    run("--survey", source, source.with_name("Sightlines.dquery"), root / "rays")
    width, distance, grid = json.loads((root / "rays/survey.json").read_text())["results"]
    assert abs(width["width"] - 3.266) < 0.001 and distance["pivots"] == 10
    assert 0 < grid["clear"] < 990 and sum(grid["blockers"].values()) == 990 - grid["clear"]
    run("--survey", source, source.with_name("Promenade.dquery"), root / "route")
    route, west, east = json.loads((root / "route/survey.json").read_text())["results"]
    assert route["samples"] == 217 and west["samples"] == east["samples"] == 225
    run("--survey", scene, source.with_name("Sightlines.dquery"), root / "locked", code=1)
    assert not (root / "locked").exists()
    run("--profile", scene, root / "profile")
    assert (root / "profile/frame.bmp").read_bytes() == (before / "frame.bmp").read_bytes()
    run("--compare", source, source.with_name("Starfall.dpatch"), root / "compare")
    comparison = json.loads((root / "compare/comparison.json").read_text())
    assert comparison["added"] == 92 and not comparison["approved"]
    assert top_left(root / "compare/proposed/views.bmp") == (root / "array/frame.bmp").read_bytes()[54:]
    assert top_left(root / "compare/proposed/original-matched.bmp") == (before / "frame.bmp").read_bytes()[54:]
    run("--compare", scene, source.with_name("Starfall.dpatch"), root / "refused", code=1)
    assert not (root / "refused").exists()

    # Synthetic restriction between two posts. The trial may never affect the base.
    scenario = root / "narrow.dquery"
    raw = source.read_bytes()
    scenario.write_text("""DQUERY 1
scene.require eadfe397589b19ef
entity.define left - cube -0.98 0.6 -1.5 0 0 0 1 1 1 1 mint 1 "West"
entity.define right - cube 0.98 0.6 -1.5 0 0 0 1 1 1 1 mint 1 "East"
probe.passage 0 0.24 -3 x 5 0.1 31 0.16 7
scene.end
""")
    run("--survey", source, scenario, root / "gap")
    test = json.loads((root / "gap/survey.json").read_text())
    gap, = test["results"]
    assert abs(gap["width"] - 0.96) < 0.001 and not gap["capped"]
    assert gap["negativeHit"] == "left" and gap["positiveHit"] == "right"
    assert source.read_bytes() == raw and test["base"] != test["trial"]
