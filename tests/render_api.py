"""Check the Rook, bytecode and both native paths against the same input on each backend."""
import io
import itertools
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops

rook, vm = sys.argv[1:3]
half = sys.argv[3] if len(sys.argv) > 3 else ""
repo = Path(__file__).resolve().parents[1]


def run(*args, status=0):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=210)
    if result.returncode != status:
        raise AssertionError(f"{args}\n{result.stdout}\n{result.stderr}")
    return result


def compare(name, assets, extra=(), frames=1, entry=None):
    source = entry or repo / "tests/cases" / f"{name}.rk"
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


def ui_pixels():
    assets = repo / "examples/shared"
    for renderer, image, stats in compare("ui_pixels", assets, frames=7):
        scale = 3 if renderer == "gl" else 1
        assert image.size == (120 * scale, 80 * scale)
        assert image.getpixel((7 * scale, 7 * scale)) == (221, 34, 17)
        assert image.getpixel((95 * scale, 12 * scale)) == (255, 204, 0)
        assert image.getpixel((31 * scale, 32 * scale)) == (0, 136, 68)
        if renderer == "gl":
            # A hairline survives rounding. Turning alignment off leaves it between pixels.
            assert [x for x in range(160, 230) if image.getpixel((x, 160)) == (0, 255, 255)] == [181]
            assert any(17 < v < 255 for v, _, _ in image.crop((18, 132, 78, 192)).getdata())
            # Small paths have as many shades as letters, and overlaps count once.
            cross = list(image.crop((252, 132, 324, 204)).getdata())
            assert all(abs(r + b - 255) <= 2 and g < 2 for r, g, b in cross)
            assert len({r for r, _, _ in cross}) > 20
            assert image.getpixel((288, 162)) == (255, 0, 0)
            assert stats["readbacks"] == 1
            os.environ["CASTREL_LOSE_CONTEXT"] = "5"
            try:
                result = run(vm, "ui_pixels.rbc", "--headless", "--assets", assets, "--renderer",
                             "gl", "--frames", 7, "--screenshot", "recovered.png")
                assert "restoring graphics" in result.stderr
                assert Image.open("recovered.png").convert("RGB").tobytes() == image.tobytes()
            finally:
                del os.environ["CASTREL_LOSE_CONTEXT"]


def canvas():
    for renderer, image, stats in compare("canvas", repo / "examples/shared"):
        assert image.size == (144, 100)
        assert image.getpixel((129, 11)) == (0, 255, 0)
        assert image.getpixel((120, 40)) == (255, 0, 255)
        assert image.getpixel((119, 40)) != (255, 0, 255)
        shown = [(x, y) for x in range(126, 144) for y in range(78, 100) if image.getpixel((x, y)) == (0, 255, 255)]
        assert shown == [(x, y) for x in range(132, 136) for y in range(84, 90)], shown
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
        path = Path("invalid.rk")
        path.write_text('import game\nimport game.graphics as gfx\nfn main() { window(4,4,"",1); '
                        + calls + ' }\n')
        assert expected in run(rook, "run", path, "--headless", status=1).stderr


def batches():
    """A batch draws the same pixels as its parts, with fewer calls."""
    assets = repo / "examples/shared"
    source = repo / "tests/cases/batches.rk"
    parts = Path("parts.rk")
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
        path = Path("invalid.rk")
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


def letters():
    folder = Path("letters-assets")
    folder.mkdir()
    shutil.copy("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", folder / "test.ttf")
    Image.new("RGB", (8, 8), (255, 0, 255)).save(folder / "icon.png")
    # A box and half a box, as letters.
    page = Image.new("RGBA", (16, 8))
    page.paste((255, 255, 255, 255), (0, 0, 4, 8))
    page.paste((255, 255, 255, 255), (8, 4, 12, 8))
    page.save(folder / "tiny.png")
    lines = [("info", 'face="Tiny pixels" size=-8 bold=0'), ("common", "lineHeight=10 base=8 pages=1"),
             ("page", 'id=0 file="tiny.png"'), ("chars", "count=2"),
             ("char", "id=65   x=0 y=0 width=4 height=8 xoffset=0 yoffset=0 xadvance=5 page=0 chnl=15"),
             ("char", "id=66   x=8 y=4 width=4 height=4 xoffset=0 yoffset=4 xadvance=5 page=0 chnl=15"),
             ("kernings", "count=1"), ("kerning", "first=65 second=66 amount=-1")]
    (folder / "tiny.fnt").write_text("".join(f"{name} {rest}\n" for name, rest in lines))
    quoted = [(name, re.sub(r'=(-?\w+)', r'="\1"', rest)) for name, rest in lines]
    (folder / "tiny-xml.fnt").write_text('<?xml version="1.0"?><font>' + "".join(
        f"<{name} {rest}/>" for name, rest in quoted) + "</font>")
    for renderer, image, _ in compare("letters", folder):
        def box(area, test):
            found = [(x, y) for x in range(area[0], area[2]) for y in range(area[1], area[3])
                     if test(image.getpixel((x, y)))]
            xs, ys = [p[0] for p in found], [p[1] for p in found]
            return (min(xs), min(ys), max(xs) + 1, max(ys) + 1) if found else None
        bright = lambda c: min(c) > 127
        small, large = box((4, 0, 20, 24), bright), box((20, 0, 98, 98), bright)
        for a, b in zip((small[2] - small[0], small[3] - small[1]), (large[2] - large[0], large[3] - large[1])):
            assert abs(b - a * 5) <= 5, (renderer, small, large)
        # The upright strokes stay sharp although each unit covers five pixels.
        row = [image.getpixel((x, large[1] + 8))[0] for x in range(20, 98)]
        assert sum(20 < v < 235 for v in row) <= 6, (renderer, row)
        for left in (100, 130):
            red = box((left, 0, left + 28, 50), lambda c: c[0] > 127 and c[1] < 90)
            white = box((left, 0, left + 28, 50), bright)
            assert white and all(2 <= abs(r - w) <= 4 for r, w in zip(red, white)), (renderer, red, white)
        assert box((155, 0, 200, 40), lambda c: c == (0, 255, 0)) == (160, 10, 168, 18), renderer
        assert image.getpixel((165, 12)) == (0, 0, 0) and image.getpixel((165, 15)) == (0, 255, 0)
        gold = lambda c: c[0] > 200 and 150 < c[1] < 210 and c[2] < 90
        assert box((4, 110, 134, 170), gold) and box((4, 110, 134, 170), lambda c: c == (255, 0, 255))
        # Only the first letters of the second copy.
        assert box((170, 110, 320, 170), gold)[2] < 240
        assert not box((170, 110, 320, 170), lambda c: c == (255, 0, 255))
    for body, message in (
            ('rich.RichText(text.load("test.ttf", 9), "<none>a</>").draw(0, 0)', "unknown style <none>"),
            ('rich.RichText(text.load("test.ttf", 9), "a</>").draw(0, 0)', "nothing to end"),
            ('rich.RichText(text.load("test.ttf", 9), "<#12>a").draw(0, 0)', "expected a color"),
            ('text.bitmap("test.ttf")', "needs a .fnt"), ('text.load("bad.fnt", 9)', "outside its image")):
        (folder / "bad.fnt").write_text((folder / "tiny.fnt").read_text().replace("x=8", "x=14"))
        Path("bad.rk").write_text("import game\nimport game.richtext as rich\nimport game.text as text\n"
                                    'fn main() { window(32, 32, "bad", 1); ' + body + " }")
        assert message in run(rook, "run", "bad.rk", "--headless", "--assets", folder, status=1).stderr, message


def filters():
    folder = Path("filters-assets")
    folder.mkdir()
    # Moves everything to the left by its whole amount, and not up or down.
    Image.new("RGB", (4, 4), (255, 128, 0)).save(folder / "right.png")
    ramp = Image.new("RGBA", (16, 16))
    ramp.paste((255, 255, 255, 255), (0, 0, 8, 16))
    ramp.save(folder / "half.png")
    pictures = []
    for renderer, image, _ in compare("filters", folder):
        pictures.append(image)
        at = image.getpixel
        def near(place, color, slack=5):
            assert max(abs(a - b) for a, b in zip(at(place), color)) <= slack, (renderer, place, at(place), color)
        # Blur keeps the middle, softens the edge, and ends.
        near((30, 30), (255, 255, 255)), near((30, 1), (0, 0, 0))
        row = [at((x, 30))[0] for x in range(4, 31)]
        assert row == sorted(row) and any(60 < v < 200 for v in row), (renderer, row)
        # A glow around the shape, brighter close by.
        near((90, 30), (255, 255, 255)), near((90, 5), (0, 0, 0), 12)
        assert at((90, 18))[0] > at((90, 13))[0] > at((90, 9))[0] > 0 and at((90, 18))[2] == 0, renderer
        # A sharp shadow below, and an outline all around.
        near((168, 48), (0, 0, 255)), near((150, 30), (255, 255, 255)), near((132, 12), (0, 0, 0))
        near((210, 18), (255, 0, 0)), near((210, 30), (255, 255, 255)), near((198, 30), (255, 0, 0))
        near((210, 15), (0, 0, 0)), near((222, 30), (255, 0, 0))
        # Displacement and masks.
        near((252, 30), (255, 255, 255)), near((268, 30), (0, 0, 0))
        near((30, 90), (255, 255, 255)), near((22, 82), (0, 0, 0)), near((30, 81), (255, 255, 255))
        near((85, 90), (0, 255, 0)), near((95, 90), (0, 0, 0))
        # Colors.
        for x, color in ((130, (0, 128, 191)), (150, (128, 64, 32)), (170, (159, 159, 159)),
                         (190, (255, 255, 255)), (210, (129, 111, 0))):
            near((x, 90), color)
        # Half of the group shows the canvas below. The shapes do not show each other.
        near((250, 90), (128, 0, 128)), near((262, 90), (0, 128, 128)), near((272, 90), (0, 0, 255))
        # A glow that adds, clipped on its right side.
        near((30, 150), (255, 255, 100)), near((47, 150), (0, 0, 100))
        assert at((17, 150))[0] > 20
        # Filters inside of filters, a mask with push and pop, and one filter after another.
        near((90, 150), (255, 0, 0)), near((78, 150), (0, 0, 255)), near((74, 150), (0, 0, 0))
        near((150, 150), (0, 255, 0)), near((141, 141), (0, 0, 0)), near((190, 150), (255, 255, 0))
        near((210, 150), (255, 255, 255)), near((221, 150), (255, 0, 0)), near((225, 150), (0, 0, 255))
    difference = ImageChops.difference(*pictures)
    # Only the borders of the round masks follow other pixels.
    different = sum(max(pixel) > 24 for pixel in difference.getdata())
    assert different < 140, different
    for body, message in (
            ("filters.begin([filters.blur(300)])", "0 to 256"),
            ("gfx.pop()", "unbalanced"),
            ("filters.begin([filters.blur(3)]); present()", "finish the filter"),
            ("filters.begin([filters.displace(99, 3, 3)])", "invalid texture"),
            ("filters.begin([filters.matrix([1])])", "20 numbers")):
        Path("bad.rk").write_text("import game\nimport game.filters as filters\nimport game.graphics as gfx\n"
                                    'fn main() { window(32, 32, "bad", 1); ' + body + " }")
        for renderer in ("software", "gl"):
            assert message in run(rook, "run", "bad.rk", "--headless", "--renderer", renderer,
                                  status=1).stderr, message


def tones():
    folder = Path("tones-assets")
    folder.mkdir()
    ramp = Image.new("RGBA", (16, 16))
    ramp.paste((255, 255, 255, 255), (0, 0, 8, 16))
    ramp.save(folder / "half.png")
    warm = Image.new("RGBA", (16, 16))
    warm.putdata([(255, x * 15, y * 9, 255 - x * 6) for y in range(16) for x in range(16)])
    warm.save(folder / "warm.png")
    def wanted(x, y):
        color, alpha = [1, x * 15 / 255, y * 9 / 255], (255 - x * 6) / 255
        gray = sum(c * part for c, part in zip(color, (0.299, 0.587, 0.114)))
        color = [min(1, gray * 0.45 + c * 0.55) for c in color]
        color = [c * 0.75 + tint / 255 * 0.25 for c, tint in zip(color, (0x8f, 0xe8, 0xff))]
        return [c * 255 * alpha + below * (1 - alpha) for c, below in zip(color, (0x20, 0x30, 0x40))]

    for renderer, image, stats in compare("tones", folder):
        left, right = image.crop((0, 0, 160, 70)), image.crop((160, 0, 320, 70))
        worst = max(max(pixel) for pixel in ImageChops.difference(left, right).getdata())
        assert worst <= 2, (renderer, worst)
        assert len(set(left.getdata())) > 100, renderer
        if renderer == "gl":
            # Pictures with the same filters share one call.
            assert stats["draws"] < 60, stats
            # SDL 3.4 darkens translucent images on a transparent surface, so only OpenGL is exact.
            for x, y in itertools.product(range(16), range(16)):
                for left, top in ((10, 10), (8, 80), (296, 80)):
                    pixel = image.getpixel((left + x, top + y))
                    assert all(abs(a - b) <= 2 for a, b in zip(pixel, wanted(x, y))), (x, y, pixel, wanted(x, y))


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
        Path("off.rk").write_text("import game\nimport game.graphics as gfx\nfn main() { " +
                                    body.replace("SETUP", setup).replace("; ", "\n") + " }\n")
        run(rook, "run", "off.rk", "--headless", "--renderer", "gl", "--frames", 1,
            "--screenshot", "off.png")
        pictures.append(Path("off.png").read_bytes())
    assert pictures[0] == pictures[1]
    # A canvas as large as the window puts letters on whole pixels, so the same letter always looks the same.
    Path("letters.rk").write_text("""import game
import game.graphics as gfx
import game.text as fonts
fn main() {
    window(400, 80, "test", 1)
    gfx.scaleMode("window")
    gfx.windowZoom(1.5)
    gfx.sharp()
    let font = fonts.load("font.ttf", 13)
    clear(0)
    for i in 0..8 { font.draw("e", 10 + i * 20.3, 12, gfx.Color(0xffffff)) }
    present()
}
""")
    shutil.copy(repo / "examples/editor/assets/jetbrains-mono.ttf", "font.ttf")
    run(rook, "run", "letters.rk", "--headless", "--renderer", "gl", "--frames", 1, "--assets", ".",
        "--screenshot", "letters.png")
    image = Image.open("letters.png").convert("L")
    looks = set()
    for i in range(8):
        left = round((10 + i * 20.3) * 1.5) - 8
        cell = image.crop((left, 0, left + 30, image.height))
        looks.add(cell.crop(cell.getbbox()).tobytes())
    assert len(looks) == 1, len(looks)


def sprays():
    os.environ["CASTREL_LOSE_CONTEXT"] = "2"
    folder = Path.cwd() / "spray"
    folder.mkdir()
    strip = Image.new("RGB", (32, 8))
    for i, color in enumerate(((255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0))):
        strip.paste(color, (i * 8, 0, i * 8 + 8, 8))
        strip.paste((255, 255, 255), (i * 8, 0, i * 8 + 8, 2))
    strip.save(folder / "strip.png")
    (folder / "plain.json").write_text(
        '{"size": 2, "colors": [{"at": 0, "color": "#ff0000"}, {"at": 0.5, "color": "#00ff00"}]}')
    (folder / "strip.json").write_text(
        '{"image": "strip.png", "columns": 4, "lifetime": 4, "speed": 0, "size": 16, '
        '"colors": [{"at": 0, "color": "#ffffff"}]}')
    for renderer, image, _ in compare("sprays", folder, frames=3):
        expected = {
            (20, 20): (0, 255, 0), (12, 12): (0, 255, 0), (28, 28): (0, 255, 0), (32, 20): (0, 0, 0),
            (60, 20): (0, 0, 255), (60, 13): (255, 255, 255), (60, 27): (0, 0, 255),
            (100, 13): (0, 0, 255), (100, 27): (255, 255, 255),
            (140, 20): (255, 255, 255), (130, 0): (0, 0, 0),
            (170, 40): (0, 255, 255), (152, 44): (0, 255, 255), (170, 47): (0, 0, 0),
            # Ten pixels for each unit of the 3D scene.
            (40, 80): (0, 255, 0), (40, 95): (0, 0, 0), (60, 80): (0, 0, 0),
            (100, 80): (255, 255, 0), (85, 80): (0, 0, 0),
            (150, 80): (255, 0, 255), (150, 95): (0, 0, 0), (180, 80): (0, 0, 0)}
        found = {at: image.getpixel(at) for at in expected}
        assert found == expected, (renderer, {k: v for k, v in found.items() if v != expected[k]})
    del os.environ["CASTREL_LOSE_CONTEXT"]


def forms():
    folder = Path.cwd() / "form files"
    folder.mkdir()
    (folder / "note.txt").write_text("hello")
    (folder / "b c.png").write_bytes(b"x")
    replay = folder / "forms.input"
    replay.write_text((repo / "tests/cases/forms.input").read_text().replace("DIR", str(folder).replace(" ", "%20")))
    for _, image, _ in compare("forms", folder, ("--input", replay), frames=30):
        assert image.getpixel((60, 80)) == (24, 34, 54) and image.getpixel((60, 65)) == (255, 170, 48)
        assert image.getpixel((40, 90)) == (48, 80, 160) and image.getpixel((104, 40)) == (24, 34, 54)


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


def editor():
    replay = repo / "tests/cases/code.input"
    for _, image, _ in compare("code", Path.cwd(), ("--input", replay), frames=40):
        assert image.getpixel((30, 5)) == (24, 34, 54)
        keyword = [image.getpixel((x, y)) for x in range(34, 46) for y in range(1, 11)]
        assert (255, 154, 107) in keyword, "a keyword has its color"
    replay = repo / "tests/cases/code_tabs.input"
    for _, image, _ in compare("code_tabs", Path.cwd(), ("--input", replay), frames=14):
        background = image.getpixel((315, 1))
        rows = [[image.getpixel((x, y)) != background for y in range(row * 11, row * 11 + 11) for x in range(30, 200)] for row in range(5)]
        assert any(rows[0]) and all(row == rows[0] for row in rows), "tabs and spaces look the same"


def controls():
    replay = Path("secret.input")
    replay.write_text("0 text=two%20words\n1 ctrl a\n2 ctrl c\n3 left\n4 ctrl right\n5 backspace\n6\n")
    for _, image, _ in compare("secret", Path.cwd(), ("--input", replay), frames=8):
        rows = [image.crop((0, y, 160, y + 30)).tobytes() for y in (0, 30)]
        assert rows[0] == rows[1], "other letters look different"
    replay = repo / "tests/cases/edit.input"
    for _, image, _ in compare("edit", Path.cwd(), ("--input", replay), frames=20):
        assert image.getpixel((22, 18)) != (24, 34, 54), "selection highlight"
    replay = repo / "tests/cases/widgets.input"
    for _, image, _ in compare("widgets", Path.cwd(), ("--input", replay), frames=16):
        assert image.getpixel((26, 41)) == (96, 226, 187)  # checked
        assert image.getpixel((255, 28)) == (96, 226, 187)  # selected tab
        assert image.getpixel((180, 70)) == (36, 48, 71)
        assert image.getpixel((168, 74)) == (16, 21, 34)  # clipped below viewport


if __name__ == "__main__":
    halves = {"ui": (ui_pixels,), "basics": (canvas, batches, resources, shapes, controls, editor),
              "effects": (letters, filters, tones, sprays, forms, sharp)}
    with tempfile.TemporaryDirectory(prefix="castrel-api-") as directory:
        os.chdir(directory)
        for test in halves[half]:
            test()
