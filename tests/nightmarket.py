"""Play Night Market from a cold package cache: alone with a replay, and with a server."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

rook, castle = (Path(arg).resolve() for arg in sys.argv[1:])
repo = Path(__file__).resolve().parents[1]
game = repo / "examples/nightmarket"


def run(*cmd):
    result = subprocess.run(list(map(str, cmd)), text=True, capture_output=True, timeout=300, cwd=repo)
    assert result.returncode == 0, (cmd, result.stdout, result.stderr)
    return result.stdout


with tempfile.TemporaryDirectory(prefix="castrel-market-") as folder:
    work = Path(folder)
    os.environ["ROOK_PKG_CACHE"] = str(work / "cache")
    os.environ.pop("ROOK_REGISTRY", None)
    flags = ("--offline", "--frozen")
    run(rook, "build", game, *flags, "-o", work / "game.rbc")
    run(rook, "build", work / "game.rbc", "--native", "-o", work / "game")

    # The replay lights all lanterns without meeting a ghost.
    replay = ("--headless", "--frames", 2040, "--input", game / "perfect.input",
              "--assets", game / "assets", "--screenshot")
    images = []
    for i, command in enumerate(((rook, "run", game, *flags), (castle, work / "game.rbc"),
                                 (work / "game",))):
        path = work / f"{i}.png"
        output = run(*command, *replay, path)
        assert output == "Night Market cleared: 12/12, returns: 0\n", output
        images.append(path.read_bytes())
    assert images[0] == images[1] == images[2]

    tests = run(rook, "test", game / "src/room.rook", "--limit", 1000000000)
    assert "1 passed, 0 failed" in tests, tests

    server = subprocess.Popen([rook, "run", game / "src/server.rook", "--", "0"], cwd=repo, text=True,
                              stdout=subprocess.PIPE)
    try:
        address = server.stdout.readline().strip()
        online = work / "online.input"
        online.write_text("0 m\n1\n")
        output = run(rook, "run", game, *flags, "--headless", "--frames", 20000, "--input", online,
                     "--", address)
        assert output == "Night Market joined as player 1\n", output
    finally:
        server.kill()
        server.wait()
