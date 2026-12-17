"""Arrange the editable Blender collection using the recorded FH draw transforms."""

from math import pi

import bmesh
import bpy
from mathutils import Matrix


TOOL_LAYER = 3
VERTICAL_FOCAL_SCALE = 1.6  # view_begin in src/scene3d/render.c


def placement(values):
    x, y, z, yaw, pitch = values[:5]
    return Matrix.Translation((x, -z, y)) @ Matrix.Rotation(-yaw, 4, "Z") @ Matrix.Rotation(pitch, 4, "X")


def add_camera(scene, frame):
    scene.render.resolution_x = 1920
    scene.render.resolution_y = 1080
    scene.render.resolution_percentage = 100
    cam = bpy.data.cameras.new("Flank • 16:9")
    cam.sensor_fit = "HORIZONTAL"
    cam.lens = cam.sensor_width * 0.5 * VERTICAL_FOCAL_SCALE * 9 / 16
    cam.clip_start = 0.04
    cam.clip_end = 200
    camera = bpy.data.objects.new("Station 07 • tick 227", cam)
    camera.matrix_world = placement(frame["camera"]) @ Matrix.Rotation(pi / 2, 4, "X")
    scene.collection.objects.link(camera)
    scene.camera = camera


def weld(mesh):
    # The GLB uses split face corners. Keep adjoining edges selectable in Edit mode.
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.000001)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def layout(frame):
    scene = bpy.context.scene
    add_camera(scene, frame)
    models = {c.name: list(c.objects) for c in scene.collection.children}
    for objects in models.values():
        for obj in objects:
            weld(obj.data)
    used = set()
    for model, *pose in frame["draws"]:
        if model == "sky":
            continue
        key = "porter" if model.startswith("porter_") else model
        transform = placement(pose) @ Matrix.Scale(pose[5], 4)
        if pose[6] == TOOL_LAYER:
            transform = placement(frame["camera"]) @ transform
        for source in models[key]:
            obj = source
            if key in used:
                obj = source.copy()
                bpy.data.collections[key].objects.link(obj)
            obj.matrix_world = transform
        used.add(key)
    for name in set(models) - used:
        bpy.data.collections[name].hide_viewport = True
        bpy.data.collections[name].hide_render = True
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            view = area.spaces.active
            view.region_3d.view_perspective = "CAMERA"
            view.shading.light = "FLAT"
            view.shading.color_type = "VERTEX"
            view.overlay.show_overlays = False
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "FLAT"
    scene.display.shading.color_type = "VERTEX"
    scene.view_settings.view_transform = "Standard"
