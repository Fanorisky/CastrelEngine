"""Paints everything that stands, grows or flies."""
import sys
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

import brush
from world import mix, noise, rgb, smooth

out = Path(sys.argv[1])


def grid(h, w):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    return x, y


def limbs(h, w, start, angle, long, wide, rand, depth=0, found=None):
    """Branches as (x, y, x2, y2, width) and the places of their tips."""
    found = found if found is not None else ([], [])
    x, y = start
    for _ in range(3):
        x2, y2 = x + np.cos(angle) * long / 3, y - np.sin(angle) * long / 3
        found[0].append((x, y, x2, y2, wide))
        x, y, wide = x2, y2, wide * .88
        angle += rand.normal(0, .12)
    if depth >= 4:
        found[1].append((x, y))
        return found
    for side in (-1, 1) if depth else (-1, .15, 1):
        limbs(h, w, (x, y), angle + side * rand.uniform(.35, .62), long * rand.uniform(.68, .82), wide * .66, rand, depth + 1, found)
    if depth > 1:
        found[1].append((x, y))
    return found


def tree(kind):
    h, w = 512, 512
    rand = np.random.default_rng(12)
    lines, tips = limbs(h, w, (w / 2 + 14, h - 4), 1.58, 128, 32, rand)
    mask, g, angle = np.zeros((h, w), np.float32), np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32)
    x, y = grid(h, w)
    if kind != 'leaves':
        for x0, y0, x1, y1, wide in lines:
            dx, dy = x1 - x0, y1 - y0
            t = np.clip(((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy), 0, 1)
            off = ((x - x0) * dy - (y - y0) * dx) / np.hypot(dx, dy)
            d = np.hypot(x - x0 - t * dx, y - y0 - t * dy) / max(wide / 2, 1.8)
            inside = d < 1
            c = mix(rgb(0x4a3340), rgb(0xb98a62), smooth(-.7, .9, -off / max(wide / 2, 1.8)))
            g[inside], mask[inside] = c[inside], 1
            angle[inside] = np.arctan2(-dy, dx)
        color, cover = brush.paint(g, mask, angle, ((22, 8, 3), (12, 4, 3), (8, 3, 2)), jitter=.04)
        brush.save(out / 'trunk.png', color, cover)
        return
    order = sorted(tips, key=lambda p: p[1])
    for k in range(230):
        cx, cy = order[rand.integers(len(order))]
        cx, cy = cx + rand.normal(0, 17), cy + rand.normal(0, 13)
        r = rand.uniform(13, 30)
        d = np.hypot(x - cx, (y - cy) * 1.15) / r
        inside = d < 1 + (rough[:h, :w]) * .7
        high = np.clip((330 - cy) / 260, 0, 1)
        shade = np.clip(.3 + high * .3 - (y - cy) / r * .3 + (x - cx) / r * .2, 0, 1)
        c = mix(rgb(0xc25a86), rgb(0xffd9dc), smooth(.1, .85, shade))
        c = mix(c, rgb(0xfff6dc), smooth(.75, 1, shade) * .7)
        g[inside], mask[inside] = c[inside], 1
    color, cover = brush.paint(g, mask, noise(h, w, 90, 3) * 6, ((20, 10, 3), (12, 7, 3), (7, 4, 2.4)), jitter=.05)
    brush.save(out / 'leaves.png', color, cover)


rough = noise(512, 512, 12, 70, 2) - .5


def tufts(_):
    """Eight clumps of grass in a row. The game gives them their colors: red is light, green is height."""
    size, count, scale = 64, 8, 4
    rand = np.random.default_rng(4)
    sheet = Image.new('RGBA', (size * count * scale, size * scale))
    for k in range(count):
        cell = Image.new('RGBA', (size * scale, size * scale), (0, 0, 0, 0))
        draw = ImageDraw.Draw(cell)
        for i in range(17):
            root = size * (.5 + rand.normal(0, .13))
            tall = size * rand.uniform(.45, .97) * (1 - abs(root / size - .5) * 1.1)
            lean = (root / size - .5) * 60 + rand.normal(0, 9)
            wide = rand.uniform(2.6, 4.6)
            tone = int(rand.uniform(70, 235))
            steps = 14
            left, right = [], []
            for s in range(steps + 1):
                t = s / steps
                px, py = root + lean * t * t, size - tall * t
                half = wide / 2 * (1 - t ** 1.7) + .12
                left.append(((px - half) * scale, py * scale))
                right.append(((px + half) * scale, py * scale))
            draw.polygon(left + right[::-1], fill=(tone, 0, 0, 255))
        sheet.paste(cell, (k * size * scale, 0))
    small = np.asarray(sheet.resize((size * count, size), Image.LANCZOS)).copy()
    alpha = small[..., 3:4] / 255
    red = np.where(alpha > .02, small[..., :1] / np.maximum(alpha, .02), 128)
    small[..., 0] = np.clip(red[..., 0], 0, 255)
    small[..., 1] = np.linspace(255, 0, size)[:, None]
    Image.fromarray(small).save(out / 'tufts.png', optimize=True)


def flowers(_):
    """Eight flowers with stems, painted large."""
    size, up, count = 64, 3, 8
    kinds = ((0xe2433f, 0xff9a6b, 0x3a1f2a, 5), (0xffffff, 0xfff1c9, 0xf0b429, 11), (0xf2a51f, 0xffe07a, 0x8a4a1c, 9), (0x7a5fd0, 0xc9b8ff, 0xffe07a, 6),
             (0xe86aa6, 0xffd0e2, 0xffe9a0, 6), (0x3f77d8, 0xa9d0ff, 0xfff3c0, 5), (0xff7f50, 0xffd2a0, 0x6b2a2a, 8), (0xfff2a8, 0xffffff, 0xe0912a, 6))
    row = Image.new('RGBA', (size * count, size))
    large = Image.new('RGBA', (size * up * count, size * up))
    n = size * up
    x, y = grid(n, n)
    rand = np.random.default_rng(8)
    for k, (dark, light, heart, petals) in enumerate(kinds):
        g, mask, angle = np.zeros((n, n, 3), np.float32), np.zeros((n, n), np.float32), np.zeros((n, n), np.float32) + 1.5
        bend = rand.uniform(-10, 10)
        cx, cy, r = n / 2 + bend, n * .3, n * rand.uniform(.2, .27)
        t = (n - y) / (n - cy)
        stem = (np.abs(x - n / 2 - bend * t * t) < 3.4) & (y > cy)
        leaf = np.hypot((x - n / 2 - 17 + (n * .8 - y) * -.4) / 24, (y - n * .78 + (x - n / 2) * .5) / 6.5) < 1
        for part, tone in ((stem, 0x4f8a3f), (leaf, 0x79b552)):
            g[part], mask[part] = rgb(tone), 1
        a, d = np.arctan2(y - cy, (x - cx)), np.hypot(x - cx, (y - cy) * 1.18)
        for ring, spin in ((1, 0), (.68, .5)):
            wave = np.abs(np.cos((a * petals + spin * 2 * np.pi) / 2))
            inside = d < r * ring * (.45 + .6 * wave ** .55)
            shade = np.clip(d / r * .8 + (cy - y) / r * .3 + (ring < 1) * .15, 0, 1)
            c = mix(rgb(dark), rgb(light), shade)
            g[inside], mask[inside], angle[inside] = c[inside], 1, (-a)[inside]
        inside = d < r * .24
        g[inside] = mix(rgb(heart), rgb(heart) * .6, smooth(-5, 9, y - cy))[inside]
        color, cover = brush.paint(g, mask, angle, ((22, 9, 3), (13, 5, 3), (8, 3, 3)), jitter=.045, seed=k)
        rgba = np.dstack((color * 255, cover * 255)).astype(np.uint8)
        im = Image.fromarray(rgba).convert('RGBa').resize((size, size), Image.LANCZOS).convert('RGBA')
        row.paste(im, (k * size, 0))
        large.paste(Image.fromarray(rgba), (k * n, 0))
    row.save(out / 'flowers.png', optimize=True)
    large.quantize(256, method=2, dither=0).save(out / 'buds.png', optimize=True)


def bramble(_):
    h, w = 256, 384
    x, y = grid(h, w)
    rand = np.random.default_rng(23)
    g, mask, angle = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32), np.zeros((h, w), np.float32)
    for k in range(17):
        a, b = rand.uniform(24, w - 120), rand.uniform(90, 200)
        b = min(b, w - 28 - a)
        top = rand.uniform(.35, .95) * h * (1 - abs((a + b / 2) / w - .5) * 1.1)
        t = np.linspace(0, 1, 90)
        px, py = a + b * t + 9 * np.sin(t * 9 + k), h - 2 - top * np.sin(np.pi * t) ** .8
        wide = rand.uniform(4.5, 8)
        tone = mix(rgb(0x3b2140), rgb(0x8a4a63), rand.random())
        for i in range(89):
            dx, dy = px[i + 1] - px[i], py[i + 1] - py[i]
            box = (slice(max(int(py[i] - 26), 0), int(py[i] + 26)), slice(max(int(px[i] - 26), 0), int(px[i] + 26)))
            bx, by = x[box] - px[i], y[box] - py[i]
            d = np.hypot(bx, by)
            inside = d < wide
            shade = smooth(-.8, .9, -by / wide)
            g[box][inside] = (tone * .7 + shade[..., None] * rgb(0xc07a78) * .5)[inside]
            mask[box][inside], angle[box][inside] = 1, np.arctan2(-dy, dx)
            if i % 9 == 4:
                way = np.arctan2(dy, dx) + (np.pi / 2 if i % 2 else -np.pi / 2)
                along, side = bx * np.cos(way) + by * np.sin(way), -bx * np.sin(way) + by * np.cos(way)
                thorn = (along > 0) & (along < 21) & (np.abs(side) < 4.6 * (1 - along / 21))
                g[box][thorn] = mix(rgb(0x7a3348), rgb(0xffc9a4), np.clip(along / 20, 0, 1))[thorn]
                mask[box][thorn], angle[box][thorn] = 1, -way
    color, cover = brush.paint(g, mask, angle, ((16, 6, 3), (10, 4, 3), (6, 3, 4)), jitter=.05)
    brush.save(out / 'bramble.png', color, cover)


def mill(part):
    if part == 'tower':
        h, w = 512, 320
        x, y = grid(h, w)
        g, mask, angle = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32), np.zeros((h, w), np.float32)
        half = 62 + (y - 120) * .13
        body = (np.abs(x - 160) < half) & (y > 118)
        u = (x - 160) / half
        row = np.floor(y / 17)
        brick = ((np.arcsin(np.clip(u, -1, 1)) * 5 + (row % 2) * .5) % 1 < .07) | (y % 17 < 1.8)
        c = mix(rgb(0x9a7b86), rgb(0xfff0d2), smooth(-.9, .7, u + .15))
        c = c * (1 - brick * .16)[..., None] * (.96 + .08 * ((np.sin(row * 41 + np.floor(np.arcsin(np.clip(u, -1, 1)) * 5 + (row % 2) * .5) * 17) * 9) % 1))[..., None]
        g[body], mask[body] = c[body], 1
        cap = (np.hypot((x - 160) / 82, (y - 124) / 78) < 1) & (y < 128)
        c = mix(rgb(0x8a2f3a), rgb(0xf0805a), smooth(-.8, .7, u * .8 - (y - 90) / 90))
        g[cap], mask[cap], angle[cap] = c[cap], 1, np.arctan2(78 - (y - 46), x - 160)[cap] * .6
        for cx, cy, a, b, tone in ((160, 474, 27, 58, 0x5a3b34), (160, 250, 14, 20, 0x3f4a63), (176, 350, 13, 18, 0x3f4a63)):
            frame = (np.abs(x - cx) < a + 5) & (y > cy - b + 8) & (y < cy + b * .7 + 5) | (np.hypot((x - cx) / (a + 5), (y - cy + b - 12) / (a + 4)) < 1)
            hole = (np.abs(x - cx) < a) & (y > cy - b + 8) & (y < cy + b * .7) | (np.hypot((x - cx) / a, (y - cy + b - 12) / a) < 1)
            g[frame & body], angle[frame & body] = rgb(0xd9b58a), 1.57
            g[hole & body] = mix(rgb(tone), rgb(0xffd98a), smooth(cy + b, cy - b, y) * .35)[hole & body]
        color, cover = brush.paint(g, mask, angle, ((26, 10, 3), (15, 6, 3), (8, 3, 3.4)), jitter=.03)
        brush.save(out / 'mill.png', color, cover)
        return
    n = 448
    x, y = grid(n, n)
    g, mask, angle = np.zeros((n, n, 3), np.float32), np.zeros((n, n), np.float32), np.zeros((n, n), np.float32)
    for k in range(4):
        a = k * np.pi / 2 + .3
        along, side = (x - n / 2) * np.cos(a) + (y - n / 2) * np.sin(a), -(x - n / 2) * np.sin(a) + (y - n / 2) * np.cos(a)
        cloth = (along > 48) & (along < 208) & (side > 3) & (side < 50 + along * .05)
        fold = .5 + .5 * np.sin(side / 7 + along / 60)
        c = mix(rgb(0xe8c9a0), rgb(0xfffaea), fold * .7 + .25)
        c = np.where((np.floor(along / 40) % 2 == 0)[..., None], c, c * rgb(0xf08a72) * 1.02)
        beam = (along > 0) & (along < 214) & (np.abs(side) < 5)
        bars = (along > 46) & (along < 210) & (side > 0) & (side < 52 + along * .05) & ((along - 48) % 32 < 3.4)
        for part_, tone in ((cloth, c), (bars, None), (beam, None)):
            g[part_] = tone[part_] if tone is not None else rgb(0x6b4538)
            mask[part_], angle[part_] = 1, -a
    hub = np.hypot(x - n / 2, y - n / 2) < 15
    g[hub], mask[hub] = rgb(0xb5523f), 1
    color, cover = brush.paint(g, mask, angle, ((26, 10, 3), (14, 6, 3), (8, 3, 3.6)), jitter=.03)
    brush.save(out / 'sails.png', color, cover)


def rocks(_):
    h, w = 160, 640
    x, y = grid(h, w)
    g, mask, angle = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32), np.zeros((h, w), np.float32)
    rand = np.random.default_rng(6)
    for k in range(4):
        for j in range(5):
            cx, r = 80 + k * 160 + rand.normal(0, 24), rand.uniform(26, 50) * (1 - j * .1)
            cy = h - r * .5
            a = np.arctan2(y - cy, x - cx)
            corner = np.round(a / .8 + j) * .8 - j * .8
            d = np.hypot(x - cx, y - cy) * np.cos(a - corner) / r
            inside = (d < 1) & (np.abs(x - 80 - k * 160) < 78)
            shade = np.clip(.45 - np.sin(corner) * -.0 - np.sin(corner) * .45 + np.cos(corner) * .22, 0, 1)
            c = mix(rgb(0x6a5a70), rgb(0xf2d9b2), shade)
            c = mix(c, rgb(0x9ab56a), smooth(.55, .95, shade) * smooth(cy, cy - r, y) * .5)
            g[inside], mask[inside], angle[inside] = c[inside], 1, (-corner + 1.57)[inside]
    color, cover = brush.paint(g, mask, angle, ((22, 9, 3), (12, 5, 3), (7, 3, 2)), jitter=.04)
    brush.save(out / 'rocks.png', color, cover)


def seed(_):
    """A dandelion seed: a wide tuft of silk with a dark rim, so that it stands out from the sky."""
    n, scale = 192, 4
    big = Image.new('RGBA', (n * scale, n * scale), (255, 255, 255, 0))
    m = scale
    fork = (96 * m, 108 * m)
    lines = []
    rand = np.random.default_rng(2)
    for k in range(34):
        a = -np.pi / 2 + (k / 33 - .5) * 2.7 + rand.normal(0, .02)
        r = rand.uniform(74, 86) * m * (1 - .12 * abs(k / 33 - .5))
        tip = (fork[0] + np.cos(a) * r, fork[1] + np.sin(a) * r)
        lines.append((fork, tip, 6))
        for q in range(9):
            b = a + (q / 8 - .5) * 2.3
            c = rand.uniform(9, 17) * m
            lines.append((tip, (tip[0] + np.cos(b) * c, tip[1] + np.sin(b) * c), 6))
    for grow, tone, alpha in ((12, (44, 56, 96), 150), (0, (255, 252, 240), 255)):
        layer = Image.new('RGBA', big.size, tone + (0,))
        draw = ImageDraw.Draw(layer)
        draw.pieslice((fork[0] - 78 * m, fork[1] - 78 * m, fork[0] + 78 * m, fork[1] + 78 * m), 192, 348, fill=tone + (alpha // 4,))
        for a, b, wide in lines:
            draw.line((a, b), fill=tone + (alpha,), width=wide + grow)
        draw.line((fork, (96 * m, 158 * m)), fill=((52, 40, 50) if grow else (196, 132, 78)) + (255,), width=14 + grow)
        big.alpha_composite(layer)
    draw = ImageDraw.Draw(big)
    draw.ellipse((86 * m, 148 * m, 106 * m, 189 * m), fill=(74, 38, 34, 255))
    draw.ellipse((89 * m, 151 * m, 103 * m, 185 * m), fill=(176, 88, 48, 255))
    draw.ellipse((92 * m, 154 * m, 97 * m, 174 * m), fill=(255, 196, 120, 255))
    big.convert('RGBa').resize((128, 128), Image.LANCZOS).convert('RGBA').save(out / 'seed.png', optimize=True)


def run(job):
    job[0](job[1])


if __name__ == '__main__':
    with Pool(4) as pool:
        pool.map(run, [(tree, 'leaves'), (mill, 'tower'), (mill, 'sails'), (bramble, 0), (tree, 'trunk'), (flowers, 0), (rocks, 0), (tufts, 0), (seed, 0)], 1)
