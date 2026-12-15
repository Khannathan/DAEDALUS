"""Exercise a scene author, a second editing pass and a guarded failure."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
examples = Path(__file__).resolve().parents[1] / "engine/examples"


def run(*args, ok=True):
    p = subprocess.run([exe, *args], capture_output=True, timeout=90)
    if p.returncode != (0 if ok else 1) or b"Validation Error" in p.stdout + p.stderr:
        raise RuntimeError((args, p.returncode, p.stdout, p.stderr))


def read(folder, key="spatial"):
    return json.loads((folder / (key + ".json")).read_text())


with tempfile.TemporaryDirectory(prefix="visual round trip ") as tmp:
    d = Path(tmp)
    base, change, again, pick = (d / s for s in ("base", "change", "again", "pick"))
    source, patch = examples / "Lantern-Quay.dscene", examples / "High-Tide.dpatch"
    run("--validate", source, base)
    spatial = read(base)
    assert spatial["selection"] == ["sun"] and len(spatial["bounds"]) == 94
    assert spatial["revision"] == read(base, "entities")["revision"]
    assert spatial["bounds"]["sun"]["min"][1] < 5.1 < spatial["bounds"]["sun"]["max"][1]
    run("--check", source, patch, change)
    assert len(read(change)["bounds"]) == 120
    run("--validate", change / "scene.dscene", again)
    assert read(change) == read(again)
    run("--check", change / "scene.dscene", patch, d / "reject", ok=False)
    assert not (d / "reject/scene.dscene").exists()
    action = d / "pick.dpatch"
    action.write_text("DPATCH 1\nselection.pick 670 405 335 145 replace\n"
                      "selection.add w0\nselection.move world y .84 .5\nscene.end\n")
    run("--check", source, action, pick)
    assert read(pick)["selection"] == ["sun", "w0"]
    assert abs(read(pick)["bounds"]["sun"]["max"][1] -
               spatial["bounds"]["sun"]["max"][1] - 1) < 1e-5
    run("--validate", pick / "scene.dscene", d / "many")
    assert read(pick) == read(d / "many")
    if "--gpu" in sys.argv:
        run("--apply", source, patch, d / "tested", "670", "405")
        run("--run", again / "scene.dscene", d / "replay", "670", "405")
        assert (d / "tested/frame.bmp").read_bytes() == (d / "replay/frame.bmp").read_bytes()
