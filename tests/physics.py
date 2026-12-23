"""Run the Pinfall consumer from a cold SDK cache in the VM and as linked C11."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

rook = Path(sys.argv[1]).resolve()
game = Path(__file__).resolve().parents[1] / "examples/physics"


def run(*cmd, error=None):
    p = subprocess.run(cmd, text=True, capture_output=True, timeout=600)
    if (error is None and p.returncode) or (error and (not p.returncode or error not in p.stderr)):
        raise AssertionError(f"{cmd} returned {p.returncode}\n{p.stdout}\n{p.stderr}")
    return p.stdout


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    os.environ["ROOK_PKG_CACHE"] = str(root / "cache")
    os.environ.pop("ROOK_REGISTRY", None)
    os.environ.pop("ROOK_HOME", None)
    flags = ["--offline", "--frozen"]
    for target in ("wasm32-web-emscripten", "aarch64-android-bionic28",
                   "armv7-android-bionic28", "x86_64-android-bionic28"):
        run(rook, "check", game, *flags, "--target", target)
    run(rook, "run", game, *flags, error="--trust-plugins")
    run(rook, "stage-plugins", game, *flags, "--target", "wasm32-web-emscripten",
        "-o", root / "forbidden", error="--trust-plugins")
    assert not (root / "forbidden").exists() and not (root / "cache/native").exists()

    flags.append("--trust-plugins")
    frames = ["--headless", "--frames", "620", "--renderer", "software",
              "--input", game / "touch.input", "--screenshot"]
    log = run(rook, "run", game, *flags, *frames, root / "vm.png")
    assert log.splitlines() == [
        "Pinfall drop 1", "Pinfall ready", "Pinfall score 100", "Pinfall drop 2",
        "Pinfall score 125", "Pinfall drop 3", "Pinfall score 225",
    ], log
    run(rook, "bundle", game, *flags, "-o", root / "bundle")
    linked = run(root / "bundle/physics", *frames, root / "linked.png")
    assert log == linked, linked
    png = (root / "vm.png").read_bytes()
    assert png.startswith(b"\x89PNG") and png == (root / "linked.png").read_bytes()
    print(log, end="")
