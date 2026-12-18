"""Bake directional light, short-range occlusion and local highlights into the GLB."""

from collections import defaultdict
from math import exp

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from forms import UP, FRONT, RIGHT

LUMINOUS = {"lamp", "signal", "alarm", "amber", "cyan", "frost"}
LIGHT = Vector((-0.72, 0.59, -0.35)).normalized()
FILL = Vector((0.45, 0.68, 0.38)).normalized()
SKY = Vector((0.76, 0.86, 1))
WHITE = Vector((1, 1, 1))
RUST = Vector((1, 0.52, 0.18))
AMBIENT_RAYS = (UP, FRONT, -FRONT, RIGHT, -RIGHT, -UP)


def rgb(color):
    return [max(0, min(255, round(value * 255))) for value in color]


def shade(name, mat, normal, point, tree, lamps):
    if mat in LUMINOUS:
        return WHITE
    is_tool = name.startswith("riveter")
    sky = max(0, normal.y)
    sun = max(0, normal.dot(LIGHT))
    bounce = max(0, normal.dot(FILL))
    # Head-on steel gets a blue fill, upward bevels catch a warmer rim.
    light = SKY * (0.61 + 0.21 * sky + 0.22 * bounce) + Vector((1, 0.91, 0.72)) * sun * 0.51
    if tree:
        bias = 0.00035 if is_tool else 0.002
        origin = point + normal * bias
        radius = 0.042 if is_tool else 0.29
        covered = 0
        for direction in AMBIENT_RAYS:
            if direction.dot(normal) < -0.35:
                continue
            ray = (direction + normal * 0.6).normalized()
            distance = tree.ray_cast(origin, ray, radius)[3]
            if distance is not None:
                covered += 1 - distance / radius
        light *= max(0.62, 1 - covered * 0.10)
    for position, color, size in lamps:
        delta = Vector(position) - point
        light += color * (
            max(0.15, normal.dot(delta.normalized())) * exp(-delta.length_squared / (size * size))
        )
    if name == "porter":
        light *= 0.73 + 0.27 * max(0, min(1, point.y + 1))
        if mat in ("iron", "steel", "ochre") and normal.y > 0.3:
            light += Vector((0.24, 0.18, 0.12))
    if name == "yard":
        light *= 0.81 + 0.23 * min(1, max(point.y, 0) * 1.6)
    return light


def flatten(part):
    points, faces = [], []
    for _, polygon, _ in part.faces:
        faces.append(list(range(len(points), len(points) + len(polygon))))
        points.extend(polygon)
    return points, faces


def make_materials(palette):
    mats = {}
    for key, tones in palette["materials"].items():
        mat = bpy.data.materials.new(key)
        color = bytes.fromhex(tones[2][1:])
        mat.diffuse_color = [pow(channel / 255, 2.2) for channel in color] + [1]
        mats[key] = mat
    return mats


def make_object(part, mats, collection):
    points, faces = flatten(part)
    mesh = bpy.data.meshes.new(part.name)
    mesh.from_pydata([(x, -z, y) for x, y, z in points], [], faces)
    mesh.update()
    names = sorted({f[0] for f in part.faces})
    for key in names:
        mesh.materials.append(mats[key])
    for poly, (key, _, _) in zip(mesh.polygons, part.faces):
        poly.material_index = names.index(key)
    obj = bpy.data.objects.new(part.name, mesh)
    collection.objects.link(obj)
    return obj


def triangle_uv(points, tile):
    a, b, c = points
    axis = (b - a).normalized()
    normal = axis.cross(c - a).normalized()
    across = normal.cross(axis)
    if normal.length_squared < 0.5:
        raise ValueError(f"degenerate triangle {points}")
    # Anchor near the triangle so sub-centimetre edges retain float precision.
    offset = ((a.x + a.z) / tile % 1, (a.y + a.z) / tile % 1)
    return [
        (offset[0] + (p - a).dot(axis) / tile, offset[1] + (p - a).dot(across) / tile) for p in points
    ]


def bake(part, mesh, lamps, tiles, output, shader):
    points, faces = flatten(part)
    use_ao = any(tint is None and mat not in LUMINOUS for mat, _, tint in part.faces)
    tree = BVHTree.FromPolygons(points, faces) if use_ao else None
    colors = mesh.color_attributes.new(name="Light", type="BYTE_COLOR", domain="CORNER")
    shaded = []
    for poly, (mat, polygon, tints) in zip(mesh.polygons, part.faces):
        x, y, z = poly.normal
        normal = Vector((x, z, -y))
        for i, loop in enumerate(poly.loop_indices):
            light = tints[i] if tints else shader(part.model, mat, normal, polygon[i], tree, lamps)
            shaded.append(rgb(light))
            tint = mesh.materials[poly.material_index].diffuse_color
            colors.data[loop].color_srgb = [
                value / 255 * tint[i] ** (1 / 2.2) for i, value in enumerate(shaded[-1])
            ] + [1]
    mesh.calc_loop_triangles()
    for tri in mesh.loop_triangles:
        mat = part.faces[tri.polygon_index][0]
        positions = [points[index] for index in tri.vertices]
        uv = triangle_uv(positions, tiles[mat])
        for pos, tex, index in zip(positions, uv, tri.loops):
            output[mat].append((*pos, *tex, *shaded[index], 255))


def assemble(parts, palette, tiles, lamps, shader=shade):
    mats = make_materials(palette)
    batches = defaultdict(lambda: defaultdict(list))
    groups = {}
    for part in parts:
        name = part.model
        if name not in groups:
            groups[name] = bpy.data.collections.new(name)
            bpy.context.scene.collection.children.link(groups[name])
        obj = make_object(part, mats, groups[name])
        bake(part, obj.data, lamps.get(name, ()), tiles, batches[name], shader)
    return batches
