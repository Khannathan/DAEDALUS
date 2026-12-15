"""Round trip a scene, apply a guarded patch, verify frames and prevent replacement."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
examples = root / "engine/examples"


def run(*args, expected=0):
    p = subprocess.run([exe, *args], timeout=60, capture_output=True)
    log = p.stdout + p.stderr
    if p.returncode != expected or b"Validation Error" in log:
        raise RuntimeError((args, p.returncode, log))


def read(folder, name="entities.json"):
    return json.loads((folder / name).read_text())


with tempfile.TemporaryDirectory(prefix="scene test ") as tmp:
    d = Path(tmp)
    a, b, c = d / "original", d / "candidate", d / "stale"
    source = examples / "Twin-Horizons.dscene"
    run("--validate", source, a)
    state = read(a)
    assert len(state["entities"]) == 31 and state["selected"] == "west"
    assert not (a / "frame.bmp").exists()
    patch = d / "changes.dpatch"
    patch.write_text("DPATCH 1\nscene.require " + state["revision"] +
                     '\nentity.name west "Changed"\nentity.visible west 0\nscene.end\n')
    snapshot = a / "scene.dscene"
    before = snapshot.read_bytes()
    run("--check", snapshot, patch, b)
    changed = {node["id"]: node for node in read(b)["entities"]}
    assert changed["west"]["name"] == "Changed"
    assert not changed["west.lens"]["world"]["visible"]
    assert changed["lens"]["world"]["visible"]
    run("--check", b / "scene.dscene", patch, c, expected=1)
    assert "changed" in read(c, "result.json")["error"]
    assert not (c / "scene.dscene").exists()
    run("--validate", source, a, expected=1)
    assert snapshot.read_bytes() == before
    if "--gpu" in sys.argv:
        def frame(where):
            return (where / "frame.bmp").read_bytes()

        run("--run", source, d / "base", "800", "450")
        run("--apply", snapshot, patch, d / "edited", "800", "450")
        run("--run", b / "scene.dscene", d / "reloaded", "800", "450")
        assert frame(d / "base") != frame(d / "edited") == frame(d / "reloaded")
        assert read(d / "edited") == read(b)
        view = examples / "Meridian.dview"
        run("--run", view, d / "original camera", "800", "450")
        run("--apply", view, examples / "Orbit-Study.dpatch", d / "motion", "800", "450")
        run("--run", d / "motion/scene.dscene", d / "again", "800", "450")
        assert frame(d / "motion") == frame(d / "again")
        assert read(d / "original camera", "result.json")["triangles"] == 90609
