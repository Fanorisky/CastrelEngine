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
KERNEL = "compute fn main(value: Float, index: Int) -> Float { %s }"
KEEP = KERNEL % "return value"
GROUP = "compute(4) fn main(input: ComputeInput) { %s }"
IDLE = GROUP % ""
REJECTED = [
    ("kernel A { compute(4) fn main(value: Float, index: Int) -> Float { return value } }",
     "takes one ComputeInput and returns nothing"),
    ("kernel A { compute(0) fn main(input: ComputeInput) { } }", "a workgroup has 1 to 128 invocations"),
    ("kernel A { compute(16, 16) fn main(input: ComputeInput) { } }", "a workgroup has 1 to 128 invocations"),
    ("kernel A { compute(1, 1, 1, 1) fn main(input: ComputeInput) { } }", "up to three sizes"),
    ("kernel A { buffer mut a: [Int]\n%s }" % KEEP, "1:23: buffer mut needs a kernel with workgroups"),
    ("shader A { image mut a\n%s }" % WHITE, "image mut needs a kernel with workgroups"),
    ("kernel A { workgroup a: Int\n%s }" % KEEP, "workgroup needs a kernel with workgroups"),
    ("kernel A { workgroup a: Int = 1\n%s }" % IDLE, "workgroup variables start at zero"),
    ("kernel A { workgroup a: Vec4[1025]\n%s }" % IDLE, "an array has 1 to 1024 elements"),
    ("kernel A { workgroup a: Vec4[1000]\nworkgroup b: Vec4[100]\n%s }" % IDLE, "2:11: workgroup variables hold up to"),
    ("kernel A { image a\n%s }" % IDLE, "expected 'mut'"),
    ("kernel A { buffer a: [Int]\n%s }" % (GROUP % "a[0] = 1"), "'a' cannot change. Declare it with buffer mut"),
    ("kernel A { buffer mut a: [Vec2]\n%s }" % (GROUP % "atomicAdd(a[0].x, 1)"), "needs an Int of a buffer"),
    ("kernel A { %s }" % (GROUP % "var a = 1\natomicAdd(a, 1)"), "needs an Int of a buffer"),
    ("kernel A { fn f() { barrier() }\n%s }" % (GROUP % "f()"), "only the compute stage function can wait"),
    ("kernel A { %s }" % (KERNEL % "barrier()\nreturn value"), "barrier() needs a kernel with workgroups"),
    ("kernel A { image mut a\n%s }" % (GROUP % "store(a, 0, 0, Vec3(1))"), "store() needs Vec4, not Vec3"),
    ("kernel A { image mut a\n%s }" % (GROUP % "let c = sample(a, Vec2(0))"), "sample() does not accept image mut"),
    ("kernel A { %s\ntest \"a\" { run([1]) } }" % IDLE, "a kernel with workgroups needs dispatch()"),
    ("kernel A { %s\ntest \"a\" { dispatch(1) } }" % KEEP, "dispatch() needs a kernel with workgroups"),
    ("shader A { fn f(a: ComputeInput) {}\n%s }" % WHITE, "ComputeInput does not belong to a sprite shader"),
    ("kernel A { }", "1:1: the kernel needs a compute fn main"),
    ("kernel A { %s }" % WHITE, "a kernel only has a compute stage"),
    ("shader A { %s\n%s }" % (KEEP, WHITE), "a compute stage belongs in a kernel"),
    ("kernel A { %s } kernel B {}" % KEEP, "a file holds one kernel"),
    ("kernel A { compute fn main(value: Float) -> Float { return value } }", "an element and its index as Int"),
    ("kernel A { compute fn main(value: Float, index: Int) -> Int { return index } }", "returns the next Float"),
    ("kernel A { compute fn main(value: Float[33], index: Int) -> Float[33] { return value } }",
     "an element holds up to 32 numbers"),
    ("kernel A { varying a: Vec2\n%s }" % KEEP, "1:20: a kernel has uniforms, buffers"),
    ("kernel A { shared a: Vec2\n%s }" % KEEP, "a kernel has uniforms, buffers"),
    ("kernel A { instance a: Vec2\n%s }" % KEEP, "a kernel has uniforms, buffers"),
    ("kernel A { uniform texture: Sampler2D\n%s }" % KEEP, "binds no 'texture' for a kernel"),
    ("kernel A { %s }" % (KERNEL % "return ddx(value)"), "ddx() only works in the fragment stage"),
    ("kernel A { %s }" % (KERNEL % "discard"), "discard only works in the fragment stage"),
    ("kernel A { %s }" % (KERNEL % "return float(engine.instance)"), "belongs to sprite and surface shaders"),
    ("kernel A { buffer b: [Float]\n%s }" % (KERNEL % "b[index] = 1.0\nreturn value"),
     "a kernel returns the next value of its own element"),
    ("kernel A { buffer b: [Float]\n%s }" % (KERNEL % "return b"), "read an element of 'b' with [], or its length"),
    ("kernel A { buffer b: [Float]\n%s }" % (KERNEL % "return b[0.5]"), "an index needs Int"),
    ("kernel A { buffer b: [Float]\n%s }" % (KERNEL % "return b.size"), "a buffer has a length and elements"),
    ("kernel A { buffer b: [Float]\nconst C = b[0]\n%s }" % KEEP, "a constant cannot read a buffer"),
    ("kernel A { buffer b: Float\n%s }" % KEEP, "expected '['"),
    ("kernel A { buffer b: [Sampler2D]\n%s }" % KEEP, "'b' cannot have type Sampler2D"),
    ("kernel A { buffer a: [Int]\nbuffer b: [Int]\nbuffer c: [Int]\n%s }" % KEEP, "3:8: a shader has up to 2 buffers"),
    ("shader A { %s\ntest \"a\" { run([1.0]) } }" % WHITE, "run() needs a kernel"),
    ("kernel A { %s\ntest \"a\" { run([Vec2(1)]) } }" % KEEP, "run() needs Float[1], not Vec2[1]"),
    ("", "expected 'shader'"),
    ("shader A { fn f() {} }", "1:1: the shader needs a fragment fn main"),
    ("shader A { %s" % WHITE, "expected uniform, varying"),
    ("shader A { %s } shader B {}" % WHITE, "a file holds one shader"),
    ("shader A { uniform a_: Vec5\n%s }" % WHITE, "1:24: unknown type 'Vec5'"),
    ("shader A { uniform __a: Int\n%s }" % WHITE, "double '__'"),
    ("shader A { uniform a: Int\nuniform a: Int\n%s }" % WHITE, "2:9: 'a' already exists"),
    ("shader A { uniform texture: Vec4\n%s }" % WHITE, "'texture' is reserved"),
    ("shader A { uniform a: Vec2 = Vec2(1, 2, 3)\n%s }" % WHITE, "Vec2 needs 2 components, not 3"),
    ("shader A { uniform a: Float = engine.time\n%s }" % WHITE, "a constant cannot read 'engine.time'"),
    ("shader A { uniform a: Float = 1 / 0.0\n%s }" % WHITE, "the default of a uniform is a constant"),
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
    ("shader A { fn f(x: Sampler2D) -> Sampler2D { return x }\n%s }" % WHITE, "cannot return a sampler"),
    ("shader A { struct S { a: S }\n%s }" % WHITE, "unknown type 'S'"),
    ("shader A { struct S { a: Int, a: Int }\n%s }" % WHITE, "'a' already exists"),
    ("shader A { struct S { a: Sampler2D }\n%s }" % WHITE, "a struct cannot hold Sampler2D"),
    ("shader A { struct S { a: Int }\nuniform s: S\n%s }" % WHITE, "a uniform cannot hold a struct"),
    ("shader A { struct S { a: Int }\nconst B = S(1.5)\n%s }" % WHITE, "'a' needs Int, not Float"),
    ("shader A { uniform a: Vec4[0]\n%s }" % WHITE, "an array has 1 to 1024 elements"),
    ("shader A { uniform a: Vec4[129]\n%s }" % WHITE, "hold up to 128 vectors"),
    ("shader A { struct S { a: Float[1024] }\nstruct T { a: S[1024] }\n%s }" % WHITE, "the array is too large"),
    ("shader A { const A = [[1], [2]]\n%s }" % WHITE, "an array cannot hold Int[1]"),
    ("shader A { const A = [1, Vec2(1)]\n%s }" % WHITE, "the array needs Int, not Vec2"),
    ("shader A { const A = [1, 2]\nconst B = A[2]\n%s }" % WHITE, "the index is outside Int[2]"),
    ("shader A { option a: Float = 1\n%s }" % WHITE, "an option is a Bool or an Int"),
    ("shader A { option a: Int = 1\n%s }" % WHITE, "give the option a range"),
    ("shader A { option a: Int = 9 in 1..9\n%s }" % WHITE, "the default is outside the range"),
    ("shader A { option a: Bool = false\n%s }" % (SPRITE % "a = true\nreturn Vec4(1)"), "'a' cannot change"),
    ("shader A { instance a: Int\n%s }" % WHITE, "an instance value is a Float or a vector"),
    ("shader A { instance a: Float\nfragment fn main(input: ScreenInput) -> Vec4 { return Vec4(a) } }",
     "a screen shader has no instance values"),
    ("shader A { fn f(x: Channel) -> Float { return 1 }\n%s }" % WHITE, "1:17: a function cannot take a channel"),
    ("shader A { uniform a: Channel2\n%s }" % (SPRITE % "return sample(a, input.uv)"), "'main' needs Vec4, not Vec2"),
    ("shader A { uniform a: Channel = 1\n%s }" % WHITE, "a sampler has no default"),
    ("shader A { shared a: Sampler2D\n%s }" % WHITE, "cannot have type Sampler2D"),
    ("shader A { shared a: Float[2]\n%s }" % WHITE, "a shared value cannot hold Float[2]"),
    ("shader A { shared a: Float\nfn f() { a = 1 }\n%s }" % WHITE,
     "2:10: only the fragment stage function can write a shared value"),
    ("shader A { shared a: Float\nvertex fn main(input: SpriteVertex) -> Vec2 { return Vec2(a) }\n%s }" % WHITE,
     "a shared value that is not a varying only works in the fragment stage"),
    ("shader A { shared varying a: Float\nfragment fn main(input: ScreenInput) -> Vec4 { return Vec4(a) } }",
     "1:27: a screen shader has no varyings"),
    ("shader A { %s }" % (SPRITE % "return Vec4(engine.speed)"), "engine has time, delta, canvas and instance"),
    ("shader A { %s }" % (SPRITE % "assert(true)\nreturn Vec4(1)"), "assert() only works in a test"),
    ("shader A { %s\ntest \"a\" { discard } }" % WHITE, "a test cannot discard"),
    ("shader A { %s\ntest \"a\" { let x = ddx(1.0) } }" % WHITE, "ddx() does not work in a test"),
    ("shader A { %s\ntest \"a\" { vertex(1) } }" % WHITE, "there is no vertex stage"),
    ("import nothing\nshader A { %s }" % WHITE, "RKSL has no module 'nothing'"),
    ("import \"missing.rksl\"\nshader A { %s }" % WHITE, "1:8: cannot import: cannot read missing.rksl"),
    ("import \"bad.rksl\"\nshader A { %s }" % WHITE, "'bad.rksl' imports itself"),
    ("import noise\nimport noise\nshader A { %s }" % WHITE, "Import one of them with as"),
    ("import noise\nshader A { %s }" % (SPRITE % "return Vec4(noise.nothing(1))"),
     "module 'noise' has no function 'nothing'"),
    ("import noise\nshader A { %s }" % (SPRITE % "return Vec4(noise)"), "'noise' is a module"),
    ("module a { uniform b: Float }", "a module holds constants, structs, functions and tests"),
    ("module a { fragment fn main(input: SpriteInput) -> Vec4 { return Vec4(1) } }", "a module has no"),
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
    assert "RKSL 3" in run(rkslc, "--version").stdout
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
    Path("b.json").write_bytes(first.replace(b'"rksl": 3', b'"rksl": 99'))
    assert "another compiler version" in run(rkslc, "b.json", status=1).stderr

    features, noise = shaders / "features.rksl", Path("noise.rksl")
    run(rkslc, features, "-o", "a.json")
    info = json.loads(Path("a.json").read_bytes())
    assert info["options"][1] == {"name": "steps", "type": "Int", "default": 2, "low": 1, "high": 8}
    assert [i["name"] for i in info["instances"]] == ["phase", "tint"]
    assert info["uniforms"][0]["count"] == 4 and list(info["modules"]) == [str(shaders / "lib/shape.rksl")]
    first = Path("a.json").read_bytes()
    run(rkslc, "a.json", "-o", "b.json")
    assert Path("b.json").read_bytes() == first, "an artifact holds its imports"

    # Tests run on the CPU.
    assert run(rkslc, "test", features, shaders / "lib/shape.rksl").stdout == "4 passed, 0 failed\n"
    assert run(rkslc, "test", shaders / "ember.rksl", shaders / "masks.rksl").stdout == "2 passed, 0 failed\n"
    for name in ("noise", "color", "sdf", "easing"):
        noise.write_text(run(rkslc, "--library", name).stdout)
        assert run(rkslc, "test", noise).stdout == "1 passed, 0 failed\n"
        run(rkslc, noise)
    broken = Path("broken.rksl")
    broken.write_text("shader A { %s\ntest \"sum\" { assert(1 + 1 == 3) }\ntest \"loop\" { while true {} }\n"
                      "test \"zero\" { var a = 0; let b = 1 / a } }" % WHITE)
    assert run(rkslc, "test", broken, status=1).stdout == (
        'broken.rksl:2:14: assertion failed: 2 == 3 is false in "sum"\n'
        'broken.rksl:3:21: the test runs for too long in "loop"\n'
        'broken.rksl:4:36: division by zero in "zero"\n0 passed, 3 failed\n')

    assert run(rkslc, "cost", shaders / "blur.rksl").stdout.startswith("fragment: 3 samples")
    twice = Path("twice.rksl")
    twice.write_text("shader Twice {\nuniform texture: Sampler2D\n%s }" % (SPRITE % (
        "let uv = input.uv * 2\nlet a = sample(texture, uv)\nif a.r > 0.5 { return sample(texture, uv) }\n"
        "var at = uv\nat.x += a.g\nlet b = sample(texture, at)\nat.x += 1\n"
        "return b + sample(texture, at) + sample(texture, uv).bgra")))
    assert run(rkslc, "cost", twice).stdout.startswith("fragment: 3 samples"), "one place is read once"
    assert "fragment: 8 samples" in run(rkslc, "cost", shaders / "blur.rksl", "--option", "taps=8").stdout
    run(rkslc, "cost", shaders / "blur.rksl", "--max-samples", 3)
    assert "more than 2" in run(rkslc, "cost", shaders / "blur.rksl", "--max-samples", 2, status=1).stderr

    bound = Path("bound.rook")
    bind = (rkslc, "bind", *sorted(shaders.glob("*.rksl")), "--assets", shaders, "-o", bound)
    run(*bind)
    run(*bind, "--check")
    text = bound.read_text()
    assert 'fn loadFlash() -> Flash { return Flash(shaders.load("flash.rksl")) }' in text
    assert "fn setTaps(value: Int)" in text and "fn setColorColor(rgb: Int, alpha: Float = 1)" in text
    run(rook, "check", bound)
    bound.write_text(text + "\n")
    assert "is not current" in run(*bind, "--check", status=1).stderr

    # Shaders that cannot work together fail when they are joined.
    stack = lambda *names, status=0: run(rkslc, "stack", *(shaders / f"{n}.rksl" for n in names), status=status)
    assert stack("wave", "flash", "flash").stdout == "pass 1: Wave + Flash + Flash\n"
    assert stack("invert", "invert", "blur", "invert").stdout == "pass 1: Invert + Invert\npass 2: Blur + Invert\n"
    for names, message in [
        (("flash", "wave"), "wave.rksl:12:24: 'Wave' would hide the result of 'Flash'"),
        (("flash", "invert"), "cannot mix the sprite shader 'Flash' and the screen shader 'Invert'"),
        (("flat", "same"), "'Flat' returns a final color, so it must be the last"),
        (("flash",) * 9, "a stack holds up to 8 shaders"),
        (("semantics", *["flash"] * 0, "features"), "'Features' would hide the result of 'Semantics'"),
    ]:
        error = stack(*names, status=1).stderr
        assert message in error, error

    # Shared values need an earlier shader that sets them, unless they have a default.
    screen = "fragment fn main(input: ScreenInput) -> Vec4 { %s }"
    parts = {
        "set": "shared a: Float\n" + screen % "a = 1\nreturn input.pixel",
        "maybe": "shared a: Float\n" + screen % "if input.uv.x > 0 { a = 1 }\nreturn input.pixel",
        "early": "shared a: Float\n" + screen % "if input.uv.x > 0 { return input.pixel }\na = 1\nreturn input.pixel",
        "loop": "shared a: Float\n" + screen % "for i in 0..Int(input.uv.x) { a = 1 }\nreturn input.pixel",
        "never": "shared a: Float\n" + screen % "if input.uv.x > 0 { discard }\na = 1\nreturn input.pixel",
        "part": "shared b: Vec2\n" + screen % "b.x = 1\nreturn input.pixel",
        "get": "shared a: Float\nfn f() -> Float { return a }\n" + screen % "return input.pixel * f()",
        "either": "shared a: Float = 0\n" + screen % "return input.pixel * a",
        "other": "shared a: Float = 1\n" + screen % "return input.pixel * a",
        "whole": "shared a: Int\n" + screen % "return input.pixel * float(a)",
        "blur": screen % "return sample(texture, input.uv)",
    }
    for name, body in parts.items():
        Path(f"{name}.rksl").write_text("shader %s {\nuniform texture: Sampler2D\n%s\n}" % (name.title(), body))
    join = lambda names, status=0: run(rkslc, "stack", *(f"{n}.rksl" for n in names.split()), status=status)
    for names in ("set get", "never get", "either", "set either", "maybe either", "either set get", "set blur set get",
                  "either get"):
        join(names)
    for names, message in [
        ("get", "get.rksl:4:26: 'Get' reads 'a' before a shader of the stack has set it on every path"),
        ("get set", "'Get' reads 'a' before"), ("maybe get", "'Get' reads 'a' before"),
        ("early get", "'Get' reads 'a' before"), ("loop get", "'Get' reads 'a' before"),
        ("part", "'Part' reads 'b' before"),
        ("set blur get", "reads 'a' of 'Set', but a new pass starts in between"),
        ("maybe blur either", "reads 'a' of 'Maybe', but a new pass"),
        ("either other", "do not agree about the default of the shared value 'a'"),
        ("set whole", "do not agree about the type of the shared value 'a'"),
    ]:
        error = join(names, status=1).stderr
        assert message in error, (names, error)
    Path("lonely.rksl").write_text("shader Lonely { shared varying wind: Vec2\n%s }" % (SPRITE % "return Vec4(wind, 1, 1)"))
    assert "no vertex stage of this stack sets the shared varying 'wind'" in join("lonely", status=1).stderr
    if validator := shutil.which("glslangValidator"):
        for profile in ("glsl330", "gles300"):
            for stage, suffix in (("vertex", "vert"), ("fragment", "frag")):
                Path(f"stage.{suffix}").write_text(run(
                    rkslc, "stack", *(shaders / f"{n}.rksl" for n in ("warm", "ember", "ember")), "--emit", profile,
                    stage).stdout)
                run(validator, f"stage.{suffix}")

    # Tests run every invocation, and find the ones that would depend on their order.
    lone, ways, pixel = "two invocations use one number of", "takes the same way around a barrier()", "the same pixel"
    for body, message in [
        ("a[0] = 1", lone), ("a[input.x] = 1", ""), ("w += 1", lone), ("atomicAdd(w, 1); a[input.x] = w", lone),
        ("atomicAdd(w, 1); barrier(); a[input.x] = w", ""), ("a[input.x] = a[0]", lone),
        ("if input.local == 0 { a[input.group] = 1 }; barrier(); let y = a[input.group]", ""),
        ("if input.local == 0 { a[0] = 1 }; barrier(); let y = a[0]", lone),
        ("if input.local == 0 { barrier() }", ways), ("if input.local == 0 { return }; barrier()", ways),
        ("for i in 0..4 { if input.local == i { w += 1 }; barrier() }", ""),
        ("atomicAdd(a[0], 1); atomicMax(a[0], 4)", ""), ("a[a.length] = 1; a[-1] = 1", ""),
        ("store(p, 0, 0, Vec4(1))", pixel), ("store(p, input.x, 0, Vec4(1))", ""),
    ]:
        Path("race.rksl").write_text(
            "kernel R { buffer mut a: [Int]\nworkgroup w: Int\nimage mut p\ncompute(4) fn main(input: ComputeInput) { %s }\n"
            "test \"t\" { a = [0, 0, 0, 0, 0, 0, 0, 0]\np = image(1, 1, [Vec4(0)])\ndispatch(8) } }" % body)
        out = run(rkslc, "test", "race.rksl", status=1 if message else 0).stdout
        assert message in out, (body, out)

    # The guide holds shaders that no game there loads.
    guide = Path("guide")
    for name, code in re.findall(r"^```rksl\n// (\S+)\n(.*?)^```$",
                                 (repo / "website/guide/shaders.md").read_text(encoding="utf-8"), re.M | re.S):
        path = guide / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(code)
        assert " 0 failed" in run(rkslc, "test", path).stdout

    # The reference compiler checks every stage of both profiles where it is installed.
    if validator := shutil.which("glslangValidator"):
        for path in shaders.glob("*.rksl"):
            stages = [("vertex", "vert"), ("fragment", "frag")]
            if '"workgroup": [' in (run(rkslc, path, "-o", "all.json"), Path("all.json").read_text())[1] and \
                    json.loads(Path("all.json").read_text())["workgroup"][0]:
                stages = [("compute", "comp")]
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
    for name, color in [("red", (255, 0, 0)), ("green", (0, 255, 0)), ("blue", (0, 0, 255)),
                        ("white", (255, 255, 255)), ("gray", (128, 128, 128)), ("black", (0, 0, 0))]:
        Image.new("RGB", (2, 2), color).save(assets / f"{name}.png")
    for name in ("one", "two", "three"):
        image = Image.new("RGBA", (4, 4))
        shift = len(name) * 7
        image.putdata([tuple((x * a + y * b + shift) % 256 for a, b in ((60, 9), (31, 50), (7, 61), (45, 23)))
                       for y in range(4) for x in range(4)])
        image.save(assets / f"{name}.png")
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


def stacks(assets):
    source = repo / "tests/cases/shader_stack.rook"

    def draw(mode, renderer="gl", **env):
        return frame((rook, "run", source), renderer, assets, "--", mode, **env)

    features = draw("features")
    for x, color in [(20, (0, 255, 128)), (60, (255, 255, 255)), (100, (0, 255, 128)), (140, (0, 255, 128))]:
        assert close(features.crop((x, 5, x + 1, 35)), Image.new("RGB", (1, 30), color), 1), x
    for mode, reference, tolerance in [("sprites", "fused", 1), ("shared", "warmember", 1), ("channels", "unmasked", 1),
                                       ("screens", "separate", 3),
                                       ("surfaces", "solid", 1)]:
        image = draw(mode)
        assert len(image.getcolors(99999)) >= 8 and close(image, draw(reference), tolerance), mode
        assert close(image, draw(mode, CASTREL_SHADER_PROFILE="gles300"), 1), mode
        assert close(image, draw(mode, CASTREL_LOSE_CONTEXT="1"), 0), mode
        draw(mode, "software")
    assert close(features, draw("features", CASTREL_LOSE_CONTEXT="1"), 0)
    gallery = repo / "examples/shaders"
    result = run(rook, "run", gallery, "--headless", "--renderer", "gl", "--frames", 1, "--assets",
                 gallery / "assets", "--render-stats")
    assert " instances=400 " in result.stderr and " shadow_draws=1 " in result.stderr, result.stderr
    assert run(rkslc, "test", *(gallery / "assets").glob("*.rksl")).stdout == "1 passed, 0 failed\n"
    swarm = repo / "examples/swarm"
    result = run(rook, "run", swarm, "--headless", "--renderer", "gl", "--frames", 2, "--assets",
                 swarm / "assets", "--render-stats", "--screenshot", "frame.png")
    # Two triangles for each spark, drawn in one call.
    assert int(re.search(r" triangles=(\d+)", result.stderr)[1]) >= 400000, result.stderr
    assert len(Image.open("frame.png").convert("RGB").getcolors(999999)) > 20
    assert run(rkslc, "test", *(swarm / "assets").glob("*.rksl")).stdout == "3 passed, 0 failed\n"
    result = run(rook, "run", source, "--headless", "--renderer", "gl", "--frames", 1, "--assets", assets,
                 "--render-stats", "--screenshot", "frame.png", "--", "nodes")
    assert " draws=1 " in result.stderr and " instances=400 " in result.stderr, result.stderr
    colors = {c for _, c in Image.open("frame.png").convert("RGB").getcolors(99999)}
    assert any(r > 60 for r, g, b in colors if g < 30) and any(r < 30 < b for r, g, b in colors)


def kernels(assets):
    source = repo / "tests/cases/shader_kernel.rook"

    def values(renderer, **env):
        lines = run(rook, "run", source, "--headless", "--renderer", renderer, "--assets", assets, "--",
                    "values", **env).stdout.split()
        return list(map(float, lines))

    gpu, cpu = values("gl"), values("software")
    assert len(gpu) == len(cpu) == 3000 * 8 and len(set(gpu)) > 5000
    assert gpu == values("gl", CASTREL_SHADER_PROFILE="gles300")
    for i, (a, b) in enumerate(zip(gpu, cpu)):
        assert a == b if i % 8 in (4, 5) else abs(a - b) <= 1e-5 * max(1, abs(b)), (i, a, b)

    def draw(mode, renderer="gl", **env):
        return frame((rook, "run", source), renderer, assets, "--", mode, frames=4, **env)

    for many, single in (("dots", "dot"), ("both", "one"), ("cubes", "cube")):
        image = draw(many)
        assert len(image.getcolors(99999)) >= 8 and close(image, draw(single), 1), many
        assert close(image, draw(many, CASTREL_SHADER_PROFILE="gles300"), 1), many
        assert close(image, draw(many, CASTREL_LOSE_CONTEXT="2"), 0), many
        draw(many, "software")


def compute(assets):
    source = repo / "tests/cases/shader_compute.rook"

    def results(renderer, mode="on", frames=3, **env):
        Path("frame.png").unlink(missing_ok=True)
        lines = run(rook, "run", source, "--headless", "--renderer", renderer, "--frames", frames, "--assets", assets,
                    "--screenshot", "frame.png", "--", mode, **env).stdout.split()
        return lines[0], list(map(float, lines[1:])), Image.open("frame.png").convert("RGB")

    _, wanted, picture = results("software")
    assert len(wanted) == 8 + 8 + 4096 * 4 and sum(wanted[:8]) == 5 + 61 * 47 + 3 and sum(wanted[8:16]) == 29 * 13
    assert len(picture.getcolors(9999)) > 20
    # A driver without OpenGL 4.3 gives the game the usual context.
    old = run(rook, "run", source, "--headless", "--renderer", "gl", "--frames", 1, "--assets", assets, "--", "on",
              MESA_GL_VERSION_OVERRIDE="3.3", MESA_GLSL_VERSION_OVERRIDE="330")
    assert old.stdout == "false\n", old.stdout
    failed = run(rook, "run", source, "--headless", "--renderer", "gl", "--assets", assets, "--", "off", status=1)
    assert failed.stdout == "false\n" and "histogram.rksl needs compute shaders" in failed.stderr, failed.stderr
    probe = run(rook, "run", source, "--headless", "--renderer", "gl", "--frames", 1, "--assets", assets, "--", "on")
    if probe.stdout == "false\n":
        print("no compute shaders here")
        return
    for env in ({}, {"CASTREL_SHADER_PROFILE": "gles300"}, {"CASTREL_LOSE_CONTEXT": "1"}):
        _, values, image = results("gl", **env)
        wrong = [i for i, (a, b) in enumerate(zip(wanted, values, strict=True)) if a != b]
        assert not wrong, (env, len(wrong), wrong[:5], [(wanted[i], values[i]) for i in wrong[:5]])
        assert close(image, picture, 2), (env, ImageChops.difference(image, picture).getextrema())


def folding(assets):
    """Compare constants that the compiler calculates with the same arithmetic on the GPU."""
    random = __import__("random").Random(7)
    inputs = {"a": 1.3, "b": -0.7, "c": 2.5, "d": 0.2}
    vectors = {"u": (0.3, -1.2, 2.1), "v": (1.5, 0.4, -0.6)}

    def number(depth):
        if depth == 0:
            return random.choice([*inputs, "u.x", "v.y", "u.z", str(round(random.uniform(-3, 3), 2))])
        a, b, c = (number(random.randrange(depth)) for _ in range(3))
        return random.choice([
            f"({a} + {b})", f"({a} - {b})", f"({a} * {b})", f"({a} / (abs({b}) + 0.5))", f"sin({a})",
            f"cos({a})", f"exp(min({a}, 2))", f"sqrt(abs({a}) + 0.1)", f"mix({a}, {b}, {c})", f"min({a}, {b})",
            f"clamp({a}, -0.5, 1.5)", f"pow(abs({a}) + 0.1, 1.7)", f"atan2({a}, abs({b}) + 0.2)",
            f"smoothstep(-1, 2, {a})", f"dot({vector(depth - 1)}, {vector(depth - 1)})",
            f"length({vector(depth - 1)})", f"select({a} < {b}, {c}, {a})", f"(-{a})", f"float(int({a} * 8))",
            f"(Mat3({a}, 1, 2, {b}, 3, 1, 0, 2, {c}) * {vector(depth - 1)}).y"])

    def vector(depth):
        if depth <= 0:
            return random.choice(list(vectors))
        a, b = vector(depth - 1), vector(depth - 1)
        return random.choice([f"({a} + {b})", f"({a} * {number(depth - 1)})", f"cross({a}, {b})", f"{a}.zxy",
                              f"abs({a})", f"reflect({a}, {b})", f"Vec3({number(depth - 1)}, {a}.xy)"])

    cells = [number(3) for _ in range(64)]
    name = re.compile(r"(?<![\w.])([a-duv])(?!\w)")
    text = "shader Folding {\n"
    for kind in ("uniform", "const"):
        for key, value in {**inputs, **vectors}.items():
            wide = isinstance(value, tuple)
            text += f"{kind} {kind[0]}_{key}: {'Vec3' if wide else 'Float'} = " \
                    f"{'Vec3' + repr(value) if wide else value}\n"
    checks = "".join(
        "if cell == %d { x = %s; y = %s }\n" % (i, name.sub(r"u_\1", e), name.sub(r"c_\1", e))
        for i, e in enumerate(cells))
    text += SPRITE % ("let cell = int(input.uv.x * 64)\nvar x = 0.0\nvar y = 0.0\n" + checks +
                      "let off = abs(x - y) / (1 + abs(x))\nreturn Vec4(select(off < 0.0005, 0.0, 1.0), "
                      "select(off < 0.0005, 1.0, 0.0), 0, 1)") + "}"
    (assets / "folding.rksl").write_text(text)
    code = run(rkslc, assets / "folding.rksl", "--emit", "glsl330", "fragment").stdout
    assert len(re.findall(r"l3_y = \(?-?[\d.e-]+\)?;", code)) > 55, "constants are calculated early"
    Image.new("RGB", (1, 1), (255, 255, 255)).save(assets / "one.png")
    source = Path("folding.rook")
    source.write_text("""import game
import game.graphics as gfx
import game.shader as shader
fn main() {
    window(64, 4, "", 1)
    let image = texture("one.png")
    let test = shader.load("folding.rksl")
    while running() {
        test.use()
        castrelSprite(image, 0, 0, 1, 1, 0, 0, 64, 4, 0, 0, 0, false, false, 0xffffff, 1)
        shader.reset()
        present()
    }
    print("ok")
}
""")
    image = frame((rook, "run", source), "gl", assets)
    for x, expression in enumerate(cells):
        assert image.getpixel((x, 1)) == (0, 255, 0), expression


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
        ('shader.stack([])', "a stack needs a shader"),
        ('let f = shader.load("flash.rksl"); shader.stack([f, f]).setFloat("amount", 1)',
         "a stack has no values of its own"),
        ('shader.stack([shader.load("flash.rksl"), shader.load("plain.rksl")])', "'Plain' would hide the result"),
        ('shader.load("blur.rksl").setInt("taps", 9)', "blur.rksl: the option 'taps' goes from 1 to 8"),
        ('shader.load("blur.rksl").setFloat("taps", 1)', "option 'taps' is Int, not Float"),
        ('shader.load("flock.rksl").use()', "flock.rksl is a kernel, not a sprite shader"),
        ('let s = shader.load("shift.rksl"); s.run(shader.load("flock.rksl").createBuffer(1))',
         "shift.rksl is a sprite shader, not a kernel"),
        ('shader.stack([shader.load("flock.rksl")])', "a stack cannot hold kernels"),
        ('let f = shader.load("flock.rksl"); f.run(f.createBuffer(2, "weights"))',
         "changes elements of (Float, Float, Float, Float, Int, Bool, Float, Float), not (Float)"),
        ('let f = shader.load("flock.rksl"); f.setBuffer("weights", f.createBuffer(2))',
         "the elements of 'weights' are (Float), not (Float, Float"),
        ('let f = shader.load("flock.rksl"); f.setBuffer("other", f.createBuffer(2))', "no buffer 'other'"),
        ('shader.load("prefix.rksl").createBuffer(4)', "name a buffer"),
        ('shader.enableCompute()', "call shader.enableCompute() before window()"),
        ('shader.supports("magic")', "unknown shader feature 'magic'"),
        ('shader.load("flock.rksl").dispatch(1)', "Use run() instead of dispatch()"),
        ('let k = shader.load("histogram.rksl"); k.run(k.createBuffer(1))', "Use dispatch() instead of run()"),
        ('shader.load("prefix.rksl").dispatch(3, 4)', "the width is a multiple of 4"),
        ('shader.load("histogram.rksl").dispatch(0)', "the width has to be above zero"),
        ('shader.load("histogram.rksl").setImage("source", 0)', "uniform 'source' is Sampler2D, not image mut"),
        ('shader.load("flock.rksl").createBuffer(0)', "holds 1 to 2097152"),
        ('shader.load("flock.rksl").createBuffer(9000000)', "holds 1 to 2097152"),
        ('shader.load("flock.rksl").createBuffer(2).write([1.0])', "each element of this buffer has 8 numbers"),
        ('shader.load("flock.rksl").createBuffer(2, "weights").write([1.0], 2)', "past the 2 of the buffer"),
        ('shader.load("flock.rksl").createBuffer(1).write([1.0, 1.0, 1.0, 1.0, 0.5, 1.0, 1.0, 1.0])', "is an Int"),
        ('let b = shader.load("flock.rksl").createBuffer(1); let c = shader.Buffer(b.handle, 1); b.dispose(); c.read()',
         "invalid buffer handle"),
        ('shader.load("shift.rksl").drawMany(0, 5, 1, 1)', "every copy would land in one place"),
        ('shader.load("flockcubes.rksl").drawMany(0, 5, 1, 1)', "is a surface shader, not a sprite shader"),
        ('shader.load("wave.rksl").setInstanceFloat("lift", 1)', "no instance value 'lift'"),
        ('shader.load("wave.rksl").setInstanceVec2("shift", 1, 2)', "instance value 'shift' is Float"),
        ('shader.load("features.rksl").setArray("palette", [1.0])', "wrong number of values"),
        ('shader.load("features.rksl").setCube("sky", [1])', "invalid texture handle"),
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
        # Changes of an imported file reload the shader, and errors in it keep the last version.
        module = assets / "lib/tone.rksl"
        module.write_text("module tone { fn pick() -> Vec4 { return Vec4(1, 1, 0, 1) } }")
        write("return tone.pick()")
        live.write_text('import "lib/tone.rksl"\n' + live.read_text())
        assert color("reloaded live.rksl") == (255, 255, 0)
        module.write_text("module tone { fn pick() -> Vec4 { return 1 } }")
        assert color("keeping asset live.rksl: lib/tone.rksl:1:42: 'pick' needs Vec4, not Int") == (255, 255, 0)
        module.write_text("module tone { fn pick() -> Vec4 { return Vec4(0, 1, 1, 1) } }")
        assert color("reloaded live.rksl") == (0, 255, 255)
    finally:
        game.kill()
        game.wait()


with tempfile.TemporaryDirectory(prefix="castrel-shader-") as directory:
    os.chdir(directory)
    compiler()
    assets = staged()
    sprites(assets)
    surfaces(assets)
    stacks(assets)
    kernels(assets)
    compute(assets)
    folding(assets)
    misuse(assets)
    reload(assets)
