"""Exercise the shipped CLI and check its command catalog without opening a project."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parents[1]
catalog = json.loads((root / "contracts/viewport.json").read_text())


def invoke(*args, ok=True):
    proc = subprocess.run([exe, *args], capture_output=True, timeout=90)
    if proc.returncode != (0 if ok else 1) or b"Validation Error" in proc.stdout + proc.stderr:
        raise RuntimeError((args, proc.returncode, proc.stdout, proc.stderr))


def result(folder):
    return json.loads((folder / "result.json").read_text())


with tempfile.TemporaryDirectory(prefix="meridian test ") as temp:
    work = Path(temp)
    script = work / "test view.dview"
    for op, params in catalog["commands"].items():
        for limit in (1, 2):
            target = work / (op + str(limit))
            prefix = "light.set 2\n" + ("undo\n" if op == "redo" else "")
            command = " ".join([op] + [str(a[limit]) for a in params])
            script.write_text(catalog["format"] + "\n" + prefix + command + "\n")
            invoke("--validate", script, target)
            assert result(target)["ok"]
            if params:
                script.write_text(script.read_text().replace(command, command + " 9"))
                rejected = work / (op + str(limit) + "-invalid")
                invoke("--validate", script, rejected, ok=False)
                assert result(rejected)["ok"] is False
                assert not (rejected / "view.dview").exists()
    if "--gpu" in sys.argv:
        example = root / "engine/examples/Blue-hour.dview"
        a, b = work / "first", work / "second"
        invoke("--run", example, a, "600", "360")
        pixels = (a / "frame.bmp").read_bytes()
        assert pixels[:2] == b"BM" and len(pixels) == 54 + 600 * 360 * 4
        invoke("--run", a / "view.dview", b, "600", "360")
        assert pixels == (b / "frame.bmp").read_bytes()
        assert result(a) == result(b) and result(a)["ok"]
        invoke("--run", example, a, ok=False)
        assert pixels == (a / "frame.bmp").read_bytes() and result(a) == result(b)
        invoke("--run", example, work / "bad", "8192", "8192", ok=False)
        assert result(work / "bad")["ok"] is False
