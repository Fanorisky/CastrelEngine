"""Models Mercusuar in Blender and bakes paint and light into the vertices.

    pip install bpy scipy
    python art/build.py assets [name...]
"""
import json
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

import kit
import models as m

MOON = (-.75, .5, .72)


def bake(obj, material, name, samples, direct=False):
    kit.use(material, name)
    mesh = obj.data
    layer = mesh.color_attributes.new(name + 'Bake', 'FLOAT_COLOR', 'CORNER')
    mesh.color_attributes.active_color = layer
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    scene = bpy.context.scene
    scene.cycles.samples = samples
    if direct:
        bpy.ops.object.bake(type='DIFFUSE', pass_filter={'DIRECT', 'INDIRECT'}, target='VERTEX_COLORS')
    else:
        bpy.ops.object.bake(type='EMIT', target='VERTEX_COLORS')
    values = np.empty(len(mesh.loops) * 4, np.float32)
    mesh.color_attributes[name + 'Bake'].data.foreach_get('color', values)
    return values.reshape(-1, 4)[:, :3].copy()


EYES = [Vector(p) for p in ((1.2, -32, 13.5), (-1.3, -32, 13.0), (3.7, -32, 14.2))]


def visible(objects, obj):
    """The camera hardly moves, so triangles that it can never see are left out."""
    points, faces = [], []
    for other in objects:
        start = len(points)
        points += [v.co.copy() for v in other.data.vertices]
        faces += [[start + i for i in p.vertices] for p in other.data.polygons]
    tree = BVHTree.FromPolygons(points, faces)
    keep = np.zeros(len(obj.data.polygons), bool)
    spots = [v.co for v in obj.data.vertices]
    for p in obj.data.polygons:
        a, b, c = (spots[i] for i in p.vertices)
        middle = (a + b + c) / 3
        for eye in EYES:
            if (eye - middle).dot(p.normal) <= 0:
                continue
            for spot in (middle, a.lerp(middle, .15), b.lerp(middle, .15), c.lerp(middle, .15)):
                spot = spot + p.normal * .004
                way = eye - spot
                if tree.ray_cast(spot, way.normalized(), way.length)[0] is None:
                    keep[p.index] = True
                    break
            if keep[p.index]:
                break
    return np.repeat(keep, 3)


def pack(channels, steps):
    total = np.zeros(len(channels), np.float64)
    for i, step in enumerate(steps):
        total = total * step + np.clip(np.round(channels[:, i] * (step - 1)), 0, step - 1)
    # Castrel accepts coordinates up to a million. Dividing by 32 keeps every bit.
    return (total / 32).astype(np.float32)


def save(obj, paint, light, glow, path, keep=None):
    """The two texture coordinates hold paint (8+8+8 bits) and light (7+7+7 bits) with glow (3 bits)."""
    mesh = obj.data
    n = len(mesh.loops)
    index = np.empty(n, np.int32)
    mesh.loops.foreach_get('vertex_index', index)
    points = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get('co', points)
    points = points.reshape(-1, 3)[index]
    normals = np.empty(n * 3, np.float32)
    mesh.corner_normals.foreach_get('vector', normals)
    normals = normals.reshape(-1, 3)
    turn = lambda v: np.stack((v[:, 0], v[:, 2], -v[:, 1]), 1)
    uv = np.stack((pack(np.clip(paint, 0, 1) ** (1 / 2.2), (256, 256, 256)),
                   pack(np.concatenate((np.sqrt(np.clip(light / 4, 0, 1)), glow[:, None]), 1), (128, 128, 128, 8))), 1)
    data = np.concatenate((turn(points), np.round(turn(normals), 3), uv), 1).astype(np.float32)
    if keep is not None:
        data = data[keep]
        n = len(data)
    unique, inverse = np.unique(data, axis=0, return_inverse=True)
    parts = [unique[:, :3].tobytes(), unique[:, 3:6].tobytes(), unique[:, 6:].tobytes(),
             inverse.astype(np.uint32).tobytes()]
    views, offset = [], 0
    for i, part in enumerate(parts):
        views.append({'buffer': 0, 'byteOffset': offset, 'byteLength': len(part), 'target': 34963 if i == 3 else 34962})
        offset += len(part)
    size = len(unique)
    doc = {'asset': {'version': '2.0', 'generator': 'Mercusuar'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
           'nodes': [{'mesh': 0}], 'meshes': [{'primitives': [{
               'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3}]}],
           'accessors': [
               {'bufferView': 0, 'componentType': 5126, 'count': size, 'type': 'VEC3',
                'min': unique[:, :3].min(0).tolist(), 'max': unique[:, :3].max(0).tolist()},
               {'bufferView': 1, 'componentType': 5126, 'count': size, 'type': 'VEC3'},
               {'bufferView': 2, 'componentType': 5126, 'count': size, 'type': 'VEC2'},
               {'bufferView': 3, 'componentType': 5125, 'count': n, 'type': 'SCALAR'}],
           'bufferViews': views, 'buffers': [{'byteLength': offset}]}
    head = json.dumps(doc, separators=(',', ':')).encode()
    head += b' ' * (-len(head) % 4)
    body = b''.join(parts)
    path.write_bytes(struct.pack('<4sII', b'glTF', 2, 28 + len(head) + len(body))
                     + struct.pack('<I4s', len(head), b'JSON') + head
                     + struct.pack('<I4s', len(body), b'BIN\0') + body)
    print(f'{path.name}: {n // 3} triangles, {size} vertices')


def main():
    out = Path(sys.argv[1])
    names = sys.argv[2:] or ['coast', 'town', *m.SHIPS, *m.REEFS]
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.max_bounces = 3
    world = scene.world or bpy.data.worlds.new('Night')
    scene.world = world
    sky = world.node_tree.nodes['Background']
    sky.inputs[0].default_value = (.1, .17, .34, 1)
    sky.inputs[1].default_value = .95
    lamp = bpy.data.lights.new('Moon', 'SUN')
    lamp.energy, lamp.angle, lamp.color = 2.0, .05, (.6, .76, 1)
    moon = bpy.data.objects.new('Moon', lamp)
    moon.rotation_euler = Vector(MOON).to_track_quat('Z', 'Y').to_euler()
    scene.collection.objects.link(moon)
    material = kit.paint()

    builders = {'coast': m.coast, 'town': m.town, **m.SHIPS,
                **{k: (lambda g, v=v: m.reef(g, *v)) for k, v in m.REEFS.items()}}
    world_parts = {'coast', 'town'}
    objects = {}
    wanted = set(names) | (world_parts if world_parts & set(names) else set())
    for name in wanted:
        group = m.Group(name)
        builders[name](group)
        objects[name] = group.build()
        objects[name].data.materials.append(material)
    for name in names:
        start = time.time()
        for other, obj in objects.items():
            obj.hide_render = not (other == name or {other, name} <= world_parts)
        obj = objects[name]
        glow = np.empty(len(obj.data.loops) * 4, np.float32)
        obj.data.color_attributes['Paint'].data.foreach_get('color', glow)
        paint = bake(obj, material, 'Flat', 24)
        light = bake(obj, material, 'Lit', 64, True)
        keep = visible([objects[k] for k in world_parts], obj) if name in world_parts else None
        save(obj, paint, light, glow.reshape(-1, 4)[:, 3], out / (name + '.glb'), keep)
        print(f'  baked in {time.time() - start:.0f} s, light {np.percentile(light, (5, 50, 95)).round(2)}')


main()
