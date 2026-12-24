"""Check bundled-input showcases across source, bytecode and native execution."""
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from PIL import Image

rook, vm, kind = sys.argv[1:]
repo = Path(__file__).resolve().parents[1]
demo = repo / "examples" / ("workshop" if kind == "workshop" else "gltf-gallery")
input_file = demo / "orbit.input" if kind == "gallery" else repo / "tests/cases/workshop.input"
entry = demo / "rook.json"


def run(*args, **env):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=240,
                            env={**os.environ, **env})
    if result.returncode:
        raise AssertionError(f"{args}\n{result.stdout}\n{result.stderr}")
    return result


with tempfile.TemporaryDirectory(prefix=f"castrel-{kind}-") as folder:
    work = Path(folder)
    rbc = work / f"{kind}.rbc"
    binary = work / kind
    run(rook, "build", entry, "-o", rbc)
    run(rook, "build", rbc, "--native", "-o", binary)
    for renderer in ("software", "gl"):
        reference = None
        for command in ((rook, "run", entry), (vm, rbc),
                        (binary, "--limit", 100_000_000), (binary,)):
            screenshot = work / f"{kind}-{renderer}.png"
            result = run(*command, "--headless", "--renderer", renderer, "--frames", 42,
                         "--input", input_file, "--assets", demo / "assets",
                         "--render-stats", "--screenshot", screenshot)
            stats = {key: int(value) for key, value in
                     re.findall(r"([a-z_]+)=(\d+)", result.stderr)}
            assert stats["frames"] == 42, result.stderr
            assert stats["instances"] > 0 if kind == "gallery" else True
            if kind == "workshop":
                assert stats["upload_bytes"] < 1_400_000, result.stderr
            else:
                assert stats["instances"] >= 150, result.stderr
            image = Image.open(io.BytesIO(screenshot.read_bytes())).convert("RGB")
            assert image.size == (880, 520)
            assert image.crop((283, 64, 880, 469)).getextrema()[0][1] > 160
            if reference is None:
                reference = screenshot.read_bytes()
            assert screenshot.read_bytes() == reference, (renderer, command)
        if renderer == "gl":
            # Android may discard the context in the background. Nothing on screen may change.
            result = run(rook, "run", entry, "--headless", "--renderer", "gl", "--frames", 42,
                         "--input", input_file, "--render-stats", "--screenshot", screenshot,
                         CASTREL_LOSE_CONTEXT="20")
            assert "restoring graphics" in result.stderr, result.stderr
            assert screenshot.read_bytes() == reference, "restored graphics differ"
        if renderer == "gl" and kind == "gallery":
            assert stats["shadow_draws"] > 0, result.stderr
            assert stats["readbacks"] == 1, result.stderr
    print(f"verified {kind} in Rook, CastleVM and optimized and checked native modes")
