"""Model the rifle's spent casing. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_casing.py -- [--preview DIR]

Writes to etc/art/casing: SM_Casing.glb (the mesh) and Casing.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_casing.py in the Unreal editor to import it.

An empty bottlenecked 12.7 mm case at real scale, 9.9 cm long. Centimetres, +Z toward the open mouth, origin at the
middle. Material slot: Brass.
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "casing"))
LENGTH = 9.9
SEGMENTS = 32

# (height above the base, radius), from the middle of the base, up the outside, over the lip and down the inside.
PROFILE = [
    (0.06, 0.0), (0.06, 0.08), (0.02, 0.14), (0.02, 0.38), (0.06, 0.40), (0.06, 0.44), (0.0, 0.46),  # Struck primer.
    (0.0, 0.96), (0.06, 1.02), (0.20, 1.02), (0.24, 0.98),  # Rim.
    (0.26, 0.87), (0.44, 0.87), (0.62, 1.01),  # Extractor groove.
    (7.55, 0.91), (7.70, 0.89), (8.20, 0.73), (8.32, 0.71),  # Body and shoulder.
    (LENGTH - 0.02, 0.71), (LENGTH, 0.69), (LENGTH, 0.67), (LENGTH - 0.02, 0.65),  # Neck and lip.
    (8.25, 0.65), (7.60, 0.82), (1.4, 0.88), (1.2, 0.0),  # Inside.
]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0  # No .blend1 backups.
scene = bpy.context.scene

brass = bpy.data.materials.new("Brass")
brass.use_nodes = True
shader = next(n for n in brass.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
shader.inputs["Base Color"].default_value = (0.78, 0.50, 0.18, 1)
shader.inputs["Metallic"].default_value = 1.0
shader.inputs["Roughness"].default_value = 0.28

verts = [(r * math.cos(a), r * math.sin(a), z - LENGTH / 2)
         for z, r in PROFILE for a in (2 * math.pi * i / SEGMENTS for i in range(SEGMENTS))]
faces = [(ring * SEGMENTS + i, ring * SEGMENTS + (i + 1) % SEGMENTS, (ring + 1) * SEGMENTS + (i + 1) % SEGMENTS, (ring + 1) * SEGMENTS + i)
         for ring in range(len(PROFILE) - 1) for i in range(SEGMENTS)]
mesh = bpy.data.meshes.new("SM_Casing")
mesh.from_pydata(verts, [], faces)
bm = bmesh.new()
bm.from_mesh(mesh)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)  # The two ends of the profile close to a point.
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
bm.to_mesh(mesh)
bm.free()
mesh.materials.append(brass)
mesh.shade_smooth()
mesh.set_sharp_from_angle(angle=math.radians(30))
casing = bpy.data.objects.new("SM_Casing", mesh)
scene.collection.objects.link(casing)

# The material has no textures; the importer still wants a UV set for tangents.
bpy.context.view_layer.objects.active = casing
casing.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.002)
bpy.ops.object.mode_set(mode="OBJECT")
print("CASING: %d faces, size %s cm" % (len(mesh.polygons), tuple(round(d, 2) for d in casing.dimensions)))


def preview(folder):
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.58, 0.7, 1)
    scene.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4
    sun.rotation_euler = (0.7, 0.3, 0.6)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    for obj in (sun, camera):
        scene.collection.objects.link(obj)
    scene.camera = camera
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    scene.render.resolution_x = scene.render.resolution_y = 600
    camera.data.angle = math.radians(28)
    for name, eye in (("mouth", (18, -12, 14)), ("base", (18, 10, -14))):
        camera.location = eye
        camera.rotation_euler = (-Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(folder, f"{name}.png")
        bpy.ops.render.render(write_still=True)
    for obj in (sun, camera):
        bpy.data.objects.remove(obj)


if "--preview" in ARGS:
    preview(ARGS[ARGS.index("--preview") + 1])

# Metres for glTF, which Unreal reads back as centimetres.
os.makedirs(OUT, exist_ok=True)
mesh.transform(Matrix.Scale(0.01, 4))
bpy.ops.object.select_all(action="DESELECT")
casing.select_set(True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Casing.blend"), compress=True)
bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "SM_Casing.glb"), use_selection=True, export_format="GLB",
                          export_materials="EXPORT", export_image_format="NONE", export_animations=False)
print("CASING: written to", OUT)
