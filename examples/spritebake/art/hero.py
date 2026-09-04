"""Build assets/hero.glb: a small knight with a skeleton and four animations."""
import json
import math
from pathlib import Path
import struct

BONES = {  # name: (parent, position)
    "hips": (None, (0, .62, 0)), "chest": ("hips", (0, .86, 0)), "head": ("chest", (0, 1.16, 0)),
    "arm.L": ("chest", (.24, 1.06, 0)), "hand.L": ("arm.L", (.31, .82, 0)),
    "arm.R": ("chest", (-.24, 1.06, 0)), "hand.R": ("arm.R", (-.31, .82, 0)),
    "leg.L": ("hips", (.11, .58, 0)), "foot.L": ("leg.L", (.12, .31, 0)),
    "leg.R": ("hips", (-.11, .58, 0)), "foot.R": ("leg.R", (-.12, .31, 0)),
}
NAMES = list(BONES)
MATERIALS = {"skin": (.93, .66, .49), "cloth": (.16, .30, .66), "leather": (.36, .19, .10), "steel": (.62, .68, .78),
             "hair": (.55, .20, .08), "gold": (.95, .70, .20), "ink": (.06, .04, .10)}
parts = {name: ([], [], [], [], []) for name in MATERIALS}


def add(material, points, normals, faces, weigh):
    positions, directions, joints, weights, indices = parts[material]
    base = len(positions)
    for point, normal in zip(points, normals):
        length = math.sqrt(sum(x * x for x in normal)) or 1
        pairs = sorted(weigh(point).items(), key=lambda p: -p[1])[:4]
        total = sum(w for _, w in pairs)
        pairs += [("hips", 0)] * (4 - len(pairs))
        positions.append(point)
        directions.append([x / length for x in normal])
        joints.append([NAMES.index(n) if w else 0 for n, w in pairs])
        weights.append([w / total for _, w in pairs])
    indices.extend(base + i for face in faces for i in face)


def only(bone):
    return lambda point: {bone: 1}


def between(upper, lower, height, soft=.07):
    def weigh(point):
        t = min(1, max(0, (point[1] - height) / (2 * soft) + .5))
        t = t * t * (3 - 2 * t)
        return {upper: t, lower: 1 - t}
    return weigh


def tube(material, rings, weigh, sides=12, caps=True):
    """Rings of (x, y, z, radius x, radius z) from the top to the bottom."""
    points, normals, faces = [], [], []
    for i, (x, y, z, rx, rz) in enumerate(rings):
        above, below = rings[max(0, i - 1)], rings[min(len(rings) - 1, i + 1)]
        slope = (below[3] - above[3]) / max(1e-6, abs(above[1] - below[1]))
        for s in range(sides):
            a = 2 * math.pi * s / sides
            points.append((x + rx * math.cos(a), y, z + rz * math.sin(a)))
            normals.append((math.cos(a) * rz, slope * min(rx, rz), math.sin(a) * rx))
            if i:
                p, q = i * sides + s, i * sides + (s + 1) % sides
                faces += [(p - sides, q - sides, p), (q - sides, q, p)]
    if caps:
        for i, up in ((0, 1), (len(rings) - 1, -1)):
            x, y, z, *_ = rings[i]
            center = len(points)
            points.append((x, y, z))
            normals.append((0, up, 0))
            for s in range(sides):
                points.append(points[i * sides + s])
                normals.append((0, up, 0))
                p, q = center + 1 + s, center + 1 + (s + 1) % sides
                faces.append((center, q, p) if up > 0 else (center, p, q))
    add(material, points, normals, faces, weigh)


def ball(material, center, radius, weigh, bottom=-1.0, top=1.0, rows=10, sides=14):
    points, normals, faces = [], [], []
    for r in range(rows + 1):
        h = top + (bottom - top) * r / rows
        a = math.asin(max(-1, min(1, h)))
        for s in range(sides):
            b = 2 * math.pi * s / sides
            n = (math.cos(a) * math.cos(b), math.sin(a), math.cos(a) * math.sin(b))
            points.append(tuple(c + k * x for c, k, x in zip(center, radius, n)))
            normals.append(tuple(x / k for x, k in zip(n, radius)))
            if r:
                p, q = r * sides + s, r * sides + (s + 1) % sides
                faces += [(p - sides, q - sides, p), (q - sides, q, p)]
    add(material, points, normals, faces, weigh)


def box(material, low, high, weigh):
    for axis in range(3):
        for side in (0, 1):
            u, v = [(1, 2), (2, 0), (0, 1)][axis]
            points = []
            for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)):
                p = [0, 0, 0]
                p[axis] = (low, high)[side][axis]
                p[u] = (low, high)[a][u]
                p[v] = (low, high)[b][v]
                points.append(tuple(p))
            normal = [0, 0, 0]
            normal[axis] = 1 if side else -1
            add(material, points, [normal] * 4, [(0, 1, 2), (0, 2, 3)] if side else [(0, 2, 1), (0, 3, 2)], weigh)


# Body, seen from the front at +Z. The left hand is at +X.
torso = between("chest", "hips", .78, .1)
tube("cloth", [(0, 1.14, 0, .10, .09), (0, 1.10, 0, .20, .13), (0, .98, 0, .215, .145), (0, .84, 0, .185, .13),
               (0, .72, 0, .19, .14), (0, .60, 0, .235, .18), (0, .50, 0, .27, .21)], torso, 16)
tube("leather", [(0, .765, 0, .197, .145), (0, .705, 0, .203, .15)], torso, 16)
box("gold", (-.04, .70, .13), (.04, .77, .165), torso)
tube("steel", [(0, 1.13, 0, .12, .105), (0, 1.07, 0, .225, .155), (0, .97, 0, .232, .16), (0, .93, 0, .22, .152)],
     only("chest"), 16)
tube("skin", [(0, 1.20, 0, .06, .06), (0, 1.12, 0, .065, .065)], only("chest"))
ball("skin", (0, 1.33, .01), (.17, .18, .165), only("head"))
ball("hair", (0, 1.355, -.02), (.19, .19, .185), only("head"), bottom=.12)
ball("hair", (0, 1.31, -.07), (.185, .19, .15), only("head"))
for x in (-.065, .065):
    ball("ink", (x, 1.325, .165), (.02, .034, .014), only("head"), rows=4, sides=8)
for side, x in (("L", 1), ("R", -1)):
    elbow = between(f"arm.{side}", f"hand.{side}", .82)
    ball("steel", (x * .25, 1.07, 0), (.095, .085, .095), only(f"arm.{side}"), rows=6, sides=10)
    tube("cloth", [(x * .25, 1.06, 0, .06, .06), (x * .28, .94, 0, .058, .058), (x * .305, .84, 0, .054, .054),
                   (x * .31, .80, 0, .053, .053), (x * .315, .72, 0, .05, .05)], elbow, 10)
    tube("leather", [(x * .313, .76, 0, .062, .062), (x * .318, .68, 0, .055, .055)], elbow, 10)
    ball("skin", (x * .32, .64, .005), (.052, .06, .052), only(f"hand.{side}"), rows=6, sides=10)
    knee = between(f"leg.{side}", f"foot.{side}", .31)
    tube("ink", [(x * .105, .60, 0, .09, .09), (x * .112, .44, 0, .082, .082), (x * .118, .33, 0, .072, .072),
                 (x * .12, .28, 0, .07, .07), (x * .12, .20, 0, .066, .066)], knee, 10)
    tube("leather", [(x * .12, .25, 0, .085, .085), (x * .12, .12, .005, .075, .08), (x * .12, .02, .02, .082, .12),
                     (x * .12, 0, .02, .08, .118)], only(f"foot.{side}"), 12)
# The sword is built upright, then turned forward in the fist.
hold = only("hand.R")
before = {name: len(part[0]) for name, part in parts.items()}
tube("leather", [(-.32, .72, .04, .018, .018), (-.32, .56, .04, .018, .018)], hold, 8)
ball("gold", (-.32, .55, .04), (.03, .03, .03), hold, rows=4, sides=8)
box("gold", (-.41, .72, .02), (-.23, .75, .06), hold)
for sx in (1, -1):
    add("steel", [(-.32, .75, .058), (-.32 + sx * .038, .75, .04), (-.32 + sx * .034, 1.25, .04), (-.32, 1.36, .04), (-.32, 1.24, .056)],
        [(sx * .4, 0, 1)] * 5, [(0, 1, 2), (0, 2, 4), (4, 2, 3)] if sx > 0 else [(0, 2, 1), (0, 4, 2), (4, 3, 2)], hold)
    add("steel", [(-.32, .75, .022), (-.32 + sx * .038, .75, .04), (-.32 + sx * .034, 1.25, .04), (-.32, 1.36, .04), (-.32, 1.24, .024)],
        [(sx * .4, 0, -1)] * 5, [(0, 2, 1), (0, 4, 2), (4, 3, 2)] if sx > 0 else [(0, 1, 2), (0, 2, 4), (4, 2, 3)], hold)
cosine, sine = math.cos(math.radians(75)), math.sin(math.radians(75))
for name, (positions, directions, *_) in parts.items():
    for i in range(before[name], len(positions)):
        x, y, z = positions[i][0], positions[i][1] - .64, positions[i][2] - .04
        positions[i] = (x, .64 + y * cosine - z * sine, .015 + y * sine + z * cosine)
        x, y, z = directions[i]
        directions[i] = [x, y * cosine - z * sine, y * sine + z * cosine]


def turn(x=0, y=0, z=0):
    """A quaternion from degrees around x, then y, then z."""
    result = (0, 0, 0, 1)
    for axis, angle in ((0, x), (1, y), (2, z)):
        half = math.radians(angle) / 2
        b = [0, 0, 0, math.cos(half)]
        b[axis] = math.sin(half)
        ax, ay, az, aw = result
        bx, by, bz, bw = b
        result = (bw * ax + bx * aw + by * az - bz * ay, bw * ay - bx * az + by * aw + bz * ax,
                  bw * az + bx * ay - by * ax + bz * aw, bw * aw - bx * ax - by * ay - bz * az)
    return result


def wave(t, shift=0):
    return math.sin(2 * math.pi * (t + shift))


def idle(t):
    breath = wave(t)
    return {"hips": (turn(), (0, -.008 - .008 * breath, 0)), "chest": turn(2 + 1.5 * breath), "head": turn(-2 - breath, 4 * wave(t, .1)),
            "arm.L": turn(4 + 3 * breath, 0, 5), "hand.L": turn(-14), "arm.R": turn(-6 - 3 * breath, 0, -6),
            "hand.R": turn(-30), "leg.L": turn(-2, 0, 2), "leg.R": turn(-2, 0, -2), "foot.L": turn(4), "foot.R": turn(4)}


def stride(t, reach, bend, lean, bounce, swing):
    pose = {"hips": (turn(lean, 7 * wave(t)), (0, bounce * (abs(wave(t)) - 1), 0)),
            "chest": turn(lean * .5, -12 * wave(t)), "head": turn(-lean, 5 * wave(t))}
    for side, shift in (("L", 0), ("R", .5)):
        pose[f"leg.{side}"] = turn(-reach * wave(t, shift) - lean)
        pose[f"foot.{side}"] = turn(bend * max(0, wave(t, shift + .3)) + 5)
        pose[f"arm.{side}"] = turn(swing * wave(t, shift), 0, 6 if side == "L" else -6)
        pose[f"hand.{side}"] = turn(-20 - swing * .5 * (1 - wave(t, shift)))
    # The sword arm swings less, so that the blade stays in front.
    pose["arm.R"] = turn(-swing * .5 + swing * .35 * wave(t, .5), 0, -9)
    pose["hand.R"] = turn(-34 - swing * .1 * (1 - wave(t, .5)))
    return pose


def slash(t):
    keys = [(0, -6, 0, -30, 0, 0), (.3, -130, -25, 0, -28, -6), (.45, -60, 25, 0, 25, 14), (.6, 5, 40, 10, 34, 16), (1, -6, 0, -30, 0, 0)]
    for a, b in zip(keys, keys[1:]):
        if t <= b[0]:
            u = (t - a[0]) / (b[0] - a[0])
            u = u * u * (3 - 2 * u)
            arm, out, hand, twist, lean = (p + (q - p) * u for p, q in zip(a[1:], b[1:]))
            return {"hips": (turn(lean * .4, twist * .3), (0, -.03, 0)), "chest": turn(lean, twist), "head": turn(-lean, -twist * .7),
                    "arm.R": turn(arm, 0, -10 + out * .4), "hand.R": turn(hand), "arm.L": turn(20 + lean, 0, 14), "hand.L": turn(-45),
                    "leg.L": turn(-24, 0, 4), "foot.L": turn(20), "leg.R": turn(18, 0, -4), "foot.R": turn(16)}
    raise ValueError(t)


CLIPS = {"idle": (idle, 1.6, 16), "walk": (lambda t: stride(t, 26, 48, 3, .03, 24), .8, 16),
         "run": (lambda t: stride(t, 44, 85, 12, .06, 46), .55, 16), "slash": (slash, .6, 20)}

blob, views, accessors = b"", [], []


def store(form, kind, rows):
    global blob
    width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4, "MAT4": 16}[kind]
    rows = [row if isinstance(row, (tuple, list)) else (row,) for row in rows]
    data = b"".join(struct.pack(f"<{width}{form}", *row) for row in rows)
    views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
    entry = {"bufferView": len(views) - 1, "count": len(rows), "type": kind,
             "componentType": {"f": 5126, "H": 5123, "B": 5121}[form]}
    if form == "f" and kind in ("SCALAR", "VEC3"):
        rows = [struct.unpack(f"<{width}f", struct.pack(f"<{width}f", *row)) for row in rows]
        entry["min"] = [min(row[i] for row in rows) for i in range(width)]
        entry["max"] = [max(row[i] for row in rows) for i in range(width)]
    accessors.append(entry)
    blob += data + b"\0" * (-len(data) % 4)
    return len(accessors) - 1


primitives, materials = [], []
for name, (points, normals, joints, weights, indices) in parts.items():
    primitives.append({"attributes": {"POSITION": store("f", "VEC3", points), "NORMAL": store("f", "VEC3", normals),
                                      "JOINTS_0": store("B", "VEC4", joints), "WEIGHTS_0": store("f", "VEC4", weights)},
                       "indices": store("H", "SCALAR", indices), "material": len(materials)})
    metal = name in ("steel", "gold")
    materials.append({"name": name, "pbrMetallicRoughness": {"baseColorFactor": [*MATERIALS[name], 1],
                                                             "metallicFactor": .6 if metal else 0, "roughnessFactor": .4 if metal else .85}})
nodes, places = [], {}
for name, (parent, at) in BONES.items():
    origin = BONES[parent][1] if parent else (0, 0, 0)
    places[name] = [a - b for a, b in zip(at, origin)]
    nodes.append({"name": name, "translation": [round(x, 6) for x in places[name]]})
    if parent:
        nodes[NAMES.index(parent)].setdefault("children", []).append(len(nodes) - 1)
nodes += [{"name": "body", "mesh": 0, "skin": 0}, {"name": "hero", "children": [0, len(NAMES)]}]
inverse = [[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, *(-x for x in at), 1] for _, at in BONES.values()]
skin = {"joints": list(range(len(NAMES))), "skeleton": 0, "inverseBindMatrices": store("f", "MAT4", inverse)}
animations = []
for name, (pose, seconds, steps) in CLIPS.items():
    times = store("f", "SCALAR", [seconds * i / steps for i in range(steps + 1)])
    samplers, channels = [], []
    frames = [pose(i / steps) for i in range(steps + 1)]
    for bone in NAMES:
        values = [frame.get(bone, turn()) for frame in frames]
        moves = isinstance(values[0], tuple) and isinstance(values[0][0], tuple)
        tracks = [("rotation", "VEC4", [v[0] for v in values] if moves else values)]
        if moves:
            tracks.append(("translation", "VEC3", [[a + b for a, b in zip(places[bone], v[1])] for v in values]))
        for path, kind, rows in tracks:
            channels.append({"sampler": len(samplers), "target": {"node": NAMES.index(bone), "path": path}})
            samplers.append({"input": times, "output": store("f", kind, rows)})
    animations.append({"name": name, "samplers": samplers, "channels": channels})
text = json.dumps({"asset": {"version": "2.0", "generator": "Castrel hero.py"}, "scene": 0, "scenes": [{"nodes": [len(nodes) - 1]}],
                   "nodes": nodes, "meshes": [{"name": "knight", "primitives": primitives}], "skins": [skin],
                   "materials": materials, "animations": animations, "buffers": [{"byteLength": len(blob)}],
                   "bufferViews": views, "accessors": accessors}, separators=(",", ":")).encode()
text += b" " * (-len(text) % 4)
Path(__file__).resolve().parents[1].joinpath("assets/hero.glb").write_bytes(
    struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
    struct.pack("<II", len(blob), 0x004E4942) + blob)
