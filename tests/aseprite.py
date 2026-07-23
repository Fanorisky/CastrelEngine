"""Decode Aseprite files made from the public file specification."""
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

rook = sys.argv[1]


def chunk(kind, data):
    return struct.pack("<IH", len(data) + 6, kind) + data


def text(value):
    return struct.pack("<H", len(value)) + value.encode()


def layer(name, flags=1, kind=0, level=0, blend=0, opacity=255):
    return chunk(0x2004, struct.pack("<HHHHHHB3x", flags, kind, level, 0, 0, blend, opacity) + text(name))


def cel(index, x, y, w, h, pixels, opacity=255, order=0, level=9, raw=False):
    head = struct.pack("<HhhBHh5x", index, x, y, opacity, 0 if raw else 2, order)
    return chunk(0x2005, head + struct.pack("<HH", w, h) + (pixels if raw else zlib.compress(pixels, level)))


def link(index, frame):
    return chunk(0x2005, struct.pack("<HhhBHh5x", index, 0, 0, 255, 1, 0) + struct.pack("<H", frame))


def palette(colors):
    return chunk(0x2019, struct.pack("<III8x", len(colors), 0, len(colors) - 1) +
                 b"".join(struct.pack("<H4B", i == 1, *c) + (text("ink") if i == 1 else b"") for i, c in enumerate(colors)))


def sprite(w, h, depth, frames, transparent=0, flags=1):
    body = b""
    for chunks in frames:
        data = b"".join(chunks)
        body += struct.pack("<IHHH2xI", len(data) + 16, 0xF1FA, min(len(chunks), 0xFFFF), 100, len(chunks)) + data
    head = struct.pack("<HHHHHIH8xB3xH", 0xA5E0, len(frames), w, h, depth, flags, 100, transparent, 0)
    head += b"\0" * (124 - len(head))
    return struct.pack("<I", 128 + len(body)) + head + body


def mul(a, b):
    t = a * b + 128
    return ((t >> 8) + t) >> 8


def over(back, front, opacity):
    alpha = mul(front[3], opacity)
    if not alpha:
        return back
    if not back[3]:
        return (*front[:3], alpha)
    result = alpha + back[3] - mul(back[3], alpha)
    return (*(b + int((f - b) * alpha / result) for b, f in zip(back[:3], front[:3])), result)


def decode(files):
    """Decode every file in one run and return its size and pixels or the problem."""
    for i, data in enumerate(files):
        Path(f"assets/{i}.aseprite").write_bytes(data)
    Path("main.rook").write_text(f'''import core
import encoding
import fs
import game
import game.image as image
fn main() {{
    window(8, 8, "", 1)
    for i in 0..{len(files)} {{
        match image.decode(core.expect(fs.readBytes("assets/${{i}}.aseprite"))) {{
            Ok(found) => print("${{found.width}} ${{found.height}} ${{encoding.hex(found.pixels)}}")
            Err(problem) => print(problem)
        }}
    }}
}}''')
    result = subprocess.run([rook, "run", "main.rook", "--headless", "--limit", "1000000000"], text=True,
                            capture_output=True, timeout=100)
    assert result.returncode == 0, result.stderr[-2000:]
    replies = []
    for line in result.stdout.splitlines():
        parts = line.split(" ")
        try:
            data = bytes.fromhex(parts[2])
            replies.append((int(parts[0]), int(parts[1]), [tuple(data[i:i + 4]) for i in range(0, len(data), 4)]))
        except (ValueError, IndexError):
            replies.append(line)
    assert len(replies) == len(files)
    return replies


def flat(pixels):
    return b"".join(bytes(p) for p in pixels)


def main():
    rng = random.Random(4)
    color = (lambda: tuple(rng.choice((0, 40, 128, 200, 255)) for _ in range(4)))
    good, expected = [], []

    # Layers, opacities, positions outside the canvas, order, links, groups and three frames in two columns.
    w, h = 5, 4
    low, high = [color() for _ in range(20)], [color() for _ in range(9)]
    layers = [layer("low", opacity=200), layer("hidden", flags=0), layer("group", flags=0, kind=1),
              layer("child", level=1), layer("high", opacity=100), layer("reference", flags=65)]
    noise = cel(1, 0, 0, 1, 1, b"\xff" * 4)
    frames = [layers + [cel(0, 0, 0, w, h, flat(low)), noise, cel(3, 0, 0, 1, 1, b"\xff" * 4),
                        cel(4, -1, 2, 3, 3, flat(high), opacity=180), cel(5, 0, 0, 1, 1, b"\xff" * 4)],
              [link(0, 0), cel(4, 3, -2, 3, 3, flat(high), raw=True)],
              [link(0, 1), cel(4, 1, 1, 3, 3, flat(high), order=-5)]]
    sheet = [(0, 0, 0, 0)] * (10 * 8)
    for f, (x, y, opacity, first) in enumerate([(-1, 2, 180, False), (3, -2, 255, False), (1, 1, 255, True)]):
        steps = [(0, 0, w, h, low, 200), (x, y, 3, 3, high, mul(opacity, 100))]
        for left, top, cw, ch, pixels, alpha in steps[::-1] if first else steps:
            for i, pixel in enumerate(pixels):
                px, py = left + i % cw, top + i // cw
                if 0 <= px < w and 0 <= py < h:
                    at = (f // 2 * h + py) * 10 + f % 2 * w + px
                    sheet[at] = over(sheet[at], pixel, alpha)
    good.append(sprite(w, h, 32, frames))
    expected.append((10, 8, sheet))

    # Palettes. A background shows the transparent index.
    colors = [(9, 8, 7, 255), (250, 1, 2, 255), (3, 250, 4, 120)]
    cells = [rng.randrange(4) for _ in range(12)]
    shown = [(*colors, (0, 0, 0, 0))[i] for i in cells]
    good.append(sprite(4, 3, 8, [[layer("ink"), palette(colors), cel(0, 0, 0, 4, 3, bytes(cells))]], transparent=1))
    expected.append((4, 3, [(0, 0, 0, 0) if i == 1 else c for i, c in zip(cells, shown)]))
    good.append(sprite(4, 3, 8, [[layer("back", flags=9), palette(colors), cel(0, 0, 0, 4, 3, bytes(cells))]], transparent=1))
    expected.append((4, 3, shown))
    old = chunk(4, struct.pack("<HBB", 1, 1, 2) + bytes((1, 2, 3, 4, 5, 6)))
    good.append(sprite(3, 1, 8, [[layer("old"), old, cel(0, 0, 0, 3, 1, b"\0\1\2")]]))
    expected.append((3, 1, [(0, 0, 0, 0), (1, 2, 3, 255), (4, 5, 6, 255)]))
    gray = [(rng.randrange(256), rng.randrange(1, 256)) for _ in range(6)]
    good.append(sprite(2, 3, 16, [[layer("gray"), cel(0, 0, 0, 2, 3, flat(gray))]]))
    expected.append((2, 3, [(v, v, v, a) for v, a in gray]))
    # Layer opacity only counts if the header says so.
    good.append(sprite(1, 1, 32, [[layer("a", opacity=3), cel(0, 0, 0, 1, 1, bytes((1, 2, 3, 200)))]], flags=0))
    expected.append((1, 1, [(1, 2, 3, 200)]))

    # Every kind of compressed block, with long repeats.
    for level in (0, 1, 6, 9):
        for source in (bytes(rng.randrange(256) for _ in range(64 * 48 * 4)), b"abcd" * (64 * 48),
                       bytes((i * i >> 7) & 255 for i in range(64 * 48 * 4)), b"\xff" * (64 * 48 * 4)):
            good.append(sprite(64, 48, 32, [[layer("noise"), cel(0, 0, 0, 64, 48, source, level=level)]]))
            pixels = [tuple(source[i:i + 4]) for i in range(0, len(source), 4)]
            expected.append((64, 48, [p if p[3] else (0, 0, 0, 0) for p in pixels]))
    for i, (found, wanted) in enumerate(zip(decode(good), expected)):
        assert found == wanted, (i, found if isinstance(found, str) else found[:2])

    one = [cel(0, 0, 0, 1, 1, b"abcd")]
    problems = [
        (sprite(1, 1, 32, [[layer("glow", blend=1), *one]]), 'the layer "glow" needs the blend mode Normal'),
        (sprite(1, 1, 32, [[layer("map", kind=2), *one]]), 'the layer "map" is a tilemap'),
        (sprite(1, 1, 24, [[layer("a"), *one]]), "unknown color mode"),
        (sprite(0, 1, 32, [[layer("a"), *one]]), "the canvas is empty"),
        (sprite(9000, 1, 32, [[layer("a"), *one]]), "do not fit"),
        (sprite(1, 1, 32, [one]), "a cel has no layer"),
        (sprite(1, 1, 32, [[layer("a"), link(0, 0)]]), "damaged link"),
        (sprite(1, 1, 32, [[layer("a"), cel(0, 0, 0, 2, 2, b"abcd")]]), "too little data"),
        (sprite(1, 1, 32, [[layer("a"), cel(0, 0, 0, 1, 1, b"abcd" * 9)]]), "too much data"),
    ]
    for found, (_, message) in zip(decode([data for data, _ in problems]), problems):
        assert isinstance(found, str) and message in found, (found, message)

    # Damaged files give an error or a picture, but never a crash.
    base = [good[0], good[1], good[7], good[13]]
    broken = []
    for i in range(400):
        data = bytearray(rng.choice(base))
        for _ in range(rng.randrange(1, 5)):
            data[rng.randrange(6, len(data))] = rng.randrange(256)
        broken.append(bytes(data[:rng.randrange(128, len(data))] if i % 4 == 0 else data))
    small = [data for data in broken if struct.unpack_from("<H", data, 8)[0] * struct.unpack_from("<H", data, 10)[0] < 65536]
    decode(small)


with tempfile.TemporaryDirectory(prefix="castrel-aseprite-") as temp:
    import os
    os.chdir(temp)
    Path("assets").mkdir()
    main()
