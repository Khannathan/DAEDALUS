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
