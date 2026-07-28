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
    for renderer, image, stats in compare("canvas", repo / "examples/shared"):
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
    assets = repo / "examples/shared"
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


def shapes():
    folder = Path("shapes-assets")
    folder.mkdir()
    shutil.copy("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", folder / "test.ttf")
    stripes = Image.new("RGB", (8, 8), (255, 255, 0))
    stripes.paste((200, 0, 200), (0, 0, 4, 8))
    stripes.save(folder / "stripes.png")
    for renderer, image, stats in compare("shapes", folder):
        def near(place, color, slack=4):
            found = image.getpixel(place)
            assert max(abs(a - b) for a, b in zip(found, color)) <= slack, (renderer, place, found, color)
        red, blue, black = (255, 48, 32), (48, 96, 255), (0, 0, 0)
        near((30, 20), red), near((8, 10), black), near((50, 20), red)
        near((85, 25), blue), near((75, 25), black), near((85, 15), black)
        near((120, 20), black), near((134, 20), red)
        near((155, 20), black), near((155, 7), blue), near((140, 6), black)
        near((195, 21), black), near((185, 21), red)
        # One value along the whole line, also where its parts meet.
        parts = {image.getpixel((x, y))[0] for x in range(214, 244) for y in range(1, 37)}
        assert max(parts) <= 128, (renderer, parts)
        near((5, 50), (250, 52, 32), 8), near((54, 50), (0, 253, 2), 8), near((102, 50), (47, 99, 250), 8)
        near((130, 60), (247, 247, 247), 9), near((112, 42), (32, 32, 32)), near((148, 78), (32, 32, 32))
        for x in range(156, 204):
            near((x, 60), (200, 0, 200) if (x - 156) % 16 < 8 else (255, 255, 0))
        base, (r, g, b), a = 128, (255, 64, 32), 191 / 255
        mixed = lambda f: tuple(round(min(255, max(0, f(c / 255 * a, c / 255)) * 255)) for c in (r, g, b))
        d = base / 255
        for mode, blend in enumerate((
                lambda s, c: s + d * (1 - a), lambda s, c: s + d, lambda s, c: d * c + d * (1 - a),
                lambda s, c: c, lambda s, c: s + d * (1 - s), lambda s, c: d * (1 - a),
                lambda s, c: max(d, s), lambda s, c: min(d, 1 - a + s), lambda s, c: d - s)):
            near((9 + mode * 20, 100), mixed(blend), 2)
        # Children by height, then the higher layer, and what a parent hands on.
        near((252, 15), (255, 0, 0)), near((252, 25), (0, 255, 0)), near((264, 14), (0, 0, 255))
        near((300, 20), (0, 64, 64), 2)
        assert image.crop((0, 120, 60, 140)).getextrema()[0][1] == 255


def sharp():
    for renderer, image, _ in compare("sharp", Path.cwd()):
        zoom = image.width // 320
        assert image.size == ((1920, 1080) if renderer == "gl" else (320, 180))
        def at(x, y):
            return image.getpixel((int(x * zoom), int(y * zoom)))
        assert at(220, 35) == (64, 192, 128) and at(198, 35) == (0, 0, 0)
        # Two cameras in their own parts of the canvas. The first one is turned.
        assert at(230.5, 150) == (255, 0, 0) and at(210, 130.5) == (32, 32, 64)
        assert at(310, 130.5) == (255, 0, 0) and at(290.5, 150) == (32, 32, 64)
        assert at(199, 130) == (0, 0, 0) and at(255, 99) == (0, 0, 0)
        if renderer != "gl":
            continue
        assert at(285, 15) == (0, 0, 255) and at(285, 25) == (0, 255, 0) and at(301, 20) == (0, 0, 0)
        # The edge of the circle follows the pixels of the screen, with grays in between.
        grays = 0
        for y in range(int(45 * zoom), int(136 * zoom), 7):
            row = [image.getpixel((x, y))[0] for x in range(81 * zoom)]
            edge = next(x for x, v in enumerate(row) if v > 127)
            ideal = 80.5 * zoom - (max(0, (50.5 * zoom) ** 2 - (y + 0.5 - 90.5 * zoom) ** 2)) ** 0.5
            assert abs(edge - ideal) < 1.6, (y, edge, ideal)
            grays += any(0 < v < 255 for v in row)
        assert grays > 40, grays
    # Turning both off again leaves the pixels of the canvas.
    body = ('window(64, 48, "test", 2); SETUP clear(0x112233); circle(20, 20, 9, 0xff8800); '
            'line(3, 38, 56, 30, 0xff2200); text("a", 40, 8, 0xffffff, 1); present()')
    pictures = []
    for setup in ("", "gfx.sharp(); gfx.antialias(8); gfx.sharp(1); gfx.antialias(1);"):
        Path("off.rook").write_text("import game\nimport game.graphics as gfx\nfn main() { " +
                                    body.replace("SETUP", setup).replace("; ", "\n") + " }\n")
        run(rook, "run", "off.rook", "--headless", "--renderer", "gl", "--frames", 1,
            "--screenshot", "off.png")
        pictures.append(Path("off.png").read_bytes())
    assert pictures[0] == pictures[1]


def resources():
    folder = Path.cwd() / "assets"
    folder.mkdir()
    Image.new("RGB", (260, 140), (16, 22, 46)).save(folder / "sky.jpg")
    (folder / "project.json").write_text('{"levels":[{"score":50}]}')
    shutil.copy(repo / "examples/shared/chime.wav", folder)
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
        shapes()
        sharp()
        replay = repo / "tests/cases/edit.input"
        for _, image, _ in compare("edit", Path.cwd(), ("--input", replay), frames=20):
            assert image.getpixel((22, 18)) != (24, 34, 54), "selection highlight"
        replay = repo / "tests/cases/widgets.input"
        for _, image, _ in compare("widgets", Path.cwd(), ("--input", replay), frames=16):
            assert image.getpixel((26, 41)) == (96, 226, 187)  # checked
            assert image.getpixel((255, 28)) == (96, 226, 187)  # selected tab
            assert image.getpixel((180, 70)) == (36, 48, 71)
            assert image.getpixel((168, 74)) == (16, 21, 34)  # clipped below viewport
