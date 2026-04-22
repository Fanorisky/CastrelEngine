"""Check RKSL: diagnostics, artifacts, and shaders on a real driver in both profiles."""
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops

rook, vm, rkslc = map(str, sys.argv[1:])
repo = Path(__file__).resolve().parents[1]
shaders = repo / "tests/cases/shaders"


def run(*args, status=0, **env):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=120,
                            env={**os.environ, **env}, encoding="utf-8")
    assert result.returncode == status, (args, result.returncode, result.stdout, result.stderr)
    return result


SPRITE = "fragment fn main(input: SpriteInput) -> Vec4 { %s }"
WHITE = SPRITE % "return Vec4(1)"
REJECTED = [
    ("", "expected 'shader'"),
    ("shader A { fn f() {} }", "1:1: the shader needs a fragment fn main"),
    ("shader A { %s" % WHITE, "expected uniform, varying"),
    ("shader A { %s } shader B {}" % WHITE, "a file holds one shader"),
    ("shader A { uniform a_: Vec5\n%s }" % WHITE, "1:24: unknown type 'Vec5'"),
    ("shader A { uniform __a: Int\n%s }" % WHITE, "double '__'"),
    ("shader A { uniform a: Int\nuniform a: Int\n%s }" % WHITE, "2:9: 'a' already exists"),
    ("shader A { uniform texture: Vec4\n%s }" % WHITE, "'texture' is reserved"),
    ("shader A { uniform a: Vec2 = Vec2(1, 2, 3)\n%s }" % WHITE, "Vec2 needs 2 components, not 3"),
    ("shader A { uniform a: Float = sin(1)\n%s }" % WHITE, "literals and constructors"),
    ("shader A { uniform a: Float\nconst B = a\n%s }" % WHITE, "a constant cannot read 'a'"),
    ("shader A { varying a: Vec2\n%s }" % WHITE, "1:20: a varying needs a vertex stage"),
    ("shader A { varying a: Int\n%s }" % WHITE, "a varying is a Float or a vector"),
    ("shader A { fragment fn main(input: SpriteInput) { } }", "the fragment stage returns Vec4"),
    ("shader A { fragment fn main() -> Vec4 { return Vec4(1) } }", "takes one SpriteInput"),
    ("shader A { vertex fn main(input: SurfaceVertex) -> Vec3 { return input.position }\n%s }" % WHITE,
     "takes one SpriteVertex to match SpriteInput"),
    ("shader A { vertex fn main(input: SpriteVertex) -> Vec3 { return Vec3(1) }\n%s }" % WHITE,
     "returns the position as Vec2"),
    ("shader A { vertex fn main(input: SpriteVertex) -> Vec2 { return ddx(input.uv) }\n%s }" % WHITE,
     "ddx() only works in the fragment stage"),
    ("shader A { fn f() { discard }\nvertex fn main(input: SpriteVertex) -> Vec2 { f()\nreturn input.uv }\n%s }"
     % WHITE, "1:21: discard only works in the fragment stage"),
    ("shader A { varying a: Vec2\nvertex fn main(input: SpriteVertex) -> Vec2 { return a }\n%s }" % WHITE,
     "reading a varying only works in the fragment stage"),
    ("shader A { varying a: Vec2\nvertex fn main(input: SpriteVertex) -> Vec2 { return input.uv }\n%s }"
     % (SPRITE % "a = input.uv\nreturn Vec4(1)"), "only the vertex stage function can write a varying"),
    ("shader A { fn f(x: Float) -> Float { return g(x) }\nfn g(x: Float) -> Float { return f(x) }\n%s }"
     % WHITE, "calls itself"),
    ("shader A { fn f(x: Sampler2D) {}\n%s }" % WHITE, "a function cannot take a sampler"),
    ("shader A { fn f(x: SurfaceInput) {}\n%s }" % WHITE, "does not belong to a sprite shader"),
    ("shader A { %s }" % (SPRITE % "if input.uv.x > 0 { return Vec4(1) }"), "on every path"),
    ("shader A { %s }" % (SPRITE % "let a = 1\na = 2\nreturn Vec4(1)"), "Declare it with var"),
    ("shader A { %s }" % (SPRITE % "input.uv = Vec2(1)\nreturn Vec4(1)"), "stage input is read-only"),
    ("shader A { %s }" % (SPRITE % "var a = Vec2(1)\na.xx = Vec2(2)\nreturn Vec4(1)"), "component twice"),
    ("shader A { %s }" % (SPRITE % "return Vec4(input.uv.z)"), "Vec2 has no component 'z'"),
    ("shader A { %s }" % (SPRITE % "return input.uv"), "'main' needs Vec4, not Vec2"),
    ("shader A { %s }" % (SPRITE % "let i = 2\nreturn input.color * i"), "Convert the Int with float()"),
    ("shader A { %s }" % (SPRITE % "return input.color * input.uv"), "cannot use '*' with Vec4 and Vec2"),
    ("shader A { %s }" % (SPRITE % "return input.color[4]"), "the index is outside Vec4"),
    ("shader A { %s }" % (SPRITE % "return clamp(input.color, 0, input.color)"), "clamp() needs Vec4"),
    ("shader A { %s }" % (SPRITE % "return blur(input.color)"), "unknown function 'blur'"),
    ("shader A { %s }" % (SPRITE % "break\nreturn Vec4(1)"), "needs a loop"),
    ("shader A { %s }" % (SPRITE % "let a = 1\nlet a = 2\nreturn Vec4(1)"), "already exists in this scope"),
    ("shader A { %s }" % (SPRITE % "return Vec4(1.e)"), "Int has no field"),
    ("shader A { %s }" % (SPRITE % "return Vec4(9999999999)"), "integers must fit in 32 bits"),
    ("shader A { %s }" % (SPRITE % "return Vec4(1e39)"), "outside the Float range"),
    ("shader A { %s }" % (SPRITE % ("return Vec4(" + "(" * 90 + "1" + ")" * 91)), "nested too deeply"),
    ("shader A { /* %s }" % WHITE, "unterminated comment"),
    ("shader A { uniform a: Float \u00e9\n%s }" % WHITE, "ASCII"),
    ("".join(["shader A {"] + [f"uniform s{i}: Sampler2D\n" for i in range(9)] + [WHITE, "}"]),
     "up to 8 samplers"),
]


def compiler():
    assert "RKSL 1" in run(rkslc, "--version").stdout
    for source, message in REJECTED:
        Path("bad.rksl").write_text(source, encoding="utf-8")
        error = run(rkslc, "bad.rksl", status=1).stderr
        assert message in error and re.match(r"bad\.rksl:\d+:\d+: ", error), (source, error)

    source = shaders / "semantics.rksl"
    run(rkslc, source, "-o", "a.json")
    first = Path("a.json").read_bytes()
    os.utime("a.json", (1, 1))
    run(rkslc, source, "-o", "a.json")
    assert os.stat("a.json").st_mtime == 1, "a current artifact was written again"
    info = json.loads(first)
    assert info["kind"] == "sprite" and info["texture"] and info["vertexStage"]
    uniforms = {u["name"]: u for u in info["uniforms"]}
    assert uniforms["count"]["type"] == "Int" and uniforms["count"]["default"] == [-7]
    assert uniforms["view"]["default"] == [2 if i % 5 == 0 else 0 for i in range(16)]
    assert uniforms["image"]["stages"] == ["fragment"] and "default" not in uniforms["image"]
    assert [v["name"] for v in info["varyings"]] == ["corner", "fixed"]

    changed = Path("changed.rksl")
    changed.write_text(source.read_text() + "// note\n")
    run(rkslc, changed, "-o", "a.json")
    assert json.loads(Path("a.json").read_bytes())["key"] != info["key"], "stale artifact"
    # An artifact compiles to itself, and another version is refused.
    Path("b.json").write_bytes(first)
    run(rkslc, "b.json", "-o", "c.json")
    assert Path("c.json").read_bytes() == first
    Path("b.json").write_bytes(first.replace(b'"rksl": 1', b'"rksl": 99'))
    assert "another compiler version" in run(rkslc, "b.json", status=1).stderr

    # The reference compiler checks every stage of both profiles where it is installed.
    if validator := shutil.which("glslangValidator"):
        for path in shaders.glob("*.rksl"):
            stages = [("vertex", "vert"), ("fragment", "frag")]
            if '"depth"' in (run(rkslc, path, "-o", "all.json"), Path("all.json").read_text())[1]:
                stages.append(("depth", "frag"))
            for profile in ("glsl330", "gles300"):
                for stage, suffix in stages:
                    code = Path(f"stage.{suffix}")
                    code.write_text(run(rkslc, path, "--emit", profile, stage).stdout)
                    run(validator, code)


def frame(command, renderer, assets, *extra, frames=2, **env):
    path = Path("frame.png")
    path.unlink(missing_ok=True)
    result = run(*command, "--headless", "--renderer", renderer, "--frames", frames, "--screenshot",
                 path, "--assets", assets, *extra, **env)
    assert result.stdout == "ok\n", result.stdout
    return Image.open(io.BytesIO(path.read_bytes())).convert("RGB")


def close(a, b, tolerance):
    return max(high for low, high in ImageChops.difference(a, b).getextrema()) <= tolerance


def staged():
    assets = Path("assets")
    shutil.copytree(shaders, assets)
    pair = Image.new("RGBA", (2, 1))
    pair.putdata([(255, 0, 0, 255), (0, 0, 255, 255)])
    pair.save(assets / "pair.png")
    (assets / "note.txt").write_bytes("\ufeffhéllo\n".encode())
    return assets


def sprites(assets):
    source = repo / "tests/cases/shader.rook"
    run(rook, "build", source, "-o", "shader.rbc")
    run(rook, "build", "shader.rbc", "--native", "-o", "shader")
    images = [frame(command, "gl", assets) for command in
              ((rook, "run", source), (vm, "shader.rbc"), (Path("shader").resolve(),))]
    image = images[0]
    assert all(close(image, other, 0) for other in images)
    assert image.getpixel((12, 12)) == image.getpixel((29, 29)) == (0, 255, 0), "RKSL semantics"
    assert image.getpixel((12, 34)) == (0, 255, 0), "gfx.pop() restores the outer shader"
    assert image.getpixel((45, 15)) == (32, 32, 32) and image.getpixel((55, 15)) == (255, 128, 0)
    assert image.getpixel((75, 15)) == (255, 128, 0), "a uniform changed between draws"
    r, g, b = image.getpixel((95, 25))
    assert (r, g) == (16, 16) and 142 <= b <= 144, "copied shader and blending"
    left, right = image.crop((36, 38, 57, 80)), image.crop((56, 38, 77, 80))
    assert close(left, right, 0) and len(left.getcolors(9999)) == 6, "the plain shader changes sprites"
    # Desktop drivers accept OpenGL ES sources too, so both profiles can draw here.
    assert close(image, frame((rook, "run", source), "gl", assets, CASTREL_SHADER_PROFILE="gles300"), 1)
    lost = frame((rook, "run", source), "gl", assets, frames=4, CASTREL_LOSE_CONTEXT="2")
    assert close(image, lost, 0), "restored shaders differ"
    frame((rook, "run", source), "software", assets)

    # Packaged games carry artifacts under the original names.
    packed = Path("packed")
    shutil.copytree(assets, packed)
    for path in packed.glob("*.rksl"):
        run(rkslc, assets / path.name, "-o", path)
    assert close(image, frame((rook, "run", source), "gl", packed), 0)


def surfaces(assets):
    source = repo / "tests/cases/surface_shader.rook"
    command = rook, "run", source

    def draw(mode, renderer="gl", **env):
        return frame(command, renderer, assets, "--", mode, **env)

    plain = draw("none")
    # Dark floor pixels in front of the box belong to its shadow.
    assert close(plain, draw("same"), 0), "an unchanged surface looks different"
    assert close(plain, draw("same", CASTREL_SHADER_PROFILE="gles300"), 1)
    holes, flat = draw("holes"), draw("flat")
    changed = ImageChops.difference(plain, holes).getbbox()
    assert changed, "discard and emission"
    assert any(g > r + 60 for _, (r, g, b) in holes.getcolors(99999)), "emission"
    assert (255, 0, 255) in [color for _, color in flat.getcolors(99999)], "final colors"
    rows = [y for y in range(90) for x in range(120) if flat.getpixel((x, y)) == (255, 0, 255)]
    assert min(rows) < changed[1] - 5, "the vertex stage lifts the box"
    mirror = draw("mirror")
    expected = plain.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    assert close(expected, mirror, 0) and mirror.getpixel((115, 3)) == (255, 0, 0)
    assert close(draw("none", "software"), draw("holes", "software"), 0)
    assert close(draw("none", "software"), draw("mirror", "software"), 0)
    assert close(draw("holes"), draw("holes", CASTREL_LOSE_CONTEXT="1"), 0)


def misuse(assets):
    path = Path("misuse.rook")
    for code, message in [
        ('shader.load("missing.rksl")', "asset unavailable"),
        ('shader.load("broken.rksl")', "broken.rksl:1:1: expected 'shader'"),
        ('shader.load("same.rksl").use()', "same.rksl is a surface shader, not a sprite shader"),
        ('shader.load("plain.rksl").apply()', "not a screen shader"),
        ('shader.load("shift.rksl").setFloat("size", 1)', "shift.rksl: no uniform 'size'"),
        ('shader.load("shift.rksl").setFloat("tint", 1)', "uniform 'tint' is Vec4, not Float"),
        ('shader.load("shift.rksl").setMatrix("tint", [1.0])', "wrong number of values"),
        ('let s = shader.load("plain.rksl"); s.dispose(); s.use(); let t = shader.Shader(1); t.use()',
         "invalid shader handle"),
    ]:
        (assets / "broken.rksl").write_text("nothing")
        path.write_text("import game\nimport game.shader as shader\nfn main() { window(8, 8, \"\", 1); "
                        + code + " }\n")
        for renderer in ("software", "gl"):
            error = run(rook, "run", path, "--headless", "--renderer", renderer, "--assets", assets,
                        status=1).stderr
            assert message in error, (code, error)


def reload(assets):
    source = Path("reload.rook")
    source.write_text("""import game
import game.shader as shader
import game.graphics as gfx
import game.display as display
import fs
import core
fn exists(path: String) -> Bool { return match fs.exists(path) { Ok(found) => found, Err(_) => false } }
fn main() {
    window(8, 8, "", 1)
    let look = shader.load("live.rksl")
    var shots = 0
    while running() {
        look.setFloat("level", 1)
        gfx.push(); look.use(); gfx.rectangle(0, 0, 8, 8, gfx.Color()); gfx.pop()
        if exists("shoot") {
            shots += 1
            display.screenshot("shot${shots}.png")
            fs.remove("shoot")
        }
        present()
    }
}
""")
    live = assets / "live.rksl"

    def write(body, uniform="uniform level: Float\n"):
        live.write_text("shader Live { " + uniform + SPRITE % body + " }")

    write("return Vec4(level, 0, 0, 1)")
    log = Path("reload.log")
    with log.open("a") as output:
        game = subprocess.Popen([rook, "run", str(source), "--headless", "--renderer", "gl", "--assets",
                                 str(assets), "--frames", "1000000000"], stderr=output,
                                env={**os.environ, "ROOK_WATCH": "1"})
    count = 0

    def wait(done):
        limit = time.monotonic() + 60
        while not done():
            assert game.poll() is None and time.monotonic() < limit, log.read_text()
            time.sleep(0.02)

    def color(message=""):
        nonlocal count
        wait(lambda: message in log.read_text())
        log.write_text("")
        count += 1
        Path("shoot").touch()
        wait(lambda: not Path("shoot").exists())
        return Image.open(f"shot{count}.png").convert("RGB").getpixel((4, 4))

    try:
        assert color() == (255, 0, 0)
        write("return Vec4(0, level, 0, 1)")
        assert color("reloaded live.rksl") == (0, 255, 0)
        write("return Vec3(0)")
        assert color("keeping asset live.rksl: live.rksl:2:55: 'main' needs Vec4, not Vec3") == (0, 255, 0)
        live.write_text((assets / "same.rksl").read_text())
        assert color("the shader changed from sprite to surface") == (0, 255, 0)
        # The game still sets a uniform that the new version no longer has.
        write("return Vec4(0, 0, 1, 1)", "")
        assert color("reloaded live.rksl") == (0, 0, 255)
    finally:
        game.kill()
        game.wait()


with tempfile.TemporaryDirectory(prefix="castrel-shader-") as directory:
    os.chdir(directory)
    compiler()
    assets = staged()
    sprites(assets)
    surfaces(assets)
    misuse(assets)
    reload(assets)
