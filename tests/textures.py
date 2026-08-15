"""Check compressed textures: the setting of rook.json, what they look like and what they take."""
import io
import json
import math
import os
from pathlib import Path
import struct
import tempfile

from PIL import Image, ImageChops, ImageStat
from render_api import rook, run

GAME = """import game
import game.assets as assets
import game.debug as debug
import game.graphics as gfx
import three
import three.light as light
import three.mesh as mesh
import three.scene as scene

fn main() {
    window(256, 192, "textures", 1)
    let files = assets.AssetManager()
    let limit = LIMIT
    assets.limitTextures(limit)
    if STEPS { assets.stepTextures(16) }
    let photo = files.texture("art/photo.png")
    let glass = files.texture("art/glass.png")
    let odd = files.texture("art/odd.png")
    assert(photo.width() == 512 && photo.height() == 256, "the size of the file")
    let world = scene.World()
    world.sky.background = false
    world.camera.eye = Vec3(0, 0, -2.2)
    world.camera.target = Vec3(0, 0, 0)
    world.addLight(light.Point(Vec3(1, 1, -2), 0xffffff, 12, 9))
    let wall = mesh.instance(files.mesh("art/wall.glb"))
    let other = mesh.instance(files.mesh("art/wall.gltf"))
    wall.position = Vec3(-0.6, -0.4, 0)
    other.position = Vec3(0.6, -0.4, 0)
    world.addChild(wall)
    world.addChild(other)
    print(assets.texturesWaiting() > 0)
    var frames = 0
    var last = 1
    while running() {
        clear(0x203040)
        gfx.push()
        gfx.transform(0, 0, 0, 0.25, 0.25)
        blit(photo.handle, 0, 0, 512, 256, 0, 0, 1, false)
        gfx.pop()
        gfx.push()
        gfx.transform(140, 0, 0, 0.5, 0.5)
        blit(glass.handle, 0, 0, 128, 128, 0, 0, 1, false)
        gfx.pop()
        blit(odd.handle, 0, 0, 30, 30, 215, 0, 1, false)
        world.draw()
        present()
        frames += 1
        if assets.texturesWaiting() > 0 { last = frames + 1 }
        if frames > last {
            print(frames)
            print(debug.textureMemory())
            return
        }
    }
}
"""


def picture(width, height, alpha=False):
    image = Image.new("RGBA", (width, height))
    image.putdata([(int(128 + 100 * math.sin(x / 23 + y / 51)), int(128 + 90 * math.cos(y / 31)),
                    (x + y) * 255 // (width + height),
                    max(0, min(255, int(380 - 9 * math.hypot(x - width / 2, y - height / 2)))) if alpha else 255)
                   for y in range(height) for x in range(width)])
    return image if alpha else image.convert("RGB")


def bumps(size):
    image = Image.new("RGB", (size, size))
    values = []
    for y in range(size):
        for x in range(size):
            a, b = 0.5 * math.sin(x / 9), 0.5 * math.cos(y / 13)
            length = math.sqrt(a * a + b * b + 1)
            values.append(tuple(round((v / length + 1) * 127.5) for v in (a, b, 1)))
    image.putdata(values)
    return image


def data(image, kind="PNG"):
    out = io.BytesIO()
    image.save(out, kind, **({"quality": 95} if kind == "JPEG" else {}))
    return out.getvalue()


def models(folder):
    corners = [(-.5, -.5, 0), (.5, -.5, 0), (.5, .5, 0), (-.5, .5, 0)]
    parts = [b"".join(struct.pack("<3f", *c) for c in corners), struct.pack("<3f", 0, 0, -1) * 4,
             struct.pack("<8f", 0, 1, 1, 1, 1, 0, 0, 0), struct.pack("<6H", 0, 2, 1, 0, 3, 2),
             data(picture(256, 256), "JPEG"), data(bumps(256))]
    body, views = b"", []
    for part in parts:
        views.append({"buffer": 0, "byteOffset": len(body), "byteLength": len(part)})
        body += part + b"\0" * (-len(part) % 4)
    gltf = {
        "asset": {"version": "2.0"}, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3,
                                    "material": 0}]}],
        "materials": [{"doubleSided": True, "normalTexture": {"index": 1},
                       "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0,
                                                "roughnessFactor": 0.5}}],
        "textures": [{"source": 0}, {"source": 1}],
        "images": [{"bufferView": 4, "mimeType": "image/jpeg"}, {"bufferView": 5, "mimeType": "image/png"}],
        "accessors": [{"bufferView": i, "componentType": t, "count": n, "type": k,
                       **({"min": [-.5, -.5, 0], "max": [.5, .5, 0]} if not i else {})}
                      for i, (t, n, k) in enumerate([(5126, 4, "VEC3"), (5126, 4, "VEC3"), (5126, 4, "VEC2"),
                                                     (5123, 6, "SCALAR")])],
        "bufferViews": views, "buffers": [{"byteLength": len(body)}]}
    text = json.dumps(gltf).encode()
    text += b" " * (-len(text) % 4)
    (folder / "wall.glb").write_bytes(
        b"glTF" + struct.pack("<II", 2, 28 + len(text) + len(body)) + struct.pack("<I4s", len(text), b"JSON") + text
        + struct.pack("<I4s", len(body), b"BIN\0") + body)
    (folder / "color.jpg").write_bytes(parts[4])
    (folder / "bumps.png").write_bytes(parts[5])
    (folder / "wall.bin").write_bytes(body)
    gltf["images"] = [{"uri": "color.jpg"}, {"uri": "bumps.png"}]
    gltf["buffers"][0]["uri"] = "wall.bin"
    (folder / "wall.gltf").write_text(json.dumps(gltf))


def difference(a, b, box=None):
    a, b = (Image.open(p).convert("RGB").crop(box) for p in (a, b))
    return max(ImageStat.Stat(ImageChops.difference(a, b)).mean)


def textures():
    os.environ["CASTREL_ASSET_CACHE"] = str(Path("cache").resolve())
    art = Path("demo/assets/art")
    art.mkdir(parents=True)
    Path("demo/src").mkdir()
    picture(512, 256).save(art / "photo.png")
    picture(128, 128, True).save(art / "glass.png")
    picture(30, 30).save(art / "odd.png")
    models(art)

    def bundle(name, settings, limit=0, steps="false"):
        Path("demo/src/main.rook").write_text(GAME.replace("LIMIT", str(limit)).replace("STEPS", steps))
        Path("demo/rook.json").write_text(json.dumps(
            {"name": "demo", "entry": "src/main.rook", "dependencies": {}, "assets": settings}))
        return run(rook, "bundle", "demo", "-o", name).stderr

    def play(name, shot, renderer="gl", formats="", frames=60):
        os.environ["CASTREL_TEXTURES"] = formats
        out = run(f"{name}/demo", "--headless", "--renderer", renderer, "--frames", frames, "--screenshot", shot).stdout
        waiting, count, bytes = out.split()
        return waiting == "true", int(count), int(bytes)

    bundle("plain", {})
    report = bundle("small", {"compress": ["art/"]})
    assert "multiples of four:\n  art/odd.png\n" in report, report
    # odd.png and the copy inside wall.bin, which is no picture, stay.
    pack = Path("small/game.pak").read_bytes()
    assert pack.count(b"CTEX") == 6 and pack.count(b"\x89PNG") == 2, (pack.count(b"CTEX"), pack.count(b"\x89PNG"))

    _, _, before = play("plain", "plain.png")
    for formats in ("", "phone"):
        shot = f"small{formats}.png"
        waiting, _, after = play("small", shot, formats=formats)
        assert not waiting and after <= before / 4, (formats, before, after)
        for box in ((0, 0, 128, 64), (140, 0, 204, 64), (215, 0, 245, 30), (0, 70, 256, 192)):
            assert difference("plain.png", shot, box) < 2.5, (formats, box, difference("plain.png", shot, box))
    # Without support, the pictures unpack to what the graphics card would show.
    _, _, unpacked = play("small", "unpacked.png", formats="plain")
    assert unpacked == before and difference("unpacked.png", "small.png") < 1.5
    play("plain", "soft.png", "software")
    play("small", "softsmall.png", "software")
    assert difference("soft.png", "softsmall.png") < 2.5

    bundle("steps", {"compress": ["art/"]}, steps="true")
    waiting, count, after = play("steps", "steps.png")
    assert waiting and count > 3 and difference("steps.png", "small.png") == 0, (waiting, count)
    run("steps/demo", "--headless", "--renderer", "gl", "--frames", 1, "--screenshot", "early.png")
    assert 0.2 < difference("early.png", "small.png") < 20
    os.environ["CASTREL_LOSE_CONTEXT"] = "4"
    play("steps", "lost.png")
    del os.environ["CASTREL_LOSE_CONTEXT"]
    assert difference("lost.png", "small.png") == 0
    bundle("limit", {"compress": ["art/"]}, limit=64)
    _, _, least = play("limit", "limit.png")
    assert least < after / 6 and difference("limit.png", "small.png") < 12, (least, after)

    for settings, message in (({"compress": True}, "needs a list"), ({"compress": ["arts/"]}, "'compress' names arts/")):
        Path("demo/rook.json").write_text(json.dumps(
            {"name": "demo", "entry": "src/main.rook", "dependencies": {}, "assets": settings}))
        assert message in run(rook, "bundle", "demo", "-o", f"bad{len(message)}", status=1).stderr


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="castrel-textures-") as directory:
        os.chdir(directory)
        textures()
