"""Build the pictures, sounds and the model that the guide and its samples share."""
import json
import math
from pathlib import Path
import random
import struct
import sys
import wave

from PIL import Image, ImageChops, ImageDraw, ImageFilter

out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "examples/shared"
out.mkdir(parents=True, exist_ok=True)
INK = (43, 33, 48, 255)


def outlined(image):
    alpha = image.getchannel("A")
    grown = alpha.copy()
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        grown = ImageChops.lighter(grown, ImageChops.offset(alpha, dx, dy))
    result = Image.new("RGBA", image.size)
    result.paste(INK, (0, 0), grown)
    result.alpha_composite(image)
    return result


def fox(step):
    image = Image.new("RGBA", (24, 24))
    draw = ImageDraw.Draw(image)
    fur, shade, cream, dark = (236, 126, 52), (196, 88, 42), (255, 238, 214), (84, 52, 58)
    bob = (0, 1, 0, 1)[step]
    near, far = ((3, -3), (1, 1), (-3, 3), (-1, -1))[step]
    for x, swing, color in ((8, far, shade), (15, -far, shade), (7, near, fur), (14, -near, fur)):
        lift = 1 if swing in (1, -1) else 0
        draw.line((x + 1, 16 + bob, x + 1 + swing, 20 - lift), fill=color, width=2)
        draw.rectangle((x + swing, 21 - lift, x + 2 + swing, 22 - lift), fill=dark)
    tail = (0, 1, 2, 1)[step]
    draw.ellipse((1, 8 + tail, 8, 14 + tail), fill=shade)
    draw.ellipse((1, 8 + tail, 4, 12 + tail), fill=cream)
    draw.rounded_rectangle((6, 11 + bob, 17, 17 + bob), 3, fill=fur)
    draw.line((8, 17 + bob, 15, 17 + bob), fill=cream)
    draw.polygon(((13, 7 + bob), (14, 2 + bob), (17, 6 + bob)), fill=shade)
    draw.polygon(((16, 7 + bob), (18, 2 + bob), (20, 7 + bob)), fill=fur)
    draw.rounded_rectangle((13, 6 + bob, 20, 13 + bob), 2, fill=fur)
    draw.rectangle((17, 11 + bob, 21, 13 + bob), fill=cream)
    draw.rectangle((21, 10 + bob, 22, 11 + bob), fill=dark)
    draw.rectangle((18, 8 + bob, 18, 9 + bob), fill=INK)
    return outlined(image)


def gem(step):
    image = Image.new("RGBA", (24, 24))
    draw = ImageDraw.Draw(image)
    wide = (7, 5, 2, 5)[step]
    mid = 12
    draw.polygon(((mid - wide, 9), (mid - wide // 2, 5), (mid + wide // 2, 5), (mid + wide, 9), (mid, 19)),
                 fill=(150, 226, 240))
    draw.polygon(((mid, 9), (mid + wide, 9), (mid, 19)), fill=(92, 184, 222))
    draw.polygon(((mid - wide, 9), (mid - wide // 2, 5), (mid + wide // 2, 5), (mid + wide, 9)), fill=(214, 248, 252))
    return outlined(image)


def flag(step):
    image = Image.new("RGBA", (24, 24))
    draw = ImageDraw.Draw(image)
    draw.rectangle((5, 3, 6, 22), fill=(170, 128, 88))
    for x in range(7, 20):
        y = round(math.sin((x - 7) * 0.55 - step * math.pi / 2) * min(1.4, (x - 7) * 0.3))
        draw.line((x, 4 + y, x, 12 + y), fill=(232, 86, 78) if x < 17 or (x + step) % 2 else (200, 62, 66))
    return outlined(image)


def sprites():
    sheet = Image.new("RGBA", (96, 72))
    for row, draw in enumerate((fox, gem, flag)):
        for step in range(4):
            sheet.paste(draw(step), (step * 24, row * 24))
    sheet.save(out / "sprites.png", optimize=True)


def ground():
    random.seed(5)
    sheet = Image.new("RGBA", (128, 16), (150, 104, 74, 255))
    draw = ImageDraw.Draw(sheet)
    for tile in range(8):
        for _ in range(3):
            x, y = tile * 16 + random.randrange(1, 12), random.randrange(7 if tile < 4 else 1, 14)
            wide = random.randrange(2, 4)
            draw.rectangle((x, y, x + wide, y + 1), fill=(126, 84, 64, 255))
            draw.line((x, y, x + wide - 1, y), fill=(178, 130, 92, 255))
    for x in range(64):
        deep = 4 + (x * 7 % 5 in (0, 3)) + (x * 5 % 8 == 0)
        draw.line((x, 0, x, deep), fill=(92, 168, 84, 255))
        draw.point((x, deep), fill=(64, 130, 76, 255))
        draw.point((x, 0), fill=(168, 216, 110, 255))
    sheet.save(out / "tiles.png", optimize=True)


def blend(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def sky():
    image = Image.new("RGB", (384, 216))
    draw = ImageDraw.Draw(image)
    for y in range(0, 216, 4):
        draw.rectangle((0, y, 384, y + 3), fill=blend((104, 176, 226), (226, 240, 232), min(1, y / 170)))
    draw.ellipse((286, 30, 318, 62), fill=(255, 244, 200))
    for x, y, size in ((40, 52, 15), (170, 84, 11), (240, 40, 9), (346, 104, 14)):
        for shift in (-384, 0, 384):
            for dx, dy, r in ((-1.3, 0.3, 0.6), (-0.5, -0.1, 0.9), (0.5, 0, 0.75), (1.3, 0.35, 0.5)):
                left, top, radius = x + shift + dx * size, y + dy * size, r * size
                draw.pieslice((left - radius, top - radius, left + radius, top + radius), 180, 360,
                              fill=(250, 253, 252))
    image.save(out / "sky.png", optimize=True)


def hills():
    random.seed(11)
    image = Image.new("RGBA", (480, 216))
    draw = ImageDraw.Draw(image)
    turn = math.tau / 480
    layers = ((126, (150, 196, 196), ((9, 2, 0.4), (5, 5, 1.1))), (150, (112, 168, 158), ((10, 3, 2.0), (4, 7, 0.2))),
              (176, (74, 132, 122), ((8, 2, 4.1), (5, 6, 2.3))))
    for level, color, waves in layers:
        top = [round(level + sum(a * math.sin(x * turn * n + p) for a, n, p in waves)) for x in range(480)]
        for x in range(480):
            draw.line((x, top[x], x, 215), fill=(*color, 255))
        for _ in range(30 if level > 130 else 0):
            x, tall = random.randrange(8, 472), random.randrange(8, 15)
            for row in range(tall):
                wide = (row % 4 + row // 2) // 2
                draw.line((x - wide, top[x] - tall + row + 2, x + wide, top[x] - tall + row + 2), fill=(*color, 255))
    image.save(out / "hills.png", optimize=True)


def evening():
    small = Image.new("RGB", (512, 256))
    stops = ((0, (38, 52, 92)), (0.3, (92, 104, 150)), (0.47, (244, 190, 160)), (0.5, (255, 216, 170)),
             (0.56, (150, 128, 134)), (1, (58, 56, 74)))
    pixels = small.load()
    for y in range(256):
        at = y / 255
        for (a, first), (b, second) in zip(stops, stops[1:]):
            if a <= at <= b:
                row = blend(first, second, (at - a) / (b - a))
        for x in range(512):
            glow = math.exp(-((x - 390) ** 2 / 2600 + (y - 112) ** 2 / 700)) * 0.75
            pixels[x, y] = blend(row, (255, 240, 205), glow)
    image = small.resize((2048, 1024), Image.BICUBIC).filter(ImageFilter.GaussianBlur(4))
    ImageDraw.Draw(image).ellipse((1546, 432, 1574, 460), fill=(255, 250, 232))
    image.save(out / "evening.png", optimize=True)


def sound(name, rate, seconds, notes):
    data = [0.0] * int(rate * seconds)
    for start, pitch, length, volume in notes:
        hertz = 440 * 2 ** ((pitch - 69) / 12)
        for i in range(int(length * rate)):
            t = i / rate
            fade = min(1, t * 200) * math.exp(-t * 5 / length) * min(1, (length - t) * 50)
            tone = math.sin(math.tau * hertz * t) + 0.3 * math.sin(math.tau * hertz * 2 * t) * math.exp(-t * 9)
            data[(int(start * rate) + i) % len(data)] += tone * fade * volume
    with wave.open(str(out / name), "wb") as file:
        file.setparams((1, 2, rate, 0, "NONE", ""))
        file.writeframes(b"".join(struct.pack("<h", round(max(-1, min(1, v)) * 32000)) for v in data))


def sounds():
    sound("chime.wav", 22050, 0.25, ((0, 84, 0.1, 0.4), (0.07, 91, 0.18, 0.45)))
    notes = []
    for bar, chord in enumerate(((48, 60, 64, 67, 71), (45, 57, 60, 64, 67), (41, 57, 60, 65, 69), (43, 59, 62, 67, 69)) * 2):
        notes.append((bar * 1.5, chord[0], 1.8, 0.28))
        for step, note in enumerate((1, 2, 3, 4, 3, 2)):
            notes.append((bar * 1.5 + step * 0.25, chord[note] + (12 if bar > 3 and step % 3 == 0 else 0), 0.9, 0.15))
    sound("theme.wav", 11025, 12, notes)


def face(mesh, *corners):
    a, b, c = corners[:3]
    u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
    normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    size = math.sqrt(sum(n * n for n in normal)) or 1
    start = len(mesh[0])
    for i, corner in enumerate(corners):
        mesh[0].append(corner)
        mesh[1].append(tuple(n / size for n in normal))
        mesh[2].append(((0, 1), (1, 1), (1, 0), (0, 0))[i])
    mesh[3].extend(range(start, start + 3))
    if len(corners) == 4:
        mesh[3].extend((start, start + 2, start + 3))


def box():
    mesh = ([], [], [], [])
    p = [(x, y, z) for x in (-.5, .5) for y in (0, 1) for z in (-.5, .5)]
    for quad in ((1, 5, 7, 3), (4, 0, 2, 6), (5, 4, 6, 7), (0, 1, 3, 2), (3, 7, 6, 2), (0, 4, 5, 1)):
        face(mesh, *(p[i] for i in quad))
    return mesh


def roof():
    mesh = ([], [], [], [])
    a, b, c, d, e, f = (-.5, 0, .5), (.5, 0, .5), (.5, 0, -.5), (-.5, 0, -.5), (-.5, 1, 0), (.5, 1, 0)
    for corners in ((a, b, f, e), (c, d, e, f), (b, c, f), (d, a, e), (d, c, b, a)):
        face(mesh, *corners)
    return mesh


def cone(top, sides=10):
    mesh = ([], [], [], [])
    for i in range(sides):
        a, b = math.tau * i / sides, math.tau * (i + 1) / sides
        low = ((math.cos(b) / 2, 0, math.sin(b) / 2), (math.cos(a) / 2, 0, math.sin(a) / 2))
        high = ((low[1][0] * top, 1, low[1][2] * top), (low[0][0] * top, 1, low[0][2] * top))
        if top:
            face(mesh, *low, *high)
            face(mesh, (0, 1, 0), high[1], high[0])
        else:
            face(mesh, *low, (0, 1, 0))
        face(mesh, (0, 0, 0), low[1], low[0])
    return mesh


def texture(kind):
    random.seed(kind)
    image = Image.new("RGB", (64, 64), (226, 226, 226))
    draw = ImageDraw.Draw(image)
    for row in range(8):
        for col in range(-1, 8):
            shade = 255 - random.randrange(44)
            x = col * 8 + (row % 2) * 4
            if kind == 0:
                draw.rectangle((x, row * 8, x + 6, row * 8 + 6), fill=(shade,) * 3)
            else:
                draw.ellipse((x, row * 8, x + 9, row * 8 + 7), fill=(shade,) * 3)
    path = out / "texture.tmp.png"
    image.save(path, optimize=True)
    data = path.read_bytes()
    path.unlink()
    return data


def hamlet():
    random.seed(21)
    shapes = {"box": box(), "roof": roof(), "cone": cone(0), "drum": cone(0.82), "disk": cone(1, 32)}
    colors = {"grass": (.35, .55, .24), "cliff": (.42, .33, .28), "wall": (.86, .78, .64), "tile": (.72, .25, .16),
              "slate": (.24, .33, .45), "wood": (.33, .2, .12), "leaf": (.13, .36, .2), "moss": (.24, .46, .19),
              "stone": (.55, .55, .54), "sail": (.9, .86, .76), "glass": (.95, .68, .3)}
    meshes, names, views, blob, accessors = [], {}, [], bytearray(), []

    def view(data, **more):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), **more})
        blob.extend(data)
        return len(views) - 1

    def accessor(values, kind, width):
        flat = [v for value in values for v in value] if width > 1 else values
        code, number = ("H", 5123) if width == 1 else ("f", 5126)
        entry = {"bufferView": view(struct.pack(f"<{len(flat)}{code}", *flat), target=34963 if width == 1 else 34962),
                 "componentType": number, "count": len(values), "type": kind}
        if width == 3:
            entry["min"] = [min(v[i] for v in values) for i in range(3)]
            entry["max"] = [max(v[i] for v in values) for i in range(3)]
        accessors.append(entry)
        return len(accessors) - 1

    parts = {name: (accessor(m[0], "VEC3", 3), accessor(m[1], "VEC3", 3), accessor(m[2], "VEC2", 2),
                    accessor(m[3], "SCALAR", 1)) for name, m in shapes.items()}
    materials = []
    for name, color in colors.items():
        material = {"name": name, "pbrMetallicRoughness": {
            "baseColorFactor": [*color, 1], "metallicFactor": 0, "roughnessFactor": .45 if name == "slate" else .9}}
        if name in ("tile", "slate", "wall"):
            material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": 0 if name == "wall" else 1}
        if name == "glass":
            material["emissiveFactor"] = [1, .62, .22]
        materials.append(material)
    nodes = []

    def put(shape, color, x, y, z, w, h, d, angle=0.0, parent=None, roll=0.0):
        key = (shape, color)
        if key not in names:
            position, normal, uv, index = parts[shape]
            names[key] = len(meshes)
            meshes.append({"name": f"{color} {shape}", "primitives": [{
                "attributes": {"POSITION": position, "NORMAL": normal, "TEXCOORD_0": uv}, "indices": index,
                "material": list(colors).index(color)}]})
        if parent:
            px, py, pz, turn = parent
            x, z = px + x * math.cos(turn) + z * math.sin(turn), pz - x * math.sin(turn) + z * math.cos(turn)
            y += py
            angle += turn
        rotation = [0, math.sin(angle / 2), 0, math.cos(angle / 2)]
        if roll:
            s, c = math.sin(roll / 2), math.cos(roll / 2)
            rotation = [rotation[1] * s, rotation[1] * c, rotation[3] * s, rotation[3] * c]
        nodes.append({"mesh": names[key], "translation": [round(v, 4) for v in (x, y, z)],
                      "rotation": [round(v, 5) for v in rotation], "scale": [w, h, d]})

    put("disk", "grass", 0, -.5, 0, 19, .5, 19)
    put("disk", "cliff", 0, -1.3, 0, 18, .8, 18)
    put("drum", "cliff", 0, -2.5, 0, 13, 1.2, 13)
    homes = [(-4.6, -2.6, .5), (-1.3, -5.2, .1), (3.1, -4.3, -.5), (5.2, -.4, -1.2), (-5.4, 1.9, 1.3), (2.6, 2.4, 2.7)]
    for i, (x, z, turn) in enumerate(homes):
        at = (x, 0, z, turn)
        put("box", "stone", 0, 0, 0, 2.3, .18, 1.9, parent=at)
        put("box", "wall", 0, .18, 0, 2.1, 1.15, 1.7, parent=at)
        put("roof", "slate" if i % 3 == 2 else "tile", 0, 1.3, 0, 2.5, 1.05, 2.1, parent=at)
        put("box", "wood", -.5, .18, .86, .46, .85, .06, parent=at)
        put("box", "glass", .45, .6, .86, .5, .42, .06, parent=at)
        put("box", "glass", 0, .6, -.86, .5, .42, .06, parent=at)
        put("box", "stone", .6, 1.5, -.35, .32, 1.1, .32, parent=at)
    mill = (-2.2, 0, 4.6, .35)
    put("drum", "wall", 0, 0, 0, 2.5, 3.5, 2.5, parent=mill)
    put("cone", "tile", 0, 3.5, 0, 2.5, 1.3, 2.5, parent=mill)
    put("box", "wood", 0, 0, 1.18, .7, 1.1, .2, parent=mill)
    put("box", "wood", 0, 3.3, 1.25, .2, .2, .7, parent=mill)
    for i in range(4):
        put("box", "sail", 0, 3.4, 1.62, .5, 2.5, .06, parent=mill, roll=.35 + i * math.pi / 2)
    for i in range(9):
        put("disk", "stone", -2.6 + i * .62, 0, 1.7 - math.sin(i * .8) * .5, .5, .04, .5)
    planted = 0
    while planted < 32:
        angle, far = random.uniform(0, math.tau), random.uniform(5.6, 8.8)
        x, z = far * math.cos(angle), far * math.sin(angle)
        if any(math.hypot(x - a, z - b) < 2 for a, b in [h[:2] for h in homes] + [(-2.2, 4.6), (-2, 6.6)]):
            continue
        size = round(random.uniform(.8, 1.3), 2)
        leaf = "moss" if random.random() < .35 else "leaf"
        put("drum", "wood", x, 0, z, .24 * size, .5 * size, .24 * size)
        put("cone", leaf, x, .4 * size, z, 1.3 * size, 1.3 * size, 1.3 * size)
        put("cone", leaf, x, 1.1 * size, z, .95 * size, 1.2 * size, .95 * size)
        planted += 1

    images = [{"bufferView": view(texture(kind)), "mimeType": "image/png"} for kind in (0, 1)]
    root = len(nodes)
    nodes.append({"name": "hamlet", "children": list(range(root))})
    document = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [root]}], "nodes": nodes,
                "meshes": meshes, "materials": materials, "textures": [{"source": 0}, {"source": 1}], "images": images,
                "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    blob.extend(b"\0" * (-len(blob) % 4))
    document = struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) + blob
    (out / "hamlet.glb").write_bytes(struct.pack("<4sII", b"glTF", 2, len(document) + 12) + document)
    print(f"{len(nodes)} nodes")


for build in (sprites, ground, sky, hills, evening, sounds, hamlet):
    build()
