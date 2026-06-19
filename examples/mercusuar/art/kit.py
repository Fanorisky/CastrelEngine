import math
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise
from scipy.spatial import HalfspaceIntersection


def rgb(value):
    def linear(c):
        c /= 255
        return c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4
    return tuple(linear(value >> s & 255) for s in (16, 8, 0))


def shade(color, amount):
    return tuple(max(0, c * amount) for c in color)


def blend(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def at(x=0, y=0, z=0, turn=0, scale=1):
    return Matrix.Translation((x, y, z)) @ Matrix.Rotation(turn, 4, 'Z') @ Matrix.Scale(scale, 4)


class Group:
    """Collects painted parts into one mesh. The alpha of a color marks light."""

    def __init__(self, name):
        self.name = name
        self.points, self.faces, self.colors, self.smooth = [], [], [], []
        self.frame = Matrix()

    def add(self, bm, color, glow=0, smooth=False, place=Matrix()):
        place = self.frame @ place
        start = len(self.points)
        bm.verts.index_update()
        self.points += [place @ v.co for v in bm.verts]
        flip = place.determinant() < 0
        for face in bm.faces:
            ids = [start + v.index for v in face.verts]
            self.faces.append(ids[::-1] if flip else ids)
            tone = color(face) if callable(color) else color
            self.colors.append((*tone, glow))
            self.smooth.append(smooth)
        bm.free()

    def box(self, center, size, color, bevel=.03, turn=0, tilt=(0, 0), glow=0, front=False, open_below=False):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        if front:
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.x < -.5], context='FACES')
        if open_below:
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.z < -.5], context='FACES')
        bmesh.ops.scale(bm, verts=bm.verts, vec=size)
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(bevel, min(size) * .3), segments=1, affect='EDGES')
        place = (Matrix.Translation(center) @ Matrix.Rotation(turn, 4, 'Z')
                 @ Matrix.Rotation(tilt[0], 4, 'X') @ Matrix.Rotation(tilt[1], 4, 'Y'))
        self.add(bm, color, glow, place=place)

    def beam(self, a, b, width, color, end=None, sides=6, glow=0):
        a, b = Vector(a), Vector(b)
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=width,
                              radius2=width if end is None else end, depth=(b - a).length)
        turn = (b - a).to_track_quat('Z', 'Y').to_matrix().to_4x4()
        self.add(bm, color, glow, smooth=sides > 8, place=Matrix.Translation((a + b) / 2) @ turn)

    def lathe(self, profile, color, sides=32, center=(0, 0, 0), glow=0, smooth=True):
        """profile: (radius, height) pairs, color may depend on the face."""
        bm = bmesh.new()
        rings = [[bm.verts.new((r * math.cos(2 * math.pi * i / sides),
                                r * math.sin(2 * math.pi * i / sides), z)) for i in range(sides)]
                 for r, z in profile]
        for low, high in zip(rings, rings[1:]):
            for i in range(sides):
                bm.faces.new((low[i], low[(i + 1) % sides], high[(i + 1) % sides], high[i]))
        for ring, flip in ((rings[0], True), (rings[-1], False)):
            if ring[0].co.xy.length > .001:
                bm.faces.new(ring[::-1] if flip else ring)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.0005)
        self.add(bm, color, glow, smooth, Matrix.Translation(center))

    def sheet(self, rows, color, thick=.02, smooth=True, glow=0):
        """A thin surface through a grid of points, such as a sail."""
        bm = bmesh.new()
        front = [[bm.verts.new(p) for p in row] for row in rows]
        for a, b in zip(front, front[1:]):
            for i in range(len(a) - 1):
                bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
        bm.normal_update()
        bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=thick)
        self.add(bm, color, glow, smooth)

    def rock(self, center, size, color, seed, cuts=22, bevel=.05, flat_top=None, moss=None):
        rnd = random.Random(seed)
        planes = []
        for _ in range(cuts):
            n = Vector((rnd.gauss(0, 1), rnd.gauss(0, 1), rnd.gauss(0, .75))).normalized()
            planes.append((*n, -rnd.uniform(.62, 1)))
        for n in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)):
            planes.append((*n, -1))
        if flat_top is not None:
            planes.append((rnd.uniform(-.08, .08), rnd.uniform(-.08, .08), 1, -flat_top))
        import numpy as np
        points = HalfspaceIntersection(np.array(planes), np.zeros(3)).intersections
        bm = bmesh.new()
        for p in points:
            bm.verts.new([p[i] * size[i] for i in range(3)])
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.02 * min(size))
        result = bmesh.ops.convex_hull(bm, input=bm.verts)
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context='VERTS')
        bmesh.ops.dissolve_limit(bm, angle_limit=.09, verts=bm.verts, edges=bm.edges)
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=1, affect='EDGES')
        bm.normal_update()
        c = Vector(center)

        def tone(face):
            up = face.normal.z
            value = .82 + rnd.uniform(-.1, .1) + up * .22
            result = shade(color, value)
            if moss and up > .75:
                result = blend(result, moss, min(1, (up - .75) * 5))
            return result
        self.add(bm, tone, place=Matrix.Translation(c) @ Matrix.Rotation(rnd.uniform(0, 6.28), 4, 'Z'))

    def build(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.points, [], self.faces)
        layer = mesh.color_attributes.new('Paint', 'FLOAT_COLOR', 'CORNER')
        for face, color, smooth in zip(mesh.polygons, self.colors, self.smooth):
            face.use_smooth = smooth
            for loop in face.loop_indices:
                layer.data[loop].color = color
        bm = bmesh.new()
        bm.from_mesh(mesh)
        for _ in range(2):
            long = [e for e in bm.edges if e.calc_length() > .85 and len(e.link_faces) == 2]
            bmesh.ops.subdivide_edges(bm, edges=long, cuts=1, use_grid_fill=True)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


def paint():
    """Paint, soft dirt in corners, worn edges and brush strokes in one emission color."""
    material = bpy.data.materials.new('Paint')
    tree = material.node_tree
    nodes, links = tree.nodes, tree.links
    nodes.clear()

    def node(kind, **values):
        n = nodes.new(kind)
        for key, value in values.items():
            if key.startswith('i_'):
                n.inputs[int(key[2:])].default_value = value
            else:
                setattr(n, key, value)
        return n
    color = node('ShaderNodeVertexColor', layer_name='Paint')
    space = node('ShaderNodeTexCoord')
    stretch = node('ShaderNodeMapping')
    stretch.inputs['Scale'].default_value = (1, 1, .35)
    links.new(space.outputs['Object'], stretch.inputs['Vector'])
    strokes = node('ShaderNodeTexNoise')
    strokes.inputs['Scale'].default_value = 3.2
    strokes.inputs['Detail'].default_value = 7
    strokes.inputs['Roughness'].default_value = .68
    links.new(stretch.outputs[0], strokes.inputs['Vector'])
    brush = node('ShaderNodeMapRange')
    for i, v in ((1, .3), (2, .7), (3, .74), (4, 1.24)):
        brush.inputs[i].default_value = v
    links.new(strokes.outputs[0], brush.inputs[0])
    corner = node('ShaderNodeAmbientOcclusion', samples=12)
    corner.inputs['Distance'].default_value = 1.1
    dirt = node('ShaderNodeMapRange')
    for i, v in ((1, .15), (2, .95), (3, .48), (4, 1.08)):
        dirt.inputs[i].default_value = v
    links.new(corner.outputs['AO'], dirt.inputs[0])
    shape = node('ShaderNodeNewGeometry')
    bevel = node('ShaderNodeBevel', samples=6)
    bevel.inputs['Radius'].default_value = .035
    edge = node('ShaderNodeVectorMath', operation='DOT_PRODUCT')
    links.new(bevel.outputs[0], edge.inputs[0])
    links.new(shape.outputs['Normal'], edge.inputs[1])
    wear = node('ShaderNodeMapRange')
    for i, v in ((1, 1), (2, .86), (3, 1), (4, 1.35)):
        wear.inputs[i].default_value = v
    links.new(edge.outputs['Value'], wear.inputs[0])
    amount = node('ShaderNodeMath', operation='MULTIPLY')
    links.new(brush.outputs[0], amount.inputs[0])
    links.new(dirt.outputs[0], amount.inputs[1])
    total = node('ShaderNodeMath', operation='MULTIPLY')
    links.new(amount.outputs[0], total.inputs[0])
    links.new(wear.outputs[0], total.inputs[1])
    tint = node('ShaderNodeVectorMath', operation='SCALE')
    links.new(color.outputs['Color'], tint.inputs[0])
    links.new(total.outputs[0], tint.inputs['Scale'])
    out = node('ShaderNodeOutputMaterial')
    show = node('ShaderNodeBsdfPrincipled', name='Lit')
    show.inputs['Roughness'].default_value = .85
    links.new(tint.outputs[0], show.inputs['Base Color'])
    links.new(color.outputs['Color'], show.inputs['Emission Color'])
    strength = node('ShaderNodeMath', operation='MULTIPLY', name='Glow')
    strength.inputs[1].default_value = 6
    links.new(color.outputs['Alpha'], strength.inputs[0])
    links.new(strength.outputs[0], show.inputs['Emission Strength'])
    flat = node('ShaderNodeEmission', name='Flat')
    links.new(tint.outputs[0], flat.inputs[0])
    mask = node('ShaderNodeEmission', name='Mask')
    links.new(color.outputs['Alpha'], mask.inputs[0])
    links.new(show.outputs[0], out.inputs[0])
    return material


def use(material, name):
    tree = material.node_tree
    out = next(n for n in tree.nodes if n.type == 'OUTPUT_MATERIAL')
    tree.links.new(tree.nodes[name].outputs[0], out.inputs[0])
