"""Paints the sky, the hills and the ground."""
import sys
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter

import brush

out = Path(sys.argv[1])
rgb = lambda c: np.array([(c >> 16) & 255, (c >> 8) & 255, c & 255], np.float32) / 255
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


def noise(h, w, cell, seed, octaves=4):
    """Soft noise that repeats sideways."""
    rand = np.random.default_rng(seed)
    total = np.zeros((h, w), np.float32)
    for o in range(octaves):
        nx, ny = max(int(w / cell * 2 ** o), 1), int(h / cell * 2 ** o) + 2
        grid = rand.random((ny + 1, nx))
        y, x = np.arange(h) / h * (ny - 1), np.arange(w) / w * nx
        iy, ix = y.astype(int), x.astype(int)
        fy, fx = smooth(0, 1, y - iy)[:, None], smooth(0, 1, x - ix)[None]
        a = grid[iy][:, ix % nx] * (1 - fx) + grid[iy][:, (ix + 1) % nx] * fx
        b = grid[iy + 1][:, ix % nx] * (1 - fx) + grid[iy + 1][:, (ix + 1) % nx] * fx
        total += (a * (1 - fy) + b * fy) * .5 ** (o + 1)
    return total / (1 - .5 ** octaves)


def mix(a, b, t):
    return a + (b - a) * np.asarray(t)[..., None]


def ridge(w, base, waves, seed):
    rand = np.random.default_rng(seed)
    x = np.arange(w) / w * 2 * np.pi
    return base + sum(size * np.sin(x * n + rand.uniform(0, 6.28)) for n, size in waves)


def sky(_):
    h, w = 512, 1024
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    t = y / h
    g = mix(rgb(0x2f86c9), rgb(0x7cc6e4), smooth(0, .5, t))
    g = mix(g, rgb(0xfbe3b4), smooth(.42, .85, t))
    sun = np.hypot((x - w * .74), (y - h * .42) * 1.15)
    g = mix(g, rgb(0xfff3c9), np.exp(-(sun / 190) ** 2) * .75)
    g = mix(g, rgb(0xfffdf0), smooth(44, 36, sun))
    haze = np.random.default_rng(4).random((h, w * 2)).astype(np.float32)
    haze = gaussian_filter(haze, (26, 120))[:, w // 2:-(w // 2)]
    veil = .5 + (haze - haze.mean()) / haze.std() * .13
    g = mix(g, rgb(0xfff6e4), smooth(.5, .8, veil + (t - .4) * .12) * .4)
    angle = .12 + (noise(h, w, 260, 6) - .5) * 1.1
    color, _ = brush.paint(g, None, angle, ((110, 34, 2.6), (60, 18, 1.6), (26, 9, 1)), jitter=.022)
    brush.save(out / 'sky.png', color, None, 256)


def cloud(seed):
    h, w = 256, 512
    rand = np.random.default_rng(seed)
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    mask = np.zeros((h, w), np.float32)
    lit = np.zeros((h, w), np.float32)
    for k in range(60):
        u = np.clip(rand.normal(0, .42), -.86, .86)
        r = rand.uniform(20, 54) * (1.1 - abs(u) * .75)
        cx, cy = w / 2 + u * w * .46, h * .7 - rand.random() * 100 * (1 - abs(u)) ** .8 * (1 - k / 90)
        d = np.hypot(x - cx, (y - cy) * 1.1) / r
        inside = d < 1
        shade = np.clip(.62 - (y - cy) / r * .42 + (x - cx) / r * .22, 0, 1)
        lit = np.where(inside, shade, lit)
        mask = np.maximum(mask, inside)
    mask *= y < h * .84
    g = mix(rgb(0x9db9d6), rgb(0xfff7e6), smooth(.25, .8, lit))
    g = mix(g, rgb(0xf6cfa8), smooth(.6, .85, y / h) * .45)
    color, cover = brush.paint(g, mask, None, ((34, 18, 3), (20, 10, 2.4), (11, 5, 2)), jitter=.018, seed=seed)
    brush.save(out / f'cloud{seed}.png', color, cover)


def far(_):
    h, w = 384, 2048
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    g = np.zeros((h, w, 3), np.float32) + rgb(0x9cc4dc)
    mask = np.zeros((h, w), np.float32)
    rough = (noise(h, w, 70, 8) - .5)
    for i, (base, tone, light) in enumerate(((130, 0x8fb6d4, 0xe8e3d6), (200, 0x7fa9c4, 0xcfd9cf), (262, 0x86b0b4, 0xb8cdb4))):
        line = ridge(w, base, ((3, 34 - i * 6), (5, 26 - i * 4), (11, 13), (23, 6)), 20 + i)
        inside = y > line
        slope = np.gradient(line)[None] + rough * 1.6
        depth = np.clip((y - line) / 150, 0, 1)
        c = mix(rgb(tone), rgb(light), smooth(-.5, .7, -slope) * (1 - depth) * .85)
        c = mix(c, rgb(0xcfe0dc), depth * .55)
        g[inside], mask[inside] = c[inside], 1
    angle = np.where(rough > 0, .8, -.7) + rough * 2
    color, cover = brush.paint(g, mask, angle, ((52, 18, 2.4), (30, 10, 1.8), (14, 5, 1.2)), wrap=True, jitter=.02)
    brush.save(out / 'far.png', color, cover, 256)


def hills(job):
    name, lush, near = job
    h, w = 420, 2048
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    g = np.zeros((h, w, 3), np.float32)
    mask = np.zeros((h, w), np.float32)
    angle = np.zeros((h, w), np.float32)
    rand = np.random.default_rng(31 + near)
    green = (0x7fb55a, 0xa9cf6a, 0x5f9f58, 0xd7d472, 0x8cc46b, 0xe5a0b4) if lush else (0xcfae6e, 0xe0c684, 0xb99762, 0xd9b877, 0xc6a066, 0xd2a874)
    leaf = (0x2f7a4c, 0x8ac456) if lush else (0x8a6a48, 0xc79a5e)
    haze = rgb(0xd3e4d2) if lush else rgb(0xe9d9b8)
    layers = ((70, 34), (150, 30), (235, 26)) if near else ((60, 26), (120, 24), (185, 22), (260, 20))
    for i, (base, size) in enumerate(layers):
        line = ridge(w, base, ((2 + i, size), (5 + i, size * .45), (9, size * .2)), 40 + i + near * 9)
        inside = y > line
        slope = np.gradient(gaussian_filter(line, 6, mode='wrap'))
        down = y - line
        # Fields: strips that follow the hill.
        strip = np.floor(x / (170 + 40 * i) + np.sin(down / 60 + i) * .35 + i * .37)
        row = np.floor((down + 26 * np.sin(x / 90 + i)) / (46 + 16 * i))
        pick = (np.abs(np.sin(strip * 12.9 + row * 78.2 + i * 3.1)) * 43758.5) % 1
        c = np.stack([rgb(k) for k in green])[(pick * len(green)).astype(int) % len(green)]
        c = c * (1 + .1 * smooth(-.4, .4, -slope)[None, :, None] - .06)
        c = c * (1 + ((np.sin(down / 3.3 + x / 40) * .5 + .5) * .1 - .05) * (pick > .5))[..., None]
        fade = np.clip(1 - i / len(layers), 0, 1) * (.22 if near else .55)
        c = mix(c, haze, np.clip(fade + smooth(60, 190, down) * .12, 0, 1))
        c = mix(c, rgb(0xfff2b8), smooth(14, 0, down) * .4)
        g[inside], mask[inside] = c[inside], 1
        angle[inside] = np.broadcast_to(-np.arctan(slope)[None], (h, w))[inside]
        for _ in range(26 if near else 40):
            u = rand.random() * w
            foot = np.interp(u, np.arange(w), line) + rand.random() ** 1.6 * 60 + 4
            tall = rand.uniform(15, 27) * (1 + i * .22) * (1.7 if near else 1)
            foot = max(foot, tall * 1.5 + 6)
            for _ in range(rand.integers(1, 4)):
                u += tall * rand.uniform(.5, 1.1)
                dx = (x - u + w / 2) % w - w / 2
                shape = np.hypot(dx / .62, (y - foot + tall * .55)) / (tall * .62)
                tree = shape < 1 + rough_edge[:h, :w] * .5
                shade = smooth(-.7, .8, -(y - foot + tall * .55) / tall + dx / tall * .6)
                t = mix(mix(rgb(leaf[0]), rgb(leaf[1]), shade), haze, fade * .8)
                shadow = (np.hypot((dx + tall * .4) / 1.5, (y - foot) * 3.4) < tall * .55) & inside
                g[shadow] = g[shadow] * .78
                g[tree], mask[tree] = t[tree], 1
                angle[tree] = .9
    color, cover = brush.paint(g, mask, angle, ((48, 16, 2.4), (26, 9, 2), (13, 5, 1.7), (7, 3, .8)), wrap=True, jitter=.028, seed=5)
    brush.save(out / f'{name}.png', color, cover, 256)


rough_edge = noise(420, 2048, 14, 77, 2) - .5


def soil(_):
    n = 512
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    big = noise(n, n, 170, 60)
    g = mix(rgb(0x7a5238), rgb(0xb98253), smooth(.3, .7, big))
    band = np.sin((y + (noise(n, n, 256, 62) - .5) * 90) / n * 2 * np.pi * 5)
    g = mix(g, rgb(0x5c3b2e), smooth(.55, 1, band) * .6)
    rand = np.random.default_rng(9)
    for _ in range(46):
        cx, cy, r = rand.random() * n, rand.random() * n, rand.uniform(7, 24)
        dx, dy = (x - cx + n / 2) % n - n / 2, (y - cy + n / 2) % n - n / 2
        d = np.hypot(dx, dy * 1.5) / r
        g = np.where((d < 1)[..., None], mix(rgb(0x6e5a55), rgb(0xd9bd94), smooth(-.6, .9, -dy / r + dx / r * .4)), g)
    tall = np.vstack((g, g))
    color, _ = brush.paint(tall, None, (noise(n * 2, n, 128, 63) - .5) * 1.4, ((60, 22, 2.4), (30, 11, 1.7), (14, 6, 1.3)), wrap=True, jitter=.035)
    brush.save(out / 'soil.png', color[n // 2:n // 2 + n])


def run(job):
    job[0](job[1])


if __name__ == '__main__':
    jobs = [(sky, 0), (far, 0), (soil, 0)] + [(cloud, k) for k in (1, 2, 3)]
    jobs += [(hills, j) for j in (('mid_dry', False, 0), ('mid_lush', True, 0), ('near_dry', False, 1), ('near_lush', True, 1))]
    with Pool(4) as pool:
        pool.map(run, jobs, 1)
