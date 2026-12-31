"""Execute each language example through all targets and check expected diagnostics."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

rook, vm, name = sys.argv[1:]
cases = Path(__file__).parent / "cases"


def run(*args, status=0):
    p = subprocess.run(args, capture_output=True, text=True, timeout=160)
    if p.returncode != status:
        raise AssertionError(f"{args} returned {p.returncode}\n{p.stdout}\n{p.stderr}")
    return p


with tempfile.TemporaryDirectory(prefix="rook-case-") as tmp:
    os.environ["XDG_DATA_HOME"] = tmp
    path = cases / (name + ".rk")
    rbc = Path(tmp) / "sample.rbc"
    executable = Path(tmp) / "sample"
    run(rook, "build", path, "-o", rbc)
    run(rook, "build", rbc, "--native", "-o", executable)
    for command in ((rook, "run", path), (vm, rbc), (executable,)):
        result = run(*command, "--limit", "5000000", "--headless")
        if result.stdout != "ok\n":
            raise AssertionError(f"{command} emitted {result.stdout!r}")
    if run(vm, rbc, "--headless").stdout != "ok\n":
        raise AssertionError("default VM result differs from the checked paths")
    if run(executable, "--headless").stdout != "ok\n":
        raise AssertionError("optimized native result differs from the checked paths")

    if name == "save":
        base = Path(tmp) / "Castrel/demo"
        assert sorted(p.name for p in base.iterdir()) == ["preferences.json", "slot_1.json"]
        (base / "slot_1.json").write_text("{ broken")
        check = Path(tmp) / "damaged.rk"
        check.write_text('import game.save as save\nfn main() { window(4,4,"",1)\n'
                         'print(save.directory("demo")) }')
        assert run(rook, "run", check, "--headless").stdout == f"{base}/\n"
        check.write_text('import game.save as save\nfn main() { window(4,4,"",1)\n'
                         'let slot = save.SaveData("demo","slot_1")\nslot.setInt("x", 4)\n'
                         'assert(!slot.load() && slot.getInt("x",0) == 4, "transactional read") }')
        assert "slot_1.json is damaged. A copy is in" in run(rook, "run", check, "--headless").stderr
        assert (base / "slot_1.json.damaged").read_text() == "{ broken"
        check.write_text('import game.save as save\nfn main() { window(4,4,"",1)\n'
                         'save.SaveData("demo","../escape") }')
        assert "save names" in run(rook, "run", check, "--headless", status=1).stderr
