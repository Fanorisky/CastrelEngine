"""Compare poses, skins and render passes with values that this file calculates on its own."""
import json
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile

from PIL import Image

rook, vm = map(str, sys.argv[1:])


def run(*args, status=0):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=240)
    if result.returncode != status:
        raise AssertionError(f"{args}\n{result.stdout}\n{result.stderr}")
    return result


class Glb:
    def __init__(self):
        self.blob = b""
        self.views, self.accessors = [], []

    def add(self, form, kind, rows, normalized=False):
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[kind]
        rows = [row if isinstance(row, (tuple, list)) else (row,) for row in rows]
        data = b"".join(struct.pack(f"<{width}{form}", *row) for row in rows)
        self.views.append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": len(data)})
        entry = {"bufferView": len(self.views) - 1, "count": len(rows), "type": kind,
                 "componentType": {"f": 5126, "H": 5123, "B": 5121, "I": 5125}[form]}
        if form == "f" and kind in ("VEC3", "SCALAR"):
            entry["min"] = [min(row[i] for row in rows) for i in range(width)]
            entry["max"] = [max(row[i] for row in rows) for i in range(width)]
        if normalized:
            entry["normalized"] = True
        self.accessors.append(entry)
        self.blob += data + b"\0" * (-len(data) % 4)
        return len(self.accessors) - 1

    def save(self, path, **doc):
        doc = {"asset": {"version": "2.0"}, "buffers": [{"byteLength": len(self.blob)}],
               "bufferViews": self.views, "accessors": self.accessors, **doc}
        text = json.dumps(doc).encode()
        text += b" " * (-len(text) % 4)
        path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(self.blob)) +
                         struct.pack("<II", len(text), 0x4E4F534A) + text +
                         struct.pack("<II", len(self.blob), 0x004E4942) + self.blob)
        return doc


def multiply(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def unit(v):
    length = math.sqrt(sum(x * x for x in v))
    return [x / length for x in v]


def matrix(place):
    (x, y, z, w), (tx, ty, tz), s = place["rotation"], place["translation"], place["scale"]
    turn = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[turn[i][j] * s[j] for j in range(3)] + [(tx, ty, tz)[i]] for i in range(3)] + [[0, 0, 0, 1]]


def slerp(a, b, t):
    cosine = sum(p * q for p, q in zip(a, b))
    if cosine < 0:
        b, cosine = [-q for q in b], -cosine
    angle = math.acos(min(1, cosine))
    if angle < 1e-3:
        return unit([p * (1 - t) + q * t for p, q in zip(a, b)])
    return [(p * math.sin((1 - t) * angle) + q * math.sin(t * angle)) / math.sin(angle) for p, q in zip(a, b)]


def sample(path, curve, times, values, t):
    step = 3 if curve == "CUBICSPLINE" else 1
    value = (lambda i: values[i * step + step // 2])
    if t <= times[0]:
        return value(0)
    if t >= times[-1]:
        return value(len(times) - 1)
    a = max(i for i, at in enumerate(times) if at <= t)
    span = times[a + 1] - times[a]
    u = (t - times[a]) / span
    if curve == "STEP":
        return value(a)
    if curve == "LINEAR":
        return slerp(value(a), value(a + 1), u) if path == "rotation" else \
            [p * (1 - u) + q * u for p, q in zip(value(a), value(a + 1))]
    out, into = values[a * 3 + 2], values[a * 3 + 3]
    result = [(2 * u**3 - 3 * u**2 + 1) * p + (u**3 - 2 * u**2 + u) * span * m +
              (3 * u**2 - 2 * u**3) * q + (u**3 - u**2) * span * n
              for p, m, q, n in zip(value(a), out, value(a + 1), into)]
    return unit(result) if path == "rotation" else result


def about(axis, angle):
    return [x * math.sin(angle / 2) for x in unit(axis)] + [math.cos(angle / 2)]


REST = {"translation": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}
NODES = [{"name": "root", "translation": [.1, -.8, .2], "rotation": about([0, 1, 0], .3), "children": [1, 3, 4]},
         {"name": "hip", "translation": [0, .1, 0], "children": [2]},
         {"name": "knee", "translation": [0, .7, 0], "rotation": about([1, 0, 0], .1)},
         {"name": "body", "translation": [5, 5, 5], "mesh": 0, "skin": 0},
         {"name": "ball", "translation": [.5, .5, 0], "mesh": 1}]
PARENTS = {1: 0, 2: 1, 3: 0, 4: 0}
CLIPS = {
    "bend": [(1, "rotation", "LINEAR", [0, .5, 1], [about([0, 0, 1], a) for a in (0, .9, -.4)]),
             (2, "rotation", "CUBICSPLINE", [.25, 1], [[0, 0, 0, 0], about([1, 0, 0], .1), [.4, 0, .1, 0],
                                                    [0, .3, 0, 0], about([1, 1, 0], 1.3), [0, 0, 0, 0]])],
    "hop": [(1, "translation", "CUBICSPLINE", [0, .4, 2], [[0, 0, 0], [0, .1, 0], [0, 2, 0], [0, 1, 0], [.2, .6, 0],
                                                         [1, 0, 0], [0, -1, 0], [0, .1, 0], [0, 0, 0]]),
            (2, "scale", "STEP", [0, 1, 1.5], [[1, 1, 1], [2, 1, .5], [1, 3, 1]]),
            (4, "translation", "LINEAR", [0, 2], [[.5, .5, 0], [.5, 1.5, .5]])],
}


def body():
    rows = 9
    points, normals, joints, weights, indices = [], [], [], [], []
    for row in range(rows):
        y = -.7 + 1.6 * row / (rows - 1)
        for i in range(6):
            angle = i * math.pi / 3
            points.append([.2 * math.cos(angle), y, .2 * math.sin(angle)])
            normals.append([math.cos(angle), 0, math.sin(angle)])
            upper = min(1, max(0, y / .4 + .5))
            joints.append([0, 1, 0, 0])
            weights.append([1 - upper, upper, 0, 0])
            if row:
                a, b = row * 6 + i, row * 6 + (i + 1) % 6
                indices += [a, b, a - 6, b, b - 6, a - 6]
    return points, normals, joints, weights, indices


def globals_of(places):
    result = {}
    for i in range(len(NODES)):
        local = matrix(places[i])
        result[i] = multiply(result[PARENTS[i]], local) if i in PARENTS else local
    return result


def places_at(clip, t):
    places = [{**REST, **{k: v for k, v in node.items() if k in REST}} for node in NODES]
    for node, path, curve, times, values in CLIPS.get(clip, []):
        places[node][path] = sample(path, curve, times, values, t)
    return places


def inverse_of_rest():
    # The skin was bound with straight bones.
    return [[[1, 0, 0, 0], [0, 1, 0, .7], [0, 0, 1, 0], [0, 0, 0, 1]],
            [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]]


def skinned(points, joints, weights, places):
    world = globals_of(places)
    move = [multiply(world[node], inverse) for node, inverse in zip((1, 2), inverse_of_rest())]
    result = []
    for p, js, ws in zip(points, joints, weights):
        result.append([sum(w * sum(move[j][axis][k] * (*p, 1)[k] for k in range(4)) for j, w in zip(js, ws) if w)
                       for axis in range(3)])
    return result


def sphere(points):
    low = [min(p[i] for p in points) for i in range(3)]
    high = [max(p[i] for p in points) for i in range(3)]
    center = [(a + b) / 2 for a, b in zip(low, high)]
    return [*center, max(math.dist(p, center) for p in points)]


def build(path):
    glb = Glb()
    points, normals, joints, weights, indices = body()
    attributes = {"POSITION": glb.add("f", "VEC3", points), "NORMAL": glb.add("f", "VEC3", normals),
                  "JOINTS_0": glb.add("B", "VEC4", joints), "WEIGHTS_0": glb.add("f", "VEC4", weights)}
    shape = {"attributes": attributes, "indices": glb.add("H", "SCALAR", indices), "material": 1}
    corners = [(-.2, -.2, 0), (.2, -.2, 0), (.2, .2, 0), (-.2, .2, 0)]
    flat = {"attributes": {"POSITION": glb.add("f", "VEC3", corners),
                           "NORMAL": glb.add("f", "VEC3", [(0, 0, -1)] * 4)},
            "indices": glb.add("H", "SCALAR", [0, 1, 2, 0, 2, 3]), "material": 0}
    skin = glb.add("f", "MAT4", [[m[r][c] for c in range(4) for r in range(4)] for m in inverse_of_rest()])
    animations = []
    for name, channels in CLIPS.items():
        samplers = []
        for _, target, curve, times, values in channels:
            samplers.append({"input": glb.add("f", "SCALAR", times), "interpolation": curve,
                             "output": glb.add("f", "VEC4" if target == "rotation" else "VEC3", values)})
        animations.append({"name": name, "samplers": samplers, "channels": [
            {"sampler": i, "target": {"node": c[0], "path": c[1]}} for i, c in enumerate(channels)]})
    return glb, glb.save(path, nodes=NODES, scenes=[{"nodes": [0]}], scene=0, animations=animations,
                         skins=[{"joints": [1, 2], "inverseBindMatrices": skin}],
                         materials=[{"name": "ball", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 1]}},
                                    {"name": "cloth", "pbrMetallicRoughness": {"baseColorFactor": [0, 1, 0, 1]}}],
                         meshes=[{"name": "tube", "primitives": [shape]}, {"name": "quad", "primitives": [flat]}])


POSE = '''import game
import game.image as image
import fs
import three
import three.animation as animation
import three.effects as effects
import three.scene as scene

fn row(values: [Float]) {
    var text = ""
    for value in values { text += " ${value}" }
    print(text)
}
fn show(rig: animation.Rig) {
    for i in 0..rig.nodeCount() { row(rig.nodeTransform(i).values) }
    for i in 0..rig.partCount() { row(rig.partBounds(i)) }
}
fn main() {
    window(32, 32, "pose", 1)
    let file = Mesh3DModel()
    match fs.readBytes("assets/rig.glb") { Ok(data) => file.loadBytes(data), Err(e) => assert(false, e) }
    let still = animation.Rig(file)
    let rig = animation.Rig(file)
    for name in rig.clips() { print(name) }
    print("${rig.duration("bend")} ${rig.duration("hop")}")
    print("${rig.partName(0)} ${rig.partName(1)} ${rig.materialName(rig.partMaterial(0))} ${rig.partNode(1)}")
    file.release()
    show(rig)
    TIMES
    rig.blendPose("bend", 0.3, "hop", 1.2, 0.25)
    show(rig)
    rig.rest()
    show(rig)
    show(still)
}
'''


def close(actual, expected, where):
    assert len(actual) == len(expected) and all(abs(a - b) < 2e-4 for a, b in zip(actual, expected)), \
        (where, actual, expected)


def poses(work):
    times = [("bend", t) for t in (0, .1, .25, .5, .6, 1, 7)] + [("hop", t) for t in (0, .2, .4, 1, 1.2, 1.5, 2)]
    code = "\n    ".join(f'rig.setPose("{clip}", {float(t)})\n    show(rig)' for clip, t in times)
    source = work / "pose.rook"
    source.write_text(POSE.replace("TIMES", code))
    outputs = []
    run(rook, "build", source, "-o", work / "pose.rbc")
    run(rook, "build", source, "--native", "-o", work / "pose")
    for command in ((rook, "run", source), (vm, work / "pose.rbc"), (work / "pose",)):
        for renderer in ("software", "gl"):
            outputs.append(run(*command, "--headless", "--renderer", renderer, "--assets", work / "assets").stdout)
    assert all(output == outputs[0] for output in outputs)
    lines = outputs[0].splitlines()
    assert lines[:4] == ['bend', 'hop', '1 2', 'tube quad cloth 4'], lines[:4]
    points, _, joints, weights, _ = body()

    def check(rows, places, where):
        world = globals_of(places)
        for i in range(5):
            close([*map(float, rows[i].split())], [world[i][r][c] for c in range(4) for r in range(4)], (where, NODES[i]["name"]))
        close([*map(float, rows[5].split())], sphere(skinned(points, joints, weights, places)), (where, "tube"))
    at = 4
    rest = places_at("", 0)
    first, second = places_at("bend", .3), places_at("hop", 1.2)
    mixed = [{key: (slerp(a[key], b[key], .25) if key == "rotation" else
                    [p * .75 + q * .25 for p, q in zip(a[key], b[key])]) for key in REST}
             for a, b in zip(first, second)]
    for where, places in [("rest", rest), *((time, places_at(*time)) for time in times),
                          ("mix", mixed), ("rest again", rest), ("other rig", rest)]:
        check(lines[at:at + 7], places, where)
        at += 7
    assert at == len(lines)


PASSES = '''import bytes
import core
import env
import fs
import game
import game.image as image
import three
import three.animation as animation
import three.effects as effects
import three.scene as scene

fn main() {
    window(16, 16, "passes", 1)
    let file = Mesh3DModel()
    file.load("rig.glb")
    let rig = animation.Rig(file)
    rig.setPose("bend", 0.4)
    let world = scene.World()
    world.camera.eye = Vec3(0, 0, -5)
    world.camera.target = Vec3()
    world.camera.nearPlane = 1
    world.camera.farPlane = 9
    world.camera.orthographicHeight = 3
    world.addChild(rig.node())
    let target = effects.RenderTarget(100, 100)
    let folder = env.args()[0]
    for pass in [scene.ALBEDO, scene.NORMAL, scene.DEPTH, scene.MATERIAL_ID] {
        target.begin()
        target.clear(0, 0)
        world.drawPass(pass)
        target.end()
        let pixels = target.pixels()
        let png = image.encodePng(100, 100, pixels)
        core.expect(fs.writeBytes("${folder}/${pass}.png", png))
        assert(core.expect(image.decode(png)).pixels == pixels, "round trip")
    }
    rig.showPart(0, false)
    target.begin()
    target.clear(0x102030, 0.5)
    world.drawPass(scene.ALBEDO)
    target.end()
    core.expect(fs.writeBytes("${folder}/5.png", image.encodePng(100, 100, target.pixels())))
}
'''


def passes(work):
    source = work / "passes.rook"
    source.write_text(PASSES)
    run(rook, "build", source, "-o", work / "passes.rbc")
    run(rook, "build", source, "--native", "-o", work / "passes")
    results = []
    commands = [(rook, "run", source), (rook, "run", source), (vm, work / "passes.rbc"), (work / "passes",),
                (work / "passes", "--limit", 100000000)]
    for i, command in enumerate(commands):
        folder = work / f"out{i}"
        folder.mkdir()
        run(*command, "--headless", "--renderer", "gl", "--assets", work / "assets", "--", folder)
        results.append([(folder / f"{n}.png").read_bytes() for n in range(1, 6)])
    assert all(result == results[0] for result in results)
    albedo, normal, depth, number, hidden = (Image.open(work / f"out0/{n}.png").convert("RGBA") for n in range(1, 6))
    assert albedo.size == (100, 100)
    kinds = {color for _, color in albedo.getcolors()}
    assert kinds == {(0, 0, 0, 0), (0, 255, 0, 255), (255, 0, 0, 255)}, kinds
    places = places_at("bend", .4)
    world = globals_of(places)
    ball = [row[3] for row in world[4][:3]]
    x, y = round(50 + ball[0] / 3 * 100), round(50 - ball[1] / 3 * 100)
    assert albedo.getpixel((x, y)) == (255, 0, 0, 255)
    facing = unit([-row[2] for row in world[4][:3]])
    expected = [(facing[0] * .5 + .5) * 255, (facing[1] * .5 + .5) * 255, (.5 - facing[2] * .5) * 255]
    assert all(abs(a - b) <= 1 for a, b in zip(normal.getpixel((x, y)), expected)), (normal.getpixel((x, y)), expected)
    r, g, b, a = depth.getpixel((x, y))
    far = (r * 65536 + g * 256 + b) / 16777215 * 8 + 1
    slope = .3 * 3 / 100 * 2
    assert a == 255 and abs(far - (5 + ball[2])) < slope, (far, ball)
    assert number.getpixel((x, y)) == (0, 0, 1, 255)
    for px in range(100):
        for py in range(100):
            if albedo.getpixel((px, py)) == (0, 255, 0, 255):
                assert number.getpixel((px, py)) == (0, 0, 2, 255)
    assert {color for _, color in hidden.getcolors()} == {(16, 32, 48, 128), (255, 0, 0, 255)}
    error = run(rook, "run", source, "--headless", "--renderer", "software", "--assets", work / "assets", "--",
                work, status=1).stderr
    assert "OpenGL" in error, error


NEAREST = """import bytes
import core
import game
import game.image as image
import three
import three.effects as effects
import three.mesh as mesh
import three.scene as scene

fn colors(world: scene.World, target: effects.RenderTarget, pass: Int, nearest: Bool) -> [Int] {
    target.begin()
    target.clear(0, 0)
    if pass == 0 { world.draw() } else { world.drawPass(pass, nearest) }
    target.end()
    let pixels = target.pixels()
    let found: [Int] = []
    for i in 0..pixels.length / 4 {
        if bytes.get(pixels, i * 4 + 3) == 0 { continue }
        let color = bytes.get(pixels, i * 4) * 65536 + bytes.get(pixels, i * 4 + 1) * 256 + bytes.get(pixels, i * 4 + 2)
        var known = false
        for other in found { if other == color { known = true } }
        if !known { found.push(color) }
    }
    return found
}
fn main() {
    window(16, 16, "nearest", 1)
    let texture = image.create(2, 1, core.expect(bytes.fromArray([255, 0, 0, 255, 0, 0, 255, 255])))
    let world = scene.World()
    let plane = world.addChild(mesh.plane())
    plane.material.texture = texture
    plane.material.unlit = true
    world.camera.eye = Vec3(0, 5, 0.001)
    world.camera.target = Vec3()
    world.camera.orthographicHeight = 1.5
    world.sky.background = false
    let target = effects.RenderTarget(60, 60)
    let smooth = colors(world, target, scene.ALBEDO, false).length
    let crisp = colors(world, target, scene.ALBEDO, true).length
    let lit = colors(world, target, 0, false).length
    plane.material.nearest = true
    assert(smooth > 10 && crisp == 2 && colors(world, target, scene.ALBEDO, false).length == 2, "${smooth} ${crisp}")
    assert(lit > 10 && colors(world, target, 0, false).length < 4, "${lit}")
    plane.materialOffset = 70000
    let ids = colors(world, target, scene.MATERIAL_ID, false)
    assert(ids.length == 1 && ids[0] == 70001, "ids ${ids[0]}")
    image.replace(texture, 1, 1, core.expect(bytes.fromArray([1, 2, 3, 255])))
    let changed = colors(world, target, scene.ALBEDO, false)
    assert(changed.length == 1 && changed[0] == 0x010203, "replaced")
}
"""


def nearest(work):
    source = work / "nearest.rook"
    source.write_text(NEAREST)
    run(rook, "run", source, "--headless", "--renderer", "gl")


RELOAD = """import game
import game.assets as assets
import three.animation as animation
import fs
import core

fn main() {
    window(8, 8, "reload", 1)
    let files = assets.AssetManager()
    let model = files.mesh("changing.glb")
    let rig = animation.Rig(model)
    let clip = rig.clips()[0]
    rig.setPose(clip, 0.25)
    rig.showPart(0, false)
    model.showPart(0, false)
    core.expect(fs.writeText("assets/changing.glb", "broken"))
    assert(files.reloadChanged() == 0 && rig.hasClip(clip) && !rig.partVisible(0), "a broken file changes nothing")
    core.expect(fs.writeBytes("assets/changing.glb", core.expect(fs.readBytes("assets/next.glb"))))
    assert(files.reloadChanged() == 1, "reloaded")
    assert(!rig.hasClip(clip) && !rig.partVisible(0) && !model.partVisible(0), "clips change and hidden parts stay")
    rig.rest()
    assert(rig.bounds()[3] > 0, "bounds")
}
"""


def reload(work):
    data = (work / "assets/rig.glb").read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    model = json.loads(data[20:20 + size])
    model["animations"][0]["name"] = "renamed"
    text = json.dumps(model).encode()
    text += b" " * (-len(text) % 4)
    rest = data[20 + size:]
    (work / "assets/next.glb").write_bytes(struct.pack("<5I", 0x46546C67, 2, 20 + len(text) + len(rest),
                                                       len(text), 0x4E4F534A) + text + rest)
    (work / "assets/changing.glb").write_bytes(data)
    source = work / "reload.rook"
    source.write_text(RELOAD)
    run(rook, "run", source, "--headless")


def rejects(work):
    glb, doc = build(work / "assets/other.glb")

    def fails(message, code="", **changes):
        glb.save(work / "assets/other.glb", **{k: v for k, v in {**doc, **changes}.items()
                                               if k not in ("asset", "buffers", "bufferViews", "accessors")})
        source = work / "bad.rook"
        source.write_text('import three\nimport three.animation as animation\nfn main() {\nwindow(8, 8, "", 1)\n'
                          'let file = Mesh3DModel()\nfile.load("other.glb")\nlet rig = animation.Rig(file)\n'
                          + code + "\n}\n")
        error = run(rook, "run", source, "--headless", "--assets", work / "assets", status=1).stderr
        assert message in error, (message, error)
    fails("unknown animation clip: run. The model has bend, hop", 'rig.setPose("run", 0)')
    fails("finish the scene before changing a pose",
          'let scene = GpuScene3D()\nscene.begin()\nrig.setPose("bend", 0)')
    fails("invalid model part", "rig.showPart(2, false)")
    fails("joint out of range", skins=[{"joints": [1]}])
    broken = json.loads(json.dumps(doc["animations"]))
    broken[0]["samplers"][0]["output"] = broken[0]["samplers"][0]["input"]
    fails("glTF", animations=broken)
    primitive = json.loads(json.dumps(doc["meshes"]))
    primitive[0]["primitives"][0]["attributes"].pop("WEIGHTS_0")
    fails("glTF", meshes=primitive)


def shaped(path):
    """The tube with two shapes, of which one leaves out the vertices that stay, and other names for its clips."""
    glb = Glb()
    points, normals, joints, weights, indices = body()
    fat = [[p[0], 0, p[2]] for p in points]
    top = [i for i, p in enumerate(points) if p[1] > .5]
    places, values = glb.add("H", "SCALAR", top), glb.add("f", "VEC3", [[0, 1, 0]] * len(top))
    tall = {"componentType": 5126, "type": "VEC3", "count": len(points), "min": [0, 0, 0], "max": [0, 1, 0],
            "sparse": {"count": len(top),
                       "indices": {"bufferView": glb.accessors[places]["bufferView"], "componentType": 5123},
                       "values": {"bufferView": glb.accessors[values]["bufferView"]}}}
    glb.accessors.append(tall)
    shape = {"attributes": {"POSITION": glb.add("f", "VEC3", points), "NORMAL": glb.add("f", "VEC3", normals),
                            "JOINTS_0": glb.add("B", "VEC4", joints), "WEIGHTS_0": glb.add("f", "VEC4", weights)},
             "indices": glb.add("H", "SCALAR", indices),
             "targets": [{"POSITION": glb.add("f", "VEC3", fat)}, {"POSITION": glb.accessors.index(tall)}]}
    skin = glb.add("f", "MAT4", [[m[r][c] for c in range(4) for r in range(4)] for m in inverse_of_rest()])
    nodes = json.loads(json.dumps(NODES[:4]))
    nodes[0]["children"] = [1, 3]
    nodes[2]["translation"] = [0, 1.4, 0]
    talk = {"name": "talk", "samplers": [{"input": glb.add("f", "SCALAR", [0, 1]), "interpolation": "LINEAR",
                                          "output": glb.add("f", "SCALAR", [0, 0, 1, .5])}],
            "channels": [{"sampler": 0, "target": {"node": 3, "path": "weights"}}]}
    glb.save(path, nodes=nodes, scenes=[{"nodes": [0]}], scene=0, animations=[talk],
             skins=[{"joints": [1, 2], "inverseBindMatrices": skin}],
             meshes=[{"primitives": [shape], "weights": [0, .25], "extras": {"targetNames": ["fat", "tall"]}}])


MOVES = """import bytes
import game
import game.debug as debug
import three
import three.animation as animation
import three.effects as effects
import three.outline as edges
import three.ray as ray
import three.scene as scene

class Log { var text: String = "" }

fn near(a: Float, b: Float, where: String) { assert(abs(a - b) < 0.0003, "${where}: ${a} ${b}") }
fn same(a: animation.Rig, b: animation.Rig, where: String) {
    for i in 0..a.nodeCount() {
        let p = a.nodeTransform(i).values
        let q = b.nodeTransform(i).values
        for j in 0..16 { near(p[j], q[j], where) }
    }
    let p = a.bounds()
    let q = b.bounds()
    for j in 0..4 { near(p[j], q[j], where + " bounds") }
}
// The picture of the graphics card has the outline that rays find on the processor.
fn silhouette(rigs: [animation.Rig], where: String) {
    let world = scene.World()
    world.camera.eye = Vec3(0, 0, -6)
    world.camera.target = Vec3()
    world.camera.orthographicHeight = 4
    for i in 0..rigs.length {
        let node = rigs[i].node()
        node.position = Vec3(i * 0.9 - 0.4, 0, 0)
        node.rotation = Vec3(0, i * 0.7, 0.1)
        node.scale = Vec3(1, 1 - i * 0.2, 1)
        world.addChild(node)
    }
    let target = effects.RenderTarget(80, 80)
    target.begin()
    target.clear(0, 0)
    world.drawPass(scene.ALBEDO)
    target.end()
    let pixels = target.pixels()
    var inside = 0
    var wrong = 0
    for y in 0..40 {
        for x in 0..40 {
            let place = Vec3((x * 2 + 0.5) / 80 * 4 - 2, 2 - (y * 2 + 0.5) / 80 * 4, -6)
            let hit = ray.Ray(place, Vec3(0, 0, 1)).cast(world.root).found
            let drawn = bytes.get(pixels, (y * 2 * 80 + x * 2) * 4 + 3) > 0
            if hit { inside += 1 }
            if hit != drawn { wrong += 1 }
        }
    }
    assert(inside > 60 && wrong <= 2, "${where}: ${wrong} of ${inside} differ")
    world.sky.background = false
    for child in 0..world.root.childCount() { edges.show(world.root.childAt(child), 0x00ff00, 2) }
    target.begin()
    target.clear(0, 0)
    world.draw()
    target.end()
    let lines = target.pixels()
    var close = 0
    var lost = 0
    for y in 4..76 {
        for x in 4..76 {
            let at = (y * 80 + x) * 4
            if bytes.get(lines, at + 1) < 100 || bytes.get(lines, at) > 0 { continue }
            var beside = false
            for i in -3..4 { for j in -3..4 { if bytes.get(pixels, ((y + i) * 80 + x + j) * 4 + 3) > 0 { beside = true } } }
            if beside { close += 1 } else { lost += 1 }
        }
    }
    assert(close > 100 && lost == 0, "${where}: outline ${close} ${lost}")
}

fn main() {
    window(32, 32, "moves", 1)
    let file = Mesh3DModel()
    file.load("rig.glb")
    let a = animation.Rig(file)
    let b = animation.Rig(file)
    // The order and the scale of the weights do not matter for equal clips.
    a.setClips([animation.ClipAt("bend", 0.4, 2), animation.ClipAt("bend", 0.4, 5)])
    b.setPose("bend", 0.4)
    same(a, b, "equal clips")
    a.setClips([animation.ClipAt("bend", 0.3, 3), animation.ClipAt("hop", 1.2, 1)])
    b.blendPose("bend", 0.3, "hop", 1.2, 0.25)
    same(a, b, "weights")
    // Only the knee follows the second clip.
    a.setClips([animation.ClipAt("hop", 1.2), animation.ClipAt("bend", 0.5, 1, a.find("knee"))])
    b.setPose("bend", 0.5)
    let knee = b.nodeTransform(b.find("hip")).inverse().multiply(b.nodeTransform(b.find("knee"))).values
    let mine = a.nodeTransform(a.find("hip")).inverse().multiply(a.nodeTransform(a.find("knee"))).values
    let hop = animation.Rig(file)
    hop.setPose("hop", 1.2)
    for j in 0..16 { near(a.nodeTransform(1).values[j], hop.nodeTransform(1).values[j], "hip of the hop") }
    // The hop gives the knee a scale that the bend does not touch.
    near(knee[0] * 2, mine[0], "knee of the bend")
    a.setPose("bend", 0.9)
    b.setPose("hop", 0.7)
    if GL {
        silhouette([a, b, hop], "skins")
        // Another pose sends no vertices to the graphics card.
        let world = scene.World()
        world.addChild(a.node())
        world.draw()
        let before = debug.stats()
        a.setPose("bend", 0.8)
        world.draw()
        assert(debug.stats().since(before).uploads == 0, "uploads")
        a.setPose("bend", 0.9)
    }
    a.rest()
    b.rest()
    a.turnBone(a.find("knee"), Vec3(0, 0, 0.5))
    assert(a.nodeTransform(2).values[0] != b.nodeTransform(2).values[0], "turned")
    a.turnBone(a.find("knee"), Vec3())
    same(a, b, "turned back")

    // Shapes.
    let puppet = Mesh3DModel()
    puppet.load("shaped.glb")
    let face = animation.Rig(puppet)
    assert(face.shapes() == ["fat", "tall"] || face.shapes().length == 2, "shapes")
    let plain = face.bounds()
    face.setShape("tall", 0)
    let small = face.bounds()
    assert(plain[3] - small[3] > 0.05, "default weight")
    face.setPose("talk", 1)
    face.setShape("fat", 0)
    face.setShape("tall", 0.5)
    let one = face.bounds()
    let other = animation.Rig(puppet)
    other.setPose("talk", 1)
    other.setShape("fat", 0)
    let two = other.bounds()
    for j in 0..4 { near(one[j], two[j], "an animated shape") }
    other.setShape("fat", 1.5)
    assert(other.bounds()[3] > two[3] + 0.01, "fat")
    // Clips of another model, on bones that are twice as long.
    face.learn(file)
    assert(face.clips() == ["talk", "bend", "hop"] || face.clips().length == 3, "learned")
    face.setPose("bend", 0.5)
    b.setPose("bend", 0.5)
    for j in [0, 1, 2, 4, 5, 6, 8, 9, 10] {
        near(face.nodeTransform(face.find("knee")).values[j], b.nodeTransform(b.find("knee")).values[j], "learned turn")
    }
    near(face.nodeTransform(1).inverse().multiply(face.nodeTransform(2)).values[13], 1.4, "own length")
    if GL { silhouette([face, other], "shapes") }

    // Blends.
    let space = animation.Blend().add("bend", 0).add("hop", 2)
    space.x = 0.5
    near(space.weights()[0], 0.75, "between two")
    space.x = -3
    near(space.weights()[0], 1, "outside")
    let field = animation.Blend().add("bend", 0, 0).add("hop", 1, 0).add("talk", 0, 1)
    field.x = 0.25
    field.y = 0.25
    let share = field.weights()
    near(share[1], share[2], "symmetry")
    near(share[0] + share[1] + share[2], 1, "sum")
    space.x = 1
    let player = animation.Player(a)
    player.playBlend(space)
    player.update(0.75)
    // The mix lasts 1.5 seconds, so both clips are at their middle.
    b.blendPose("bend", 0.5, "hop", 1, 0.5)
    same(a, b, "blend in step")
    space.x = 0
    player.update(0)
    near(player.time, 0.5, "same part of the cycle")

    // Marks.
    let log = Log()
    let second = animation.Player(b)
    second.reached.connect(fn(name: String) { log.text += name })
    second.mark("bend", 0, "a")
    second.mark("bend", 0.5, "b")
    second.mark("hop", 1.9, "c")
    second.play("bend", true, 0)
    for i in 0..9 { second.update(0.25) }
    assert(log.text == "ababa", log.text)
    log.text = ""
    second.play("hop", false, 0)
    for i in 0..5 { second.update(0.5) }
    second.update(0.5)
    assert(log.text == "c" && !second.playing, log.text)
    second.speed = -1
    log.text = ""
    second.play("bend", true, 0)
    for i in 0..4 { second.update(0.25) }
    assert(log.text == "ba", "backwards " + log.text)
    second.speed = 1
    second.play("hop", true, 0)
    second.playOver("bend", "knee", false, 0.1)
    second.update(0.5)
    assert(second.playsOver(), "over")
    for i in 0..4 { second.update(0.25) }
    b.setPose("hop", 1.5)
    a.setPose("hop", 1.5)
    assert(!second.playsOver(), "over ends")
    second.update(0)
    same(a, b, "after the clip on top")

    // Swinging bones follow a push, and come back to rest.
    let tail = animation.Swing(a, "hip")
    let holder = a.node()
    a.rest()
    let calm = a.nodeTransform(2).values
    for i in 0..5 { tail.update(1 / 60.0, holder) }
    for j in 0..16 { near(a.nodeTransform(2).values[j], calm[j], "calm") }
    holder.position = Vec3(0.4, 0, 0)
    tail.update(1 / 60.0, holder)
    assert(a.nodeTransform(2).values[12] < calm[12] - 0.05, "left behind")
    let length = (a.nodePosition(2) - a.nodePosition(1)).length()
    near(length, 0.7, "length")
    for i in 0..400 { tail.update(1 / 60.0, holder) }
    for j in 0..16 { near(a.nodeTransform(2).values[j], calm[j], "calm again") }
    tail.gravity = 400
    tail.stiffness = 20
    holder.position = Vec3(0.5, 0, 0)
    for i in 0..400 { tail.update(1 / 60.0, holder) }
    assert(a.nodePosition(2).y < a.nodePosition(1).y, "hangs")
}
"""


def moves(work):
    shaped(work / "assets/shaped.glb")
    for renderer in ("software", "gl"):
        source = work / "moves.rook"
        source.write_text(MOVES.replace("GL", "true" if renderer == "gl" else "false"))
        run(rook, "run", source, "--headless", "--renderer", renderer, "--assets", work / "assets")


def damaged(work):
    """Damaged files give an error or a model, but never a crash."""
    files = [(work / "assets" / name).read_bytes() for name in ("rig.glb", "shaped.glb")]
    source = work / "damaged.rook"
    source.write_text("""import core
import env
import fs
import three
import three.animation as animation
fn main() {
    window(8, 8, "", 1)
    let file = Mesh3DModel()
    file.loadBytes(core.expect(fs.readBytes(env.args()[0])))
    let rig = animation.Rig(file)
    for clip in rig.clips() { rig.setPose(clip, 0.5) }
}
""")
    rng = random.Random(7)
    for i in range(120):
        data = files[i % 2]
        broken = bytearray(data)
        for _ in range(rng.randrange(1, 4)):
            broken[rng.randrange(12, len(data))] = rng.randrange(256)
        if i % 5 == 0:
            broken = broken[:rng.randrange(20, len(data))]
        path = work / f"broken{i}.glb"
        path.write_bytes(broken)
        result = subprocess.run([rook, "run", source, "--headless", "--", path], text=True, capture_output=True, timeout=60)
        assert result.returncode in (0, 1) and "Sanitizer" not in result.stderr, (i, result.returncode, result.stderr)


with tempfile.TemporaryDirectory(prefix="castrel-animation-") as temp:
    work = Path(temp)
    (work / "assets").mkdir()
    build(work / "assets/rig.glb")
    os.chdir(work)
    poses(work)
    passes(work)
    nearest(work)
    reload(work)
    rejects(work)
    moves(work)
    damaged(work)
