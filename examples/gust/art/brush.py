"""Paints a picture with strokes of a bristle brush, from large to small."""
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, rotate

TURNS = 36
rnd = np.random.default_rng(1)


def bristles(long, wide):
    """One stroke of paint, drawn at every angle."""
    n = max(int(wide), 3)
    m = max(int(long), 5)
    hairs = gaussian_filter(rnd.random((n, 1)), (max(n / 14, .5), 0))
    hairs = (hairs - hairs.min()) / max(np.ptp(hairs), 1e-6)
    x = np.linspace(-1, 1, m)[None]
    y = np.linspace(-1, 1, n)[:, None]
    ends = 1 - np.clip((np.abs(x) - .62 - .3 * hairs) / .16, 0, 1)
    body = np.clip((1 - np.abs(y) ** 3) * 3, 0, 1) * ends * (.55 + .45 * hairs)
    light = np.broadcast_to((hairs - .5) * .13 - y * .035, body.shape)
    size = int(np.hypot(m, n)) + 3
    pad = lambda a: np.pad(a, (((size - n) // 2, size - n - (size - n) // 2), ((size - m) // 2, size - m - (size - m) // 2)))
    out = []
    for k in range(TURNS):
        a = np.clip(rotate(pad(body), k * 180 / TURNS, reshape=False, order=1), 0, 1)
        out.append((a.astype(np.float32), rotate(pad(light), k * 180 / TURNS, reshape=False, order=1).astype(np.float32)))
    return out


brushes = {}


def brush(long, wide):
    key = (round(long), round(wide))
    if key not in brushes:
        brushes[key] = [bristles(*key) for _ in range(4)]
    return brushes[key]


def paint(guide, mask=None, angle=None, passes=((90, 30, 2.4), (46, 15, 1.7), (22, 7, 1.3), (11, 4, .8)), wrap=False, jitter=.035, seed=2):
    """guide: height x width x 3 in 0..1. mask: where paint may go. angle: radians, counter-clockwise."""
    rand = np.random.default_rng(seed)
    h, w = guide.shape[:2]
    solid = mask is None
    mask = np.ones((h, w), np.float32) if solid else mask.astype(np.float32)
    if not solid:
        near = distance_transform_edt(mask < .5, return_distances=False, return_indices=True)
        guide = guide[near[0], near[1]]
    if angle is None:
        # Strokes follow the edges of the guide.
        g = gaussian_filter(guide.mean(2), 5)
        gy, gx = np.gradient(g)
        flat = np.hypot(gx, gy) < 2e-4
        angle = np.where(flat, 0.1, np.arctan2(-gx, -gy) * -1)
    color = guide.astype(np.float32).copy()
    cover = np.zeros((h, w), np.float32)
    for index, (long, wide, density) in enumerate(passes):
        soft = np.stack([gaussian_filter(guide[..., c], wide / 5) for c in range(3)], -1)
        count = int(h * w / (long * wide) * density * 2.2)
        ys, xs = rand.integers(0, h, count), rand.integers(0, w, count)
        inside = mask[ys, xs] > .5
        if index:
            miss = np.abs(color[ys, xs] - guide[ys, xs]).sum(1) + (1 - cover[ys, xs]) * 2 * (not solid)
            inside &= miss > .02 + rand.random(count) * .16
        for y, x in zip(ys[inside], xs[inside]):
            tone = np.clip(soft[y, x] * (1 + rand.normal(0, jitter)) + rand.normal(0, jitter * .5, 3), 0, 1)
            turn = angle[y, x] + rand.normal(0, .16)
            a, light = brush(long, wide)[rand.integers(4)][int(np.round(turn / np.pi * TURNS)) % TURNS]
            r = a.shape[0] // 2
            for shift in ((0, -w, w) if wrap else (0,)):
                x0, y0 = x + shift - r, y - r
                l, t = max(-x0, 0), max(-y0, 0)
                e, b = min(a.shape[1], w - x0), min(a.shape[0], h - y0)
                if l >= e or t >= b:
                    continue
                at = (slice(y0 + t, y0 + b), slice(x0 + l, x0 + e))
                m = a[t:b, l:e] * .93
                color[at] += (tone + light[t:b, l:e, None] - color[at]) * m[..., None]
                cover[at] = np.maximum(cover[at], m) if index == 0 else cover[at] + (1 - cover[at]) * m
    return np.clip(color, 0, 1), np.clip(cover * 1.12, 0, 1)


def save(path, color, cover=None, colors=0):
    image = (color * 255).astype(np.uint8)
    if cover is not None:
        image = np.dstack((image, (cover * 255).astype(np.uint8)))
    image = Image.fromarray(image)
    if colors:
        image = image.quantize(colors, method=2 if cover is not None else 0, dither=0 if cover is not None else 1)
    image.save(path, optimize=True)
