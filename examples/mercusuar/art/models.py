import math
import random

from mathutils import Matrix, Vector, noise

from kit import Group, at, blend, rgb, shade

STONE = rgb(0x6f7488)
DARK_STONE = rgb(0x4d5268)
WALL = rgb(0xe9e1d2)
RED = rgb(0xb8402f)
WOOD = rgb(0x7d5a41)
OLD_WOOD = rgb(0x5e4a40)
IRON = rgb(0x32343f)
BRASS = rgb(0xb98a45)
GRASS = rgb(0x5d7a4c)
WARM = rgb(0xffb45c)
SLATE = rgb(0x46506a)
CLAY = rgb(0xa5553c)
CLOTH = rgb(0xe8d9bd)


def window(g, x, y, z, turn, w=.3, h=.42, lit=1, frame=WOOD):
    """A window that faces along `turn`, with frame, bars, sill and a warm pane."""
    old = g.frame
    g.frame = old @ at(x, y, z, turn)
    g.box((0, 0, 0), (.06, w, h), WARM if lit else rgb(0x27304a), 0, glow=lit)
    t = min(.05, w * .15)
    g.box((.03, 0, h / 2), (.1, w + t * 2.4, t), frame, .012)
    g.box((.05, 0, -h / 2), (.06 + t * 2, w + t * 3, t), frame, .012 * (t > .04))
    for side in (-1, 1):
        g.box((.03, side * w / 2, 0), (.05 + t, t, h), frame, .012 * (t > .04))
    g.box((.04, 0, 0), (.05, .025, h), frame, 0)
    g.box((.04, 0, h * .1), (.05, w, .025), frame, 0)
    g.frame = old


def lighthouse(g, x, y, z):
    old = g.frame
    g.frame = old @ at(x, y, z)
    for i, (r, h) in enumerate(((1.95, .28), (1.7, .28))):
        g.lathe(((r, i * .28 - .6), (r, i * .28 + h - .05), (r - .05, i * .28 + h)), shade(STONE, 1.1), 24, smooth=False)
    height, base, top = 8.2, 1.32, .82

    def radius(t):
        return top + (base - top) * (1 - t) ** 1.45
    rows = 41
    rnd = random.Random(4)
    for i in range(rows):
        a, b = i / rows, (i + 1) / rows
        band = int(a * 5)
        tone = RED if band % 2 else WALL
        sides = 22
        for k in range(sides):
            # Courses of single stones, each with a slightly different tone.
            turn = 2 * math.pi * (k + (i % 2) * .5) / sides
            ra, rb = radius(a), radius(b)
            w = 2 * math.pi * ra / sides
            g.box((math.cos(turn) * (ra - .06), math.sin(turn) * (ra - .06), .5 + (a + b) / 2 * height),
                  (.17, w * 1.0, height / rows * .97), shade(tone, rnd.uniform(.84, 1.07)), 0, turn, front=True)
    g.lathe([(radius(t / 10) - .1, .5 + t / 10 * height) for t in range(11)], shade(DARK_STONE, .7), 22)
    for t, turn in ((.2, -1.9), (.42, -.9), (.62, -1.75), (.82, -1.0)):
        r = radius(t)
        window(g, math.cos(turn) * (r + .02), math.sin(turn) * (r + .02), .5 + t * height, turn, .24, .44, 1, shade(STONE, 1.2))
    turn = -1.35
    g.box((math.cos(turn) * 1.3, math.sin(turn) * 1.3, 1.12), (.22, .74, 1.24), shade(STONE, 1.2), .03, turn)
    g.box((math.cos(turn) * 1.38, math.sin(turn) * 1.38, 1.06), (.14, .54, 1.1), rgb(0x2f5a63), .02, turn)
    g.box((math.cos(turn + .12) * 1.47, math.sin(turn + .12) * 1.47, 1.06), (.06, .06, .06), BRASS, .01, turn)
    for i in range(3):
        g.box((math.cos(turn) * (1.55 + i * .2), math.sin(turn) * (1.55 + i * .2), .4 - i * .16), (.5, .95 + i * .2, .16), shade(STONE, 1.1), .02, turn)
    deck = .5 + height
    g.lathe(((.82, deck - .25), (.98, deck - .12), (1.3, deck), (1.34, deck + .05), (1.34, deck + .13), (1.3, deck + .17), (.4, deck + .17)), WALL, 32, smooth=False)
    for k in range(12):
        turn = 2 * math.pi * k / 12
        c, s = math.cos(turn), math.sin(turn)
        g.beam((c * .84, s * .84, deck - .6), (c * 1.24, s * 1.24, deck - .02), .045, IRON)
        g.beam((c * 1.24, s * 1.24, deck + .15), (c * 1.24, s * 1.24, deck + .72), .024, IRON)
        g.lathe(((0, .0), (.04, .03), (.04, .07), (0, .1)), BRASS, 8, (c * 1.24, s * 1.24, deck + .7))
    for h, w in ((.68, .026), (.48, .014), (.32, .014)):
        for k in range(36):
            a, b = 2 * math.pi * k / 36, 2 * math.pi * (k + 1) / 36
            g.beam((math.cos(a) * 1.24, math.sin(a) * 1.24, deck + h), (math.cos(b) * 1.24, math.sin(b) * 1.24, deck + h), w, IRON, sides=5)
    room = deck + .17
    g.lathe(((.72, room), (.72, room + .3), (.76, room + .34), (.6, room + .34)), RED, 16, smooth=False)
    for k in range(8):
        turn = 2 * math.pi * (k + .5) / 8
        c, s = math.cos(turn), math.sin(turn)
        g.beam((c * .66, s * .66, room + .32), (c * .66, s * .66, room + 1.32), .035, IRON)
        d = 2 * math.pi * (k + 1.5) / 8
        for h in (.36, .84, 1.3):
            g.beam((c * .66, s * .66, room + h), (math.cos(d) * .66, math.sin(d) * .66, room + h), .02, IRON)
    # The lens: stacked rings of glass around the flame.
    g.lathe(((.12, room + .34), (.2, room + .42), (.12, room + .5)), BRASS, 16)
    for i in range(7):
        h = room + .54 + i * .085
        r = .3 * math.sin(math.pi * (i + 1) / 8) + .1
        g.lathe(((r * .82, h), (r, h + .04), (r * .82, h + .08)), rgb(0xfff0c0), 20, glow=1)
    roof = room + 1.34
    g.lathe(((.6, roof - .02), (.86, roof), (.88, roof + .05), (.82, roof + .1), (.7, roof + .32), (.48, roof + .52), (.2, roof + .66), (.1, roof + .7)), RED, 16, smooth=False)
    g.lathe(((.1, roof + .68), (.13, roof + .74), (.13, roof + .86), (.06, roof + .92), (.03, roof + 1.0), (.0, roof + 1.5)), IRON, 12)
    g.box((0, 0, roof + 1.28), (.5, .03, .03), IRON, 0, .7)
    g.box((.17, .15, roof + 1.28), (.16, .03, .14), IRON, 0, .7)
    g.frame = old
    return Vector((x, y, z + room + .84))


def roof(g, w, d, rise, z, color, seed, over=.16):
    """Two slopes of single tiles with a ridge."""
    rnd = random.Random(seed)
    slope = math.atan2(rise, w / 2)
    length = math.hypot(rise, w / 2) + over
    rows, cols = max(4, int(length / .2)), max(5, int((d + over * 2) / .24))
    for side in (-1, 1):
        for i in range(rows):
            t = (i + .5) / rows
            for k in range(cols):
                y = -d / 2 - over + (d + over * 2) * (k + .5 + (i % 2) * .25 - .12) / cols
                x = side * (w / 2 + math.cos(slope) * over - math.cos(slope) * t * length)
                h = z - math.sin(slope) * over + math.sin(slope) * t * length + .05
                g.box((x, y, h), (length / rows * 1.3, (d + over * 2) / cols * .95, .05),
                      shade(color, rnd.uniform(.72, 1.15)), 0, tilt=(0, side * (slope - .07)), open_below=True)
    for k in range(cols // 2 + 1):
        g.box((0, -d / 2 - over + (d + over * 2) * k / (cols // 2), z + rise + .08), (.17, .5, .1), shade(color, .8), .03)


def house(g, x, y, z, turn, w, d, h, wall, top, seed, chimney=True, lit=.8):
    rnd = random.Random(seed)
    old = g.frame
    g.frame = old @ at(x, y, z, turn)
    g.box((0, 0, -.35), (w + .16, d + .16, 1.0), shade(STONE, .95), .04)
    g.box((0, 0, h / 2 + .1), (w, d, h), wall, .02)
    rise = w * .5
    # The gable: a wedge made of boards.
    n = 7
    for i in range(n):
        a = i / n
        g.box((0, 0, h + .1 + rise * (a + .5 / n)), (w * (1 - a - .5 / n), d - .02, rise / n), shade(wall, .97), .004)
    roof(g, w, d, rise, h + .1, top, seed)
    beam = shade(OLD_WOOD, .8)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((sx * w / 2, sy * d / 2, h / 2 + .1), (.1, .1, h), beam, .012)
    for sy in (-1, 1):
        g.box((0, sy * d / 2, h + .08), (w, .08, .09), beam, .012)
        g.box((0, sy * d / 2, h * .54), (w, .05, .07), beam, .01)
    for sx in (-1, 1):
        g.box((sx * w / 2, 0, h + .04), (.08, d, .09), beam, .012)
    count = max(1, int(d / .85))
    for floor in range(max(1, int(h / 1.0))):
        for k in range(count):
            for side, face in ((1, 0), (-1, math.pi)):
                yy = (k + .5) / count * d - d / 2
                window(g, side * (w / 2 + .01), yy, .75 + floor * 1.0, face, lit=1 if rnd.random() < lit else 0)
        if floor:
            window(g, 0, -d / 2 - .01, .75 + floor, -math.pi / 2, lit=1)
    window(g, 0, -d / 2 - .01, h + .1 + rise * .3, -math.pi / 2, .26, .32, 1)
    g.box((0, -d / 2 - .02, .55), (.44, .1, .92), beam, .02)
    g.box((0, -d / 2 - .06, .52), (.34, .08, .84), rnd.choice((rgb(0x34606a), rgb(0x8a3b30), rgb(0x3d5a3f))), .015)
    g.box((0, -d / 2 - .22, .04), (.6, .36, .14), shade(STONE, 1.1), .02)
    if chimney:
        cx, cy = w * .22, d * .22
        g.box((cx, cy, h + rise * .75), (.32, .32, rise * 1.35), rgb(0x8b5a4a), .02)
        g.box((cx, cy, h + rise * 1.44), (.42, .42, .1), shade(STONE, .9), .02)
        g.beam((cx, cy, h + rise * 1.45), (cx, cy, h + rise * 1.7), .08, CLAY, .07, 8)
    g.frame = old


def pine(g, x, y, z, size, seed):
    rnd = random.Random(seed)
    old = g.frame
    g.frame = old @ at(x, y, z, rnd.uniform(0, 6), size)
    g.beam((0, 0, -.3), (rnd.uniform(-.06, .06), 0, 1.0), .09, OLD_WOOD, .05, 7)
    layers = 5
    for i in range(layers):
        t = i / layers
        r = .72 * (1 - t) ** .85 + .1
        base = .35 + t * 1.75
        sides = 11
        ring = []
        green = blend(rgb(0x2f5a4a), rgb(0x5f8a5a), t * .8)
        for k in range(sides * 2):
            a = math.pi * k / sides + i * .4
            rr = r * (1 if k % 2 else .74) * rnd.uniform(.92, 1.08)
            ring.append((math.cos(a) * rr, math.sin(a) * rr, base - (.12 if k % 2 else -.03)))
        import bmesh
        bm = bmesh.new()
        tip = bm.verts.new((0, 0, base + .62))
        low = bm.verts.new((0, 0, base + .08))
        vs = [bm.verts.new(p) for p in ring]
        for k in range(len(vs)):
            bm.faces.new((vs[k], vs[(k + 1) % len(vs)], tip))
            bm.faces.new((vs[(k + 1) % len(vs)], vs[k], low))
        g.add(bm, lambda f, c=green: shade(c, rnd.uniform(.82, 1.12)))
    g.frame = old


def lamp(g, x, y, z, turn=0):
    old = g.frame
    g.frame = old @ at(x, y, z, turn)
    g.lathe(((.1, 0), (.1, .08), (.05, .14), (.03, .3), (.03, 1.3)), IRON, 8, smooth=False)
    g.beam((0, 0, 1.25), (.24, 0, 1.36), .02, IRON)
    g.lathe(((.05, 1.02), (.085, 1.08), (.085, 1.22), (.04, 1.28)), WARM, 8, (.24, 0, 0), glow=1, smooth=False)
    g.lathe(((.11, 1.23), (.03, 1.34)), IRON, 8, (.24, 0, 0), smooth=False)
    g.frame = old


def barrel(g, x, y, z, size=.2):
    g.lathe([(size * r, size * h) for r, h in ((.8, 0), (1, .6), (1.06, 1.15), (1, 1.7), (.8, 2.3))], WOOD, 12, (x, y, z))
    for h in (.5, 1.75):
        g.lathe([(size * 1.04, size * h), (size * 1.07, size * (h + .14)), (size * 1.0, size * (h + .28))], IRON, 12, (x, y, z), smooth=False)


def crate(g, x, y, z, s, turn):
    g.box((x, y, z + s / 2), (s, s, s), WOOD, .015, turn)
    old = g.frame
    g.frame = old @ at(x, y, z, turn)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((sx * s / 2, sy * s / 2, s / 2), (.05, .05, s * 1.02), OLD_WOOD, .008)
    for h in (.03, s - .03):
        for sy in (-1, 1):
            g.box((0, sy * s / 2, h), (s, .05, .05), OLD_WOOD, .008)
            g.box((sy * s / 2, 0, h), (.05, s, .05), OLD_WOOD, .008)
    g.frame = old


def pier(g, a, b, width, z, seed):
    rnd = random.Random(seed)
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    side = Vector((-d.y, d.x))
    turn = math.atan2(d.y, d.x)
    n = int((b - a).length / .2)
    for i in range(n):
        p = a + d * ((i + .5) * (b - a).length / n)
        g.box((p.x, p.y, z + rnd.uniform(-.015, .015)), (.185, width * rnd.uniform(.97, 1.05), .07),
              shade(WOOD, rnd.uniform(.72, 1.12)), .012, turn + rnd.uniform(-.02, .02))
    for s in (-1, 1):
        p, q = a + side * s * width * .4, b + side * s * width * .4
        g.beam((*p, z - .1), (*q, z - .1), .06, OLD_WOOD)
        for i in range(int((b - a).length / 1.3) + 1):
            p = a + d * min(i * 1.3 + .1, (b - a).length - .1) + side * s * width * .5
            top = z + rnd.choice((.12, .45, .5))
            g.beam((*p, z - 2.2), (p.x + rnd.uniform(-.03, .03), p.y, top), .085, OLD_WOOD, .075, 8)
            g.beam((*p, top - .12), (*p, top - .04), .098, shade(CLOTH, .7), sides=8)


def hull(g, length, beam, depth, sheer, color, trim, deck, stern=.72):
    """A carved hull along +X. Stations are widest a little behind the middle."""
    n, m = 18, 8
    left = []
    for i in range(n + 1):
        t = i / n
        x = (t - .5) * length
        if t < .45:
            wide = stern + (1 - stern) * math.sin(t / .45 * math.pi / 2)
        else:
            wide = max(0, 1 - ((t - .45) / .55) ** 2.3)
        rail = sheer * (2.1 * (t - .42) ** 2) + depth * .42
        keel = -depth * .58 + max(0, t - .75) ** 2 * depth * 5
        row = []
        for k in range(m + 1):
            u = k / m
            curve = math.sin(u * math.pi / 2) ** .62
            rake = max(0, t - .7) * u * length * .16
            row.append(Vector((x + rake, beam / 2 * wide * curve, keel + (rail - keel) * u)))
        left.append(row)
    rows = [[Vector((p.x, -p.y, p.z)) for p in row[::-1]] + row[1:] for row in left]
    import bmesh
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in row] for row in rows]
    count = len(rows[0])
    for a, b in zip(vs, vs[1:]):
        for k in range(count - 1):
            bm.faces.new((a[k], b[k], b[k + 1], a[k + 1]))
    bm.faces.new(vs[0])
    bands = [shade(RED, .75)] * 3 + [color] * 3 + [trim, color]
    order = {}

    def tone(face):
        # Faces run along the ribs, so stripes follow the sheer of the rail.
        i = order.setdefault('n', 0)
        order['n'] += 1
        k = i % (count - 1)
        k = k - m if k >= m else m - 1 - k
        return bands[k] if i < n * (count - 1) else shade(color, .9)
    g.add(bm, tone, smooth=True)
    deck_line = [row[-2] if len(row) > 2 else row[-1] for row in left]
    bm = bmesh.new()
    a = [bm.verts.new((p.x, p.y * .97, p.z)) for p in deck_line]
    b = [bm.verts.new((p.x, -p.y * .97, p.z)) for p in deck_line]
    for i in range(n):
        bm.faces.new((b[i], b[i + 1], a[i + 1], a[i]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.002)
    g.add(bm, deck)
    for s in (-1, 1):
        for i in range(n):
            p, q = left[i][-1], left[i + 1][-1]
            g.beam((p.x, p.y * s, p.z + .015), (q.x, q.y * s, q.z + .015), length * .009, OLD_WOOD)
    p = left[0][-1]
    g.beam((p.x, -p.y, p.z + .015), (p.x, p.y, p.z + .015), length * .009, OLD_WOOD)
    return lambda t: left[min(n, int(t * n))][-1]


def sail(g, a, b, c, d, belly, color=CLOTH, seams=5):
    """A curved cloth with corners a, b (low), c, d (high)."""
    a, b, c, d = map(Vector, (a, b, c, d))
    rows = []
    n = 9
    for i in range(n + 1):
        v = i / n
        row = []
        for k in range(n + 1):
            u = k / n
            p = (a.lerp(b, u)).lerp(d.lerp(c, u), v)
            p.y += belly * math.sin(math.pi * min(1, u * 1.06)) * math.sin(math.pi * (v * .86 + .08))
            row.append(p)
        rows.append(row)
    g.sheet(rows, lambda f: shade(color, .93 + .1 * math.sin(f.calc_center_median().z * 14)), .02)


def ropes(g, pairs, width=.011):
    for a, b in pairs:
        g.beam(a, b, width, rgb(0x40352f), sides=4)


def lantern(g, p, size=1):
    x, y, z = p
    s = size
    g.lathe(((.035 * s, 0), (.055 * s, .04 * s), (.055 * s, .13 * s), (.03 * s, .17 * s)), WARM, 8, p, 1, False)
    g.lathe(((.075 * s, .13 * s), (.02 * s, .21 * s)), IRON, 8, p, smooth=False)


def cutter(g):
    rail = hull(g, 2.5, .92, .74, .5, rgb(0x2f6270), rgb(0xe3d6bf), WOOD)
    mast = (.18, 0)
    g.beam((*mast, .1), (.1, 0, 2.75), .045, WOOD, .025, 8)
    g.beam((1.2, 0, .5), (1.85, 0, .68), .032, WOOD, .018)
    g.beam((.14, 0, .62), (-1.2, .1, .72), .026, WOOD)
    g.beam((.14, 0, 1.75), (-.72, .1, 2.45), .022, WOOD)
    sail(g, (.08, 0, .68), (-1.16, .1, .76), (-.72, .1, 2.38), (.08, 0, 1.76), .2, rgb(0xb5533c))
    sail(g, (1.78, 0, .72), (.36, .06, .66), (.2, 0, 2.3), (.24, 0, 2.34), .16, CLOTH)
    ropes(g, (((.1, 0, 2.7), (1.82, 0, .68)), ((.12, 0, 2.3), (.1, .42, .36)), ((.12, 0, 2.3), (.1, -.42, .36)), ((.1, 0, 2.7), (-.72, .1, 2.45)), ((-1.2, .1, .72), (-1.15, 0, .5))))
    g.box((-.55, 0, .43), (.62, .5, .3), rgb(0xe3d6bf), .03)
    g.box((-.55, 0, .6), (.7, .58, .05), RED, .02)
    window(g, -.23, 0, .44, 0, .2, .13)
    for s in (1, -1):
        window(g, -.55, .26 * s, .44, s * math.pi / 2, .16, .12)
    lantern(g, (-1.18, 0, .72))
    lantern(g, (.62, .0, .52), .8)
    barrel(g, .5, .16, .27, .07)


def trawler(g):
    hull(g, 2.9, 1.08, .95, .62, rgb(0x374052), rgb(0xc8a04c), OLD_WOOD, .8)
    g.box((-.35, 0, .66), (.82, .66, .56), rgb(0xe9e1d2), .03)
    g.box((-.35, 0, .97), (.94, .78, .06), rgb(0x34606a), .02)
    g.box((-.22, 0, 1.14), (.46, .5, .3), rgb(0xe9e1d2), .025)
    g.box((-.22, 0, 1.32), (.58, .62, .05), rgb(0x34606a), .02)
    for y in (-.15, .15):
        window(g, .02, y, 1.16, 0, .18, .16)
    for s in (1, -1):
        for x in (-.55, -.18):
            window(g, x, .34 * s, .74, s * math.pi / 2, .18, .16)
    g.lathe(((.12, 1.0), (.12, 1.75), (.14, 1.77), (.14, 1.83), (.09, 1.83)), IRON, 14, (-.62, 0, 0))
    g.lathe(((.125, 1.42), (.125, 1.6)), RED, 14, (-.62, 0, 0))
    g.beam((.72, 0, .3), (.68, 0, 2.1), .04, WOOD, .025, 8)
    g.beam((.7, 0, .75), (1.35, 0, 1.6), .028, WOOD)
    g.beam((.7, 0, .75), (.02, .35, 1.75), .022, WOOD)
    g.beam((-1.2, 0, .5), (-1.22, 0, 1.6), .03, WOOD, .02, 8)
    ropes(g, (((.68, 0, 2.05), (1.5, 0, .82)), ((.68, 0, 2.05), (1.35, 0, 1.6)), ((.68, 0, 2.05), (-1.22, 0, 1.58)), ((.68, 0, 1.9), (.6, .5, .5)), ((.68, 0, 1.9), (.6, -.5, .5))))
    lantern(g, (.68, 0, 2.08))
    lantern(g, (-1.22, 0, 1.58), .9)
    crate(g, .95, .12, .38, .2, .3)
    crate(g, .92, -.18, .38, .17, .9)
    barrel(g, .45, .3, .38, .08)
    for i in range(6):
        s = 1 if i % 2 else -1
        x = -.9 + (i // 2) * .75
        g.lathe(((.05, -.04), (.1, -.03), (.1, .03), (.05, .04)), CLOTH, 10, (x, s * .5, .3))


def brig(g):
    hull(g, 4.0, 1.25, 1.2, .9, rgb(0x7a4a33), rgb(0xd8b25c), WOOD, .82)
    g.box((-1.45, 0, .82), (.85, .86, .42), rgb(0x7a4a33), .04)
    g.box((-1.45, 0, 1.05), (.92, .94, .06), rgb(0xd8b25c), .02)
    for y in (-.24, 0, .24):
        window(g, -1.9, y, .84, math.pi, .16, .18, frame=BRASS)
    for s in (1, -1):
        for x in (-1.62, -1.28):
            window(g, x, .44 * s, .84, s * math.pi / 2, .15, .16, frame=BRASS)
    for x, height in ((.75, 3.5), (-.65, 3.8)):
        g.beam((x, 0, .2), (x - .08, 0, height), .06, WOOD, .03, 8)
        for low, wide in ((.95, 1.02), (1.85, .84), (2.62, .62)):
            if low + .7 > height:
                continue
            g.beam((x, -wide, low + .78), (x, wide, low + .78), .026, WOOD)
            rows = []
            for i in range(9):
                v = i / 8
                w = wide * (1.02 - v * .14)
                rows.append([(x + .06 + .3 * math.sin(math.pi * k / 8) * math.sin(math.pi * (v * .8 + .1)), w * (k / 4 - 1), low + .78 * v) for k in range(9)])
            g.sheet(rows, lambda f: shade(CLOTH, .92 + .1 * math.sin(f.calc_center_median().y * 12)), .02)
        for s in (-1, 1):
            for dx in (-.16, .0, .16):
                ropes(g, (((x + dx, s * .58, .62), (x - .05, 0, height * .75)),))
        g.beam((x - .08, 0, height), (x - .08, 0, height + .12), .012, IRON)
        g.sheet([[(x - .08 - .5 * u / 6, .05 * math.sin(u), height + .1 + v * .1 * (1 - u / 7)) for u in range(7)] for v in range(2)], RED, .01)
    g.beam((1.9, 0, .95), (2.85, 0, 1.35), .042, WOOD, .02, 8)
    sail(g, (2.7, 0, 1.36), (1.1, .1, 1.05), (.76, 0, 3.0), (.8, 0, 3.05), .2, CLOTH)
    ropes(g, (((2.8, 0, 1.34), (.7, 0, 3.4)), ((.7, 0, 3.4), (-.72, 0, 3.7)), ((-.72, 0, 3.7), (-1.9, 0, 1.2))))
    lantern(g, (-1.92, 0, 1.12), 1.4)
    lantern(g, (1.0, 0, .75), 1)


def rowboat(g, x, y, z, turn, color):
    old = g.frame
    g.frame = old @ at(x, y, z, turn)
    hull(g, 1.05, .46, .3, .18, color, CLOTH, WOOD, .6)
    for t in (-.2, .12):
        g.box((t, 0, .1), (.1, .4, .03), WOOD, .008)
    g.beam((-.3, .1, .12), (.4, .2, .16), .014, WOOD)
    g.frame = old


def reef(g, seed, size, height):
    rnd = random.Random(seed)
    main = shade(DARK_STONE, rnd.uniform(.95, 1.15))
    g.rock((0, 0, height * .12), (size * .62, size * .5, height), main, seed, 24, .06)
    for i in range(6):
        a = i * 1.05 + rnd.uniform(-.3, .3)
        s = rnd.uniform(.28, .5) * size
        r = size * rnd.uniform(.45, .72)
        g.rock((math.cos(a) * r, math.sin(a) * r, height * rnd.uniform(-.05, .08)),
               (s, s * rnd.uniform(.7, 1), height * rnd.uniform(.3, .7)), shade(main, rnd.uniform(.85, 1.12)), seed * 31 + i, 20, .045)


def ground(x, y):
    """Height of the grass. The bay is open to the north, the town lies in the east."""
    n = noise.noise(Vector((x * .16, y * .16, 3))) * 1.6
    head = 1 - math.hypot((x + 13.5) / 6.6, (y + 5.5) / 5.4) + n * .12
    land = max(-1, min(1, (x - 15.2 - .035 * (y - 3) ** 2 * .5 + n) / 9))
    a = 3.5 * min(1, max(-.6, head * 2.4))
    b = 1.25 * min(1, max(-1, land * 6)) + max(0, land) * 5.2
    return max(a, b)


def coast(g):
    import bmesh
    rnd = random.Random(9)
    bm = bmesh.new()
    step = .5
    x0, x1, y0, y1 = -30, 34, -17, 24
    cols, rows = int((x1 - x0) / step), int((y1 - y0) / step)
    grid = [[None] * (cols + 1) for _ in range(rows + 1)]
    for j in range(rows + 1):
        for i in range(cols + 1):
            x = x0 + i * step + rnd.uniform(-.14, .14)
            y = y0 + j * step + rnd.uniform(-.14, .14)
            z = ground(x, y)
            z += noise.noise(Vector((x * .7, y * .7, 0))) * .22 * max(0, min(1, z))
            grid[j][i] = bm.verts.new((x, y, max(z, -1.2)))
    for j in range(rows):
        for i in range(cols):
            q = (grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i])
            if max(v.co.z for v in q) > -.9:
                bm.faces.new((q[0], q[1], q[2]))
                bm.faces.new((q[0], q[2], q[3]))
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bm.normal_update()

    def tone(face):
        c = face.calc_center_median()
        green = blend(GRASS, rgb(0x8a8f56), .5 + .5 * noise.noise(c * .35))
        if c.z < .55:
            green = rgb(0xa08f6d)
        path = min(math.hypot((c.x + 13.2) / 1.2, (c.y + 8.4) / 2.6), 9)
        if path < 1:
            green = blend(rgb(0xa9926c), green, max(0, path * 2 - 1))
        if face.normal.z < .8:
            green = blend(STONE, green, max(0, (face.normal.z - .6) * 5))
        return shade(green, rnd.uniform(.9, 1.08))
    g.add(bm, tone)
    # Chiseled stones hide the steep edge of the grass.
    seen = []
    tries = 0
    while tries < 26000:
        tries += 1
        x, y = rnd.uniform(-22, 32), rnd.uniform(-15, 23)
        z = ground(x, y)
        if not -.3 < z < 3.1:
            continue
        dx, dy = ground(x + .3, y) - z, ground(x, y + .3) - z
        steep = math.hypot(dx, dy) / .3
        if steep < .65:
            continue
        size = rnd.uniform(.4, 1.15)
        if any((x - a) ** 2 + (y - b) ** 2 < ((size + c) * .52) ** 2 for a, b, c in seen):
            continue
        seen.append((x, y, size))
        g.rock((x, y, z - size * .15), (size, size * rnd.uniform(.7, 1), size * rnd.uniform(.8, 1.35)),
               shade(blend(STONE, DARK_STONE, rnd.random()), rnd.uniform(.9, 1.1)), tries, 18, .05, .7, GRASS if z > 1.6 else None)
    print('coast stones', len(seen))
    for i in range(170):
        x, y = rnd.uniform(-20, 32), rnd.uniform(-15, 22)
        z = ground(x, y)
        if z < 1.2:
            continue
        for k in range(5):
            a = rnd.uniform(0, 6.28)
            g.beam((x + math.cos(a) * .05, y + math.sin(a) * .05, z - .05), (x + math.cos(a) * .22, y + math.sin(a) * .22, z + rnd.uniform(.2, .36)), .035, shade(GRASS, rnd.uniform(.9, 1.4)), .002, 4)


def town(g):
    head = ground(-13.5, -5)
    lens = lighthouse(g, -13.5, -5, head)
    house(g, -9.9, -6.6, ground(-9.9, -6.6) - .05, -.25, 1.7, 2.2, 1.35, WALL, SLATE, 3)
    for i in range(9):
        a = -2.75 + i * .34
        x, y = -13.5 + math.cos(a) * 5.0, -5.5 + math.sin(a) * 4.0
        g.box((x, y, ground(x, y) + .2), (.07, .07, .7), OLD_WOOD, .012, a)
    rnd = random.Random(12)
    walls = [rgb(c) for c in (0xe9dcc0, 0xc98d5f, 0xd9cdb8, 0x9fb0a8, 0xd8b98c, 0xc7a6a0)]
    spots = [
        (18.6, -3.6, 2.0, 2.5, 2.2), (18.4, 0.2, 1.9, 2.1, 1.4), (18.7, 3.6, 2.1, 2.7, 2.3), (18.9, 7.4, 1.8, 2.2, 1.4),
        (21.7, -1.6, 2.0, 2.3, 1.5), (21.9, 2.3, 2.2, 2.6, 2.3), (21.8, 6.0, 1.9, 2.2, 1.4), (22.2, 9.6, 2.0, 2.3, 2.2),
        (24.9, 0.6, 2.0, 2.2, 1.4), (25.0, 4.4, 2.1, 2.5, 2.2), (25.2, 8.0, 1.9, 2.1, 1.4), (28.0, 2.6, 2.0, 2.3, 1.5), (28.2, 6.6, 2.2, 2.5, 1.5)
    ]
    for i, (x, y, w, d, h) in enumerate(spots):
        base = max(ground(x - .9, y), 1.2) + .1
        turn = -math.pi / 2 + rnd.uniform(-.22, .22) if i % 3 else rnd.uniform(-.25, .1)
        house(g, x, y, base, turn, w, d, h, walls[i % len(walls)], CLAY if i % 2 else SLATE, 20 + i, i % 4 != 1)
    # The chapel on the hill.
    x, y = 25.6, 12.2
    base = ground(x, y)
    house(g, x, y, base, -1.2, 2.0, 3.0, 1.7, WALL, SLATE, 77, False)
    g.box((x - 1.9, y - .75, base + 1.8), (1.1, 1.1, 4.2), WALL, .03, -1.2)
    for a in range(4):
        turn = -1.2 + a * math.pi / 2
        window(g, x - 1.9 + math.cos(turn) * .56, y - .75 + math.sin(turn) * .56, base + 3.2, turn, .3, .5)
    g.lathe(((.86, base + 3.88), (.8, base + 3.98), (0, base + 6.0)), SLATE, 4, (x - 1.9, y - .75, 0), smooth=False)
    # The quay and its piers.
    for i in range(26):
        y = -5.2 + i * .62
        for row in range(3):
            g.box((16.3 + row * .02, y + (row % 2) * .3, .75 - row * .5), (.9, .6, .48), shade(STONE, rnd.uniform(.85, 1.12)), .035)
    for i in range(16 * 3):
        g.box((16.9 + (i % 3) * .5, -5.2 + (i // 3) * 1.02, 1.02), (.48, 1.0, .1), shade(STONE, rnd.uniform(.95, 1.2)), .025)
    pier(g, (16.2, -2.6), (11.2, -2.6), 1.15, .72, 1)
    pier(g, (16.2, 2.2), (10.2, 2.2), 1.15, .72, 2)
    pier(g, (16.2, 7.0), (11.6, 7.0), 1.15, .72, 3)
    for y in (-4.6, -.8, 4.2, 8.8):
        lamp(g, 16.6, y, 1.06, math.pi)
    for x, y in ((11.4, -2.15), (10.4, 2.65), (11.8, 7.45), (13.8, 2.65)):
        lamp(g, x, y, .75, -math.pi / 2)
    for i in range(16):
        x, y = rnd.uniform(16.8, 17.5), rnd.uniform(-4.8, 9.4)
        if rnd.random() < .5:
            barrel(g, x, y, 1.05, rnd.uniform(.15, .2))
        else:
            crate(g, x, y, 1.05, rnd.uniform(.3, .46), rnd.uniform(0, 1.5))
    for x, y in ((15.2, -2.3), (14.7, 2.55), (15.0, 6.75), (12.2, 2.0)):
        crate(g, x, y, .75, .34, .4)
        barrel(g, x + .4, y + .05, .75, .15)
    rowboat(g, 14.2, -1.5, .06, .1, rgb(0x34606a))
    rowboat(g, 13.4, 3.4, .06, 3.0, rgb(0x8a3b30))
    rowboat(g, 14.4, 5.8, .06, .2, rgb(0x6d7f4d))
    # Trees keep clear of the houses.
    taken = [(a, b, 1.9) for a, b, *_ in spots] + [(-13.5, -5, 3.0), (-9.9, -6.6, 2.0), (25.0, 12, 3.2), (-13.2, -9, 1.5)]
    count = 0
    for i in range(3000):
        x, y = rnd.uniform(-20, 33), rnd.uniform(-14, 22)
        z = ground(x, y)
        near = 1.0 if z > 3 else 1.5
        if z < 1.5 or x < 18 and x > -8 and rnd.random() < .7 or any((x - a) ** 2 + (y - b) ** 2 < c * c for a, b, c in taken):
            continue
        if x < 17 and y > -6 and rnd.random() < .8:
            continue
        taken.append((x, y, near))
        pine(g, x, y, z - .1, rnd.uniform(.8, 1.45), i)
        count += 1
        if count > 84:
            break
    print('trees', count)
    return lens


SHIPS = {'cutter': cutter, 'trawler': trawler, 'brig': brig}
REEFS = {'reef1': (5, 1.5, 2.0), 'reef2': (8, 1.1, 1.3), 'reef3': (13, 1.9, 2.8), 'reef4': (21, 1.3, 1.7)}
