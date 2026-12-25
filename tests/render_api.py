"""Check the Rook, bytecode and both native paths against the same input on each backend."""
import io
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

rook, vm = sys.argv[1:]
repo = Path(__file__).resolve().parents[1]


def run(*args, status=0):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=210)
    if result.returncode != status:
        raise AssertionError(f"{args}\n{result.stdout}\n{result.stderr}")
    return result


def compare(name, assets, extra=(), frames=1, entry=None):
    source = entry or repo / "tests/cases" / f"{name}.rook"
    rbc = Path.cwd() / f"{name}.rbc"
    binary = Path.cwd() / name
    run(rook, "build", source, "-o", rbc)
    run(rook, "build", rbc, "--native", "-o", binary)
    for renderer in ("software", "gl"):
        expected = None
        for command in ((rook, "run", source), (vm, rbc), (binary, "--limit", 100000000), (binary,)):
            path = Path(f"{name}-{renderer}.png")
            path.unlink(missing_ok=True)
            result = run(*command, "--headless", "--renderer", renderer, "--frames", frames,
                         "--render-stats", "--screenshot", path, "--assets", assets, *extra)
            assert result.stdout == "ok\n", (command, result.stdout)
            image = path.read_bytes()
            stats = {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", result.stderr)}
            assert stats["frames"] == frames
            if expected is None:
                expected = image
            assert expected == image, (name, renderer, command)
        yield renderer, Image.open(io.BytesIO(expected)).convert("RGB"), stats


def canvas():
    for renderer, image, stats in compare("canvas", repo / "examples/moonkeep/assets"):
        assert image.size == (144, 100)
        assert image.getpixel((129, 11)) == (0, 255, 0)
        assert image.getpixel((120, 40)) == (255, 0, 255)
        assert image.getpixel((119, 40)) != (255, 0, 255)
        assert image.getpixel((120, 80)) != (255, 0, 255)
        assert image.getpixel((76, 74)) == (94, 100, 223)
        assert image.getpixel((64, 61))[0] > 200
        if renderer == "gl":
            # The image and the numbers of the visible tiles.
            assert stats["uploads"] == 2 and stats["draws"] <= 10
    for calls, expected in (
        ("gfx.pop()", "unbalanced"),
        ("gfx.polygon([Vec2(),Vec2(),Vec2()], gfx.Color())", "degenerate"),
        ("let a = Node2D(); let b = Node2D(); a.addChild(b); b.addChild(a)", "cycle"),
    ):
        path = Path("invalid.rook")
        path.write_text('import game\nimport game.graphics as gfx\nfn main() { window(4,4,"",1); '
                        + calls + ' }\n')
        assert expected in run(rook, "run", path, "--headless", status=1).stderr


def batches():
    """A batch draws the same pixels as its parts, with fewer calls."""
    assets = repo / "examples/moonkeep/assets"
    source = repo / "tests/cases/batches.rook"
    parts = Path("parts.rook")
    parts.write_text(source.read_text().replace("BATCHED = true", "BATCHED = false"))
    expected = {renderer: image for renderer, image, _ in compare("parts", assets, entry=parts)}
    for renderer, image, _ in compare("batches", assets):
        assert len(image.getcolors(image.width * image.height)) > 50
        assert image.tobytes() == expected[renderer].tobytes(), renderer
    for calls, message in (
        ("batch.region(0, 0, 999, 9)\n    batch.add(0, 0)", "sprite outside texture"),
        ("batch.add(0, 0, 7)", "sprite without a region"),
        ("batch.add(2e7, 0)", "canvas coordinate outside range"),
    ):
        path = Path("invalid.rook")
        path.write_text("import game\nimport game.sprites as sprites\nfn main() {\n"
                        '    window(4, 4, "", 1)\n'
                        '    let batch = sprites.SpriteBatch(texture("sprites.png"))\n'
                        f"    {calls}\n    batch.draw()\n    present()\n}}\n")
        for renderer in ("software", "gl"):
            result = run(rook, "run", path, "--headless", "--renderer", renderer, "--assets", assets,
                         status=1)
            assert message in result.stderr, (renderer, result.stderr)


def resources():
    folder = Path.cwd() / "assets"
    folder.mkdir()
    Image.new("RGB", (260, 140), (16, 22, 46)).save(folder / "sky.jpg")
    (folder / "project.json").write_text('{"levels":[{"score":50}]}')
    shutil.copy(repo / "examples/moonkeep/assets/chime.wav", folder)
    shutil.copy("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", folder / "test.ttf")
    for renderer, image, stats in compare("resources", folder):
        assert image.getpixel((0, 0))[2] > 40
        assert image.crop((50, 6, 210, 36)).getextrema()[0][1] > 200
        assert image.crop((0, 42, 80, 96)).getextrema()[0][1] < 30
        assert image.crop((170, 42, 260, 96)).getextrema()[0][1] > 220
        # One JPEG, one 512x512 glyph atlas and a few additional glyphs.
        assert stats["upload_bytes"] < 1_400_000, "avoid uploading the full atlas per label"
        if renderer == "gl":
            assert stats["uploads"] < 6, "glyphs should share pages"


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="castrel-api-") as directory:
        os.chdir(directory)
        canvas()
        batches()
        resources()
        replay = repo / "tests/cases/edit.input"
        for _, image, _ in compare("edit", Path.cwd(), ("--input", replay), frames=20):
            assert image.getpixel((22, 18)) != (24, 34, 54), "selection highlight"
        replay = repo / "tests/cases/widgets.input"
        for _, image, _ in compare("widgets", Path.cwd(), ("--input", replay), frames=16):
            assert image.getpixel((26, 41)) == (96, 226, 187)  # checked
            assert image.getpixel((255, 28)) == (96, 226, 187)  # selected tab
            assert image.getpixel((180, 70)) == (36, 48, 71)
            assert image.getpixel((168, 74)) == (16, 21, 34)  # clipped below viewport
