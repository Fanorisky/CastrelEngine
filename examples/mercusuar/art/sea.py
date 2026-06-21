"""Writes the sea mesh, a tiling wave map, and the map of distances to the shore."""
import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter

import bpy  # Provides mathutils.
import models as m

out = Path(sys.argv[1])
cols, rows = 110, 90
v = np.linspace(0, 1, rows) ** 2.1
z = 20 - v * 150
x = np.linspace(-1, 1, cols)
points = np.array([(a * (32 + 95 * t), 0, b) for t, b in zip(v, z) for a in x], np.float32)
index = []
for j in range(rows - 1):
    for i in range(cols - 1):
        a = j * cols + i
        index += [a, a + 1, a + cols, a + 1, a + cols + 1, a + cols]
index = np.array(index, np.uint32)
normal = np.tile(np.array([0, 1, 0], np.float32), (len(points), 1))
uv = np.zeros((len(points), 2), np.float32)
parts = [points.tobytes(), normal.tobytes(), uv.tobytes(), index.tobytes()]
views, offset = [], 0
for part in parts:
    views.append({'buffer': 0, 'byteOffset': offset, 'byteLength': len(part)})
    offset += len(part)
kinds = [('VEC3', len(points)), ('VEC3', len(points)), ('VEC2', len(points)), ('SCALAR', len(index))]
accessors = [{'bufferView': i, 'componentType': 5125 if i == 3 else 5126, 'count': n, 'type': k} for i, (k, n) in enumerate(kinds)]
accessors[0].update(min=points.min(0).tolist(), max=points.max(0).tolist())
doc = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
       'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3}]}],
       'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': offset}]}
head = json.dumps(doc).encode()
head += b' ' * (-len(head) % 4)
body = b''.join(parts)
(out / 'sea.glb').write_bytes(struct.pack('<4sII', b'glTF', 2, 28 + len(head) + len(body)) + struct.pack('<I4s', len(head), b'JSON')
                              + head + struct.pack('<I4s', len(body), b'BIN\0') + body)

# Waves: many sines whose lengths fit the tile. Red and green hold the slope, blue the height.
size = 256
rnd = np.random.default_rng(5)
gx, gy = np.meshgrid(np.arange(size) / size, np.arange(size) / size)
height = np.zeros((size, size))
for _ in range(90):
    fx, fy = rnd.integers(-14, 15, 2)
    f = np.hypot(fx, fy)
    if f < 2:
        continue
    height += np.sin(2 * np.pi * (fx * gx + fy * gy) + rnd.uniform(0, 6.28)) / f ** 1.25
height = -np.abs(height - .2)
height = gaussian_filter(height, 1, mode='wrap')
sx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 5
sy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 5
h = (height - height.min()) / np.ptp(height)
Image.fromarray((np.clip(np.stack((sx * .5 + .5, sy * .5 + .5, h), -1), 0, 1) * 255).astype(np.uint8)).save(out / 'waves.png')

# A tile of soft noise for clouds and mist.
cloud = np.zeros((size, size))
for octave in range(4):
    cells = 8 * 2 ** octave
    grid = rnd.random((cells, cells))
    at = np.arange(size) / size * cells
    low = at.astype(int)
    t = at - low
    t = t * t * (3 - 2 * t)
    high = (low + 1) % cells
    rowed = grid[low] * (1 - t)[:, None] + grid[high] * t[:, None]
    cloud += (rowed[:, low] * (1 - t) + rowed[:, high] * t) * .5 ** (octave + 1)
cloud = (cloud - cloud.mean()) / cloud.std() * .16 + .52
Image.fromarray((np.clip(cloud, 0, 1) * 255).astype(np.uint8)).save(out / 'clouds.png')

# How far the land and the rocks are. x -32..32 and z -26..18, four texels in each unit.
w, d = 256, 176
land = np.zeros((d, w), bool)
for j in range(d):
    for i in range(w):
        land[j, i] = m.ground(-32 + (i + .5) / 4, 26 - (j + .5) / 4) > .15
away = gaussian_filter(distance_transform_edt(~land) / 4, 1)
rules = (Path(__file__).parent.parent / 'src/night.rook').read_text()
px, pz = np.meshgrid(-32 + (np.arange(w) + .5) / 4, -26 + (np.arange(d) + .5) / 4)
for x, z, radius in re.findall(r'Rock\(([-\d.]+), ([-\d.]+), ([-\d.]+), "', rules):
    away = np.minimum(away, np.maximum(np.hypot(px - float(x), pz - float(z)) - float(radius) * .8, 0))
Image.fromarray((np.clip(away / 6, 0, 1) * 255).astype(np.uint8)).save(out / 'shore.png')
