"""Model the sticky grenade. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_grenade.py -- [--preview DIR]

Writes to etc/art/grenade: SM_Grenade.glb (the mesh) and Grenade.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_grenade.py in the Unreal editor to import it.

An original design: three armoured plates spiral around a glowing core, held by clasps across the gaps and a collar at
each end. The core shows through the gaps and through a three-spoked port at the top. Centimetres, +Z up, origin at the
centre, 12 cm across. Material slots: Shell (blue lacquer), Metal (collars and clasps) and Core (the glow).
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "grenade"))
PLATES = 3
TWIST = 34.0  # Degrees a plate leans over from the equator to 60 degrees up.

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0  # No .blend1 backups.
scene = bpy.context.scene
parts = []

MATERIALS = {}
for slot, color, metallic, roughness, glow in (
    ("Shell", (0.012, 0.045, 0.32), 0.85, 0.24, 0.0),
    ("Metal", (0.09, 0.095, 0.11), 1.0, 0.38, 0.0),
    ("Core", (0.1, 0.45, 1.0), 0.0, 0.5, 6.0),
):
    material = bpy.data.materials.new(slot)
    material.use_nodes = True
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    shader.inputs["Emission Color"].default_value = (*color, 1)
    shader.inputs["Emission Strength"].default_value = glow
    MATERIALS[slot] = material


def add(verts, faces, slot, bevel=0.0, segments=2, smooth_angle=35):
    mesh = bpy.data.meshes.new("part")
    mesh.from_pydata(verts, [], faces)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("part", mesh)
    scene.collection.objects.link(obj)
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(40)
        bake_modifiers(obj)
    obj.data.shade_smooth()
    obj.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
    mod = obj.modifiers.new("normals", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    bake_modifiers(obj)
    obj.data.materials.clear()
    obj.data.materials.append(MATERIALS[slot])
    parts.append(obj)


def bake_modifiers(obj):
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    obj.modifiers.clear()
    obj.data = mesh


def on_ball(longitude, latitude, radius):
    lon, lat = math.radians(longitude), math.radians(latitude)
    return (radius * math.cos(lat) * math.cos(lon), radius * math.cos(lat) * math.sin(lon), radius * math.sin(lat))


def loft(rings, slot, close=True, **kwargs):
    """A solid through rings of points that all have the same count."""
    count = len(rings[0])
    verts = [p for ring in rings for p in ring]
    faces = [(r * count + i, r * count + (i + 1) % count, (r + 1) * count + (i + 1) % count, (r + 1) * count + i)
             for r in range(len(rings) - 1) for i in range(count)]
    if close:
        faces += [tuple(range(count)), tuple((len(rings) - 1) * count + i for i in range(count))]
    add(verts, faces, slot, **kwargs)


def lathe(profile, slot, segments=48, closed=False, **kwargs):
    """Turns [(z, radius)] around Z. closed joins the last point to the first (a ring)."""
    if closed:
        profile = profile + profile[:1]
    loft([[(r * math.cos(a), r * math.sin(a), z) for a in (2 * math.pi * i / segments for i in range(segments))] for z, r in profile],
         slot, close=not closed, **kwargs)


def plate(center, width, latitudes, radii, slot, bevel, columns=14, rows=20):
    """A curved slab of the shell, leaning over as it climbs. Its width narrows toward the ends."""
    verts, faces = [], []
    for radius in radii:
        for row in range(rows + 1):
            latitude = latitudes[0] + (latitudes[1] - latitudes[0]) * row / rows
            for column in range(columns + 1):
                across = column / columns - 0.5
                verts.append(on_ball(center + TWIST * latitude / 60 + across * width, latitude, radius))
    stride = columns + 1
    layer = stride * (rows + 1)
    for row in range(rows):
        for column in range(columns):
            a = row * stride + column
            faces.append((a, a + 1, a + 1 + stride, a + stride))
            faces.append((layer + a, layer + a + stride, layer + a + 1 + stride, layer + a + 1))
    edge = [c for c in range(columns)] + [r * stride + columns for r in range(rows)]
    edge += [rows * stride + c for c in range(columns, 0, -1)] + [r * stride for r in range(rows, 0, -1)]
    for a, b in zip(edge, edge[1:] + edge[:1]):
        faces.append((a, layer + a, layer + b, b))
    add(verts, faces, slot, bevel=bevel)


# The core.
lathe([(4.75 * math.sin(math.radians(a)), max(4.75 * math.cos(math.radians(a)), 1e-6)) for a in range(-90, 91, 6)], "Core", smooth_angle=180)

# Plates: an underplate with a narrower raised one on top, so each has a stepped edge.
spacing = 360 / PLATES
for i in range(PLATES):
    center = i * spacing
    plate(center, spacing - 17, (-57, 57), (5.0, 5.72), "Metal", 0.1)
    plate(center - 1, spacing - 30, (-51, 51), (5.6, 6.12), "Shell", 0.16)

# A clasp across each gap, on the equator, turned to follow the plates.
for i in range(PLATES):
    lon = math.radians((i + 0.5) * spacing)
    out = Vector((math.cos(lon), math.sin(lon), 0))
    side = Vector((-math.sin(lon), math.cos(lon), 0))
    turn = math.radians(-TWIST)
    across = side * math.cos(turn) + Vector((0, 0, 1)) * math.sin(turn)
    along = out.cross(across)

    def block(half_across, half_along, near, far, slot, bevel):
        rings = []
        for r, taper in ((near, 1.0), (far, 0.82)):
            rings.append([tuple(out * r + across * sa * half_across * taper + along * sl * half_along * taper) for sa, sl in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        loft(rings, slot, bevel=bevel)

    block(1.5, 0.62, 5.2, 6.28, "Metal", 0.12)
    block(0.62, 0.24, 6.0, 6.36, "Core", 0.05)  # An indicator light on it.

# Collars. The top one is a port onto the core, behind three spokes; the bottom one is closed.
for top in (1, -1):
    profile = [(4.35, 3.55), (4.75, 3.62), (5.35, 3.2), (5.75, 2.75), (5.78, 2.3), (5.5, 2.12), (4.2, 2.05), (4.2, 3.3)]
    lathe([(z * top, r) for z, r in profile], "Metal", closed=True, bevel=0.07)
lathe([(4.6, 1e-6), (4.6, 2.15), (5.0, 2.1), (5.3, 1.3), (5.38, 1e-6)], "Core")
for i in range(3):
    a = math.radians(i * 120 + 30)
    out, side = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
    rings = [[tuple(out * r + side * s * w + Vector((0, 0, z))) for s, z in ((-1, 5.0), (1, 5.0), (0.7, top), (-0.7, top))]
             for r, w, top in ((0.1, 0.3, 5.72), (2.4, 0.42, 5.62))]
    loft(rings, "Metal", bevel=0.05)
lathe([(5.0, 1e-6), (5.0, 0.72), (5.72, 0.62), (5.84, 0.45), (5.84, 1e-6)], "Metal", segments=24, bevel=0.04)
lathe([(-4.4, 1e-6), (-4.4, 2.15), (-5.45, 2.15), (-5.6, 1.9), (-5.6, 1.25), (-5.2, 1.15), (-5.2, 1e-6)], "Metal", segments=48, bevel=0.05)

bpy.ops.object.select_all(action="DESELECT")
for obj in parts:
    obj.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
grenade = parts[0]
grenade.name = grenade.data.name = "SM_Grenade"
bm = bmesh.new()
bm.from_mesh(grenade.data)
bmesh.ops.triangulate(bm, faces=bm.faces)
bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-6], context="FACES")
bm.to_mesh(grenade.data)
bm.free()
# The materials don't use textures; the importer still wants a UV set for tangents.
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.002)
bpy.ops.object.mode_set(mode="OBJECT")
size = [max(v.co[i] for v in grenade.data.vertices) - min(v.co[i] for v in grenade.data.vertices) for i in range(3)]
print("GRENADE: %d triangles, slots %s, size %.1f x %.1f x %.1f cm" % (len(grenade.data.polygons), [m.name for m in grenade.data.materials], *size))


def preview(folder):
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.58, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.5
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
    scene.render.resolution_x = scene.render.resolution_y = 700
    camera.data.angle = math.radians(28)
    for name, eye in (("front", (30, -14, 12)), ("top", (12, 10, 32)), ("bottom", (22, 12, -26))):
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
grenade.data.transform(Matrix.Scale(0.01, 4))
bpy.ops.object.select_all(action="DESELECT")
grenade.select_set(True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Grenade.blend"), compress=True)
bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "SM_Grenade.glb"), use_selection=True, export_format="GLB",
                          export_materials="EXPORT", export_image_format="NONE", export_animations=False)
print("GRENADE: written to", OUT)
