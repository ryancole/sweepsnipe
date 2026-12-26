"""Model the rifle and bake its textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_rifle.py -- [--no-bake] [--preview DIR]

Writes to etc/art/rifle: SM_Rifle.glb (the whole rifle), the same rifle in the pieces the reload moves (SM_Rifle_Frame.glb,
SM_Rifle_Bolt.glb and SM_Rifle_Magazine.glb, all with the rifle's origin), T_Rifle_Mask.png (R ambient occlusion, G edge
wear, B grain), T_Rifle_Normal.png (surface grain, OpenGL green) and Rifle.blend (to look at; edits there are lost on the
next run).
Then run scripts/editor/create_rifle.py in the Unreal editor to import them.

An original anti-materiel rifle, about 1.9 m long. Everything below is in Unreal's axes and centimetres: +X forward,
+Y right, +Z up, origin at the grip. Material slots: Body (painted chassis), Metal, Polymer, Marking, Screen (the thermal
display) and Lens (scope glass).
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "rifle")
OUT = os.path.normpath(OUT)
TEXTURE_SIZE = 4096
BARREL_Z = 4.5
SCOPE_Z = 16.0

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0  # No .blend1 backups.
scene = bpy.context.scene
parts = []

# Which piece each part belongs to. Parts are filed under current_piece as they're finished.
FRAME, BOLT, MAGAZINE = range(3)
PIECES = {FRAME: "SM_Rifle_Frame", BOLT: "SM_Rifle_Bolt", MAGAZINE: "SM_Rifle_Magazine"}
current_piece = FRAME

MATERIALS = {}
for slot, color, metallic, roughness in (
    ("Body", (0.060, 0.068, 0.062), 0.0, 0.5),
    ("Metal", (0.10, 0.10, 0.11), 1.0, 0.35),
    ("Polymer", (0.018, 0.018, 0.020), 0.0, 0.7),
    ("Marking", (0.6, 0.6, 0.55), 0.0, 0.6),
    ("Screen", (0.05, 0.5, 0.1), 0.0, 0.2),
    ("Lens", (0.05, 0.04, 0.10), 1.0, 0.03),
):
    material = bpy.data.materials.new(slot)
    material.use_nodes = True
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    MATERIALS[slot] = material


# ---- Building blocks. Points are (x, y, z) in Unreal axes; Blender is right-handed, so Y flips on the way in. ----

def mesh_object(verts, faces):
    mesh = bpy.data.meshes.new("part")
    mesh.from_pydata([(x, -y, z) for x, y, z in verts], [], faces)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("part", mesh)
    scene.collection.objects.link(obj)
    return obj


def bake_modifiers(obj):
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    obj.modifiers.clear()
    obj.data = mesh


def finish(obj, slot, bevel=0.0, cuts=(), segments=2, smooth_angle=35):
    """Subtracts the cutters, rounds the edges, sets the shading and files the part under its material."""
    for cutter in cuts:
        mod = obj.modifiers.new("cut", "BOOLEAN")
        mod.operation = "DIFFERENCE"
        mod.solver = "EXACT"
        mod.object = cutter
    if cuts:
        bake_modifiers(obj)
        for cutter in cuts:
            bpy.data.objects.remove(cutter)
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
        bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(0.5), verts=bm.verts, edges=bm.edges)
        bm.to_mesh(obj.data)
        bm.free()
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(32)
        mod.use_clamp_overlap = True
        bake_modifiers(obj)
    bm = bmesh.new()  # Slivers left by the cuts and bevels have no usable normals.
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-3)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.shade_smooth()
    obj.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
    mod = obj.modifiers.new("normals", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    bake_modifiers(obj)
    obj.data.materials.clear()
    obj.data.materials.append(MATERIALS[slot])
    for polygon in obj.data.polygons:
        polygon.material_index = 0
    piece = obj.data.attributes.new("piece", "INT", "POINT")
    piece.data.foreach_set("value", [current_piece] * len(obj.data.vertices))
    parts.append(obj)
    return obj


def loft(rings, close=True):
    """A closed solid through rings of points that all have the same count."""
    count = len(rings[0])
    verts = [p for ring in rings for p in ring]
    faces = []
    for r in range(len(rings) - 1):
        for i in range(count):
            j = (i + 1) % count
            faces.append((r * count + i, r * count + j, (r + 1) * count + j, (r + 1) * count + i))
    if close:
        faces.append(tuple(range(count)))
        faces.append(tuple((len(rings) - 1) * count + i for i in range(count)))
    return mesh_object(verts, faces)


def box(x, y, z):
    return loft([[(cx, y[0], z[0]), (cx, y[1], z[0]), (cx, y[1], z[1]), (cx, y[0], z[1])] for cx in x])


def side(profile, y):
    """A side-view outline [(x, z)] extruded across Y."""
    return loft([[(px, cy, pz) for px, pz in profile] for cy in y])


def section(profile, x):
    """A cross-section [(y, z)] extruded along X."""
    return loft([[(cx, py, pz) for py, pz in profile] for cx in x])


def symmetric(half):
    """Mirrors the right half [(y, z)] of a cross-section, listed bottom to top."""
    return half + [(-y, z) for y, z in reversed(half)]


def on_axis(axis, center, along, radius, angle):
    c, s = radius * math.cos(angle), radius * math.sin(angle)
    offset = {"x": (along, c, s), "y": (c, along, s), "z": (c, s, along)}[axis]
    return tuple(a + b for a, b in zip(center, offset))


def lathe(profile, axis="x", center=(0, 0, 0), segments=64, closed=False):
    """Turns [(along, radius)] around an axis. closed joins the last point to the first (a tube wall)."""
    rings = [[on_axis(axis, center, a, max(r, 1e-6), 2 * math.pi * i / segments) for i in range(segments)] for a, r in profile]
    if closed:
        return loft(rings + [rings[0]], close=False)
    return loft(rings)


def rod(axis, along, radius, center=(0, 0, 0), chamfer=0.1, segments=40):
    a, b = along
    c = min(chamfer, radius * 0.5, (b - a) * 0.45)
    if c <= 0:
        return lathe([(a, radius), (b, radius)], axis, center, segments)
    return lathe([(a, radius - c), (a + c, radius), (b - c, radius), (b, radius - c)], axis, center, segments)


def knurled(axis, along, radius, center=(0, 0, 0), ribs=36, depth=0.09, chamfer=0.12):
    """A grip ring with straight ribs."""
    a, b = along
    rings = []
    for at, inset in ((a, chamfer), (a + chamfer, 0), (b - chamfer, 0), (b, chamfer)):
        ring = []
        for i in range(ribs * 4):
            r = radius - inset - (depth if i % 4 >= 2 else 0)
            ring.append(on_axis(axis, center, at, r, 2 * math.pi * i / (ribs * 4)))
        rings.append(ring)
    return loft(rings)


def tube(points, radius, segments=14, steps=10):
    """A cable through the points (Catmull-Rom)."""
    pts = [Vector(p) for p in points]
    pts = [2 * pts[0] - pts[1]] + pts + [2 * pts[-1] - pts[-2]]
    path = []
    for i in range(1, len(pts) - 2):
        p0, p1, p2, p3 = pts[i - 1:i + 3]
        for s in range(steps):
            t = s / steps
            path.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    path.append(pts[-2])
    rings = []
    up = None
    for i, p in enumerate(path):
        forward = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        up = forward.orthogonal() if up is None else (up - forward * up.dot(forward))
        up.normalize()
        right = forward.cross(up)
        rings.append([tuple(p + radius * (math.cos(a) * up + math.sin(a) * right)) for a in (2 * math.pi * k / segments for k in range(segments))])
    return loft(rings)


def screw(axis, center, facing=1, radius=0.42, slot="Metal"):
    """A socket-head screw: center is where the head meets the surface."""
    head = rod(axis, sorted((-0.3 * facing, 0.16 * facing)), radius, center, 0.06, 24)
    socket = rod(axis, sorted((0.0, 0.5 * facing)), radius * 0.5, center, 0, 6)
    finish(head, slot, 0, [socket])


def hexagon_slot(x, z, half_height, y):
    """A long slot with pointed ends, cut across Y."""
    h = half_height
    return side([(x[0], z), (x[0] + h, z - h), (x[1] - h, z - h), (x[1], z), (x[1] - h, z + h), (x[0] + h, z + h)], y)


def rounded(half_width, z, corner, steps=5):
    """A rounded rectangle cross-section."""
    points = []
    for cy, cz, start in ((half_width - corner, z[0] + corner, -90), (half_width - corner, z[1] - corner, 0),
                          (-half_width + corner, z[1] - corner, 90), (-half_width + corner, z[0] + corner, 180)):
        for i in range(steps + 1):
            a = math.radians(start + 90 * i / steps)
            points.append((cy + corner * math.cos(a), cz + corner * math.sin(a)))
    return points


def lens(x, radius, bulge, facing, y=0.0, z=SCOPE_Z, segments=64, rings=14):
    """A domed glass disc facing +X or -X. UVs are the disc as seen from the front, 0..1."""
    sphere = (radius * radius + bulge * bulge) / (2 * bulge)
    verts = [(x + facing * bulge, y, z)]
    for r in range(1, rings + 1):
        d = radius * r / rings
        depth = math.sqrt(sphere * sphere - d * d) - (sphere - bulge)
        verts += [(x + facing * depth, y + d * math.cos(a), z + d * math.sin(a)) for a in (2 * math.pi * i / segments for i in range(segments))]
    faces = [(0, 1 + i, 1 + (i + 1) % segments) for i in range(segments)]
    for r in range(rings - 1):
        a, b = 1 + r * segments, 1 + (r + 1) * segments
        faces += [(a + i, b + i, b + (i + 1) % segments, a + (i + 1) % segments) for i in range(segments)]
    obj = mesh_object(verts, faces)
    mesh = obj.data
    if sum(p.normal.x for p in mesh.polygons) * facing < 0:
        mesh.flip_normals()
    uv = mesh.uv_layers.new(name="UVMap")
    for loop in mesh.loops:
        p = mesh.vertices[loop.vertex_index].co
        uv.data[loop.index].uv = (0.5 + 0.5 * (-p.y - y) / radius, 0.5 + 0.5 * (p.z - z) / radius)
    mesh.shade_smooth()
    mesh.materials.append(MATERIALS["Lens"])
    unwrapped.append(obj)


unwrapped = []  # Parts with their own 0..1 UVs, left out of the texture atlas.


# ---- Receiver ----

upper = symmetric([(2.4, -0.2), (3.3, 0.9), (3.3, 7.0), (2.2, 9.0)])
finish(section(upper, (-12, 42)), "Body", 0.14, [
    side([(13.5, 3.4), (26.5, 3.4), (26.5, 6.4), (25.7, 7.2), (14.3, 7.2), (13.5, 6.4)], (-1.6, 5)),  # Ejection port, deep enough to show the chamber with the bolt back.
    hexagon_slot((-2.8, 11.6), 5.7, 1.4, (2.45, 5)),  # Channel the bolt handle runs in, tall enough to lift it.
    side([(-8, 1.9), (9, 1.9), (10.5, 3.4), (10.5, 5.9), (-6.5, 5.9), (-8, 4.4)], (-5, -3.12)),  # Panels, left side.
    side([(13, 1.9), (36, 1.9), (37.5, 3.4), (37.5, 6.2), (14.5, 6.2), (13, 4.7)], (-5, -3.12)),
    side([(29, 1.9), (37.5, 1.9), (37.5, 6.2), (29, 6.2)], (3.12, 5)),
])
lower = [(-12, 1), (-12, -1.2), (-9.5, -2.8), (5.5, -2.8), (6.6, -5.6), (19.4, -5.6), (20.6, -2.4), (30, -1.2), (32, 1)]
well = lambda: side([(6.95, -1.1), (18.75, -1.1), (19.1, -7.5), (7.35, -7.5)], (-2.45, 2.45))  # Raked like the magazine.
finish(side(lower, (-2.75, 2.75)), "Body", 0.18, [well()])
finish(side([(5.9, -5.0), (6.2, -6.2), (19.8, -6.2), (19.9, -5.0)], (-3.1, 3.1)), "Body", 0.15, [well()])  # Magazine well lip.
for x, z in ((-9.2, 0.2), (3.4, -1.4), (22.6, -0.6), (39.5, 1.6)):  # Take-down pins, through both sides.
    finish(rod("y", (-3.42, 3.42) if z > 1 else (-2.95, 2.95), 0.5, (x, 0, z), 0.08, 24), "Metal")
for x in (15, 35.8):
    screw("y", (x, -3.12, 4.05), -1, 0.38)

# Safety lever and magazine release, left side.
finish(rod("y", (-3.4, -2.6), 0.85, (-3.5, 0, -0.9), 0.12, 28), "Metal")
finish(side([(-3.8, -0.4), (-3.4, -1.4), (0.3, -0.9), (0.5, -0.5), (0.2, -0.2)], (-3.75, -3.2)), "Metal", 0.1)
finish(side([(3.9, -3.2), (5.3, -3.2), (5.9, -5.6), (5.0, -6.4), (4.4, -6.0)], (-1.1, 1.1)), "Metal", 0.12)

# Top rail: a dovetail strip with cross slots.
finish(section(symmetric([(1.25, 8.8), (1.25, 9.7)]), (-11, 77)), "Metal", 0.05)
tooth = symmetric([(1.35, 9.55), (1.95, 10.05), (1.6, 10.55)])
for i in range(88):
    x = -11 + i
    finish(section(tooth, (x + 0.05, x + 0.62)), "Metal", 0.04, segments=1)

# ---- Bolt: the body in the port and the handle on the right side, swept back and down, with a round knob. It turns about
# the body's axis and slides back. ----

current_piece = BOLT
finish(rod("x", (12.5, 27.5), 1.75, (0, 0.55, 5.2), 0.1), "Metal")
for i in range(4):
    finish(rod("x", (15 + i * 2.6, 15.5 + i * 2.6), 1.86, (0, 0.55, 5.2), 0.05), "Metal")
finish(rod("y", (2.0, 4.5), 0.75, (9.2, 0, 5.2), 0.1, 28), "Metal")
finish(tube([(9.2, 4.0, 5.2), (9.1, 5.4, 5.1), (8.5, 7.0, 4.3), (7.9, 8.4, 3.2)], 0.52, 20), "Metal")
knob = [(-1.25, 0.55), (-1.1, 0.9), (-0.6, 1.2), (0.2, 1.32), (0.9, 1.1), (1.25, 0.6)]
finish(lathe(knob, "y", (7.7, 9.0, 2.8), 40), "Polymer")
current_piece = FRAME

# ---- Grip, trigger, magazine ----

grip = [(-5.4, -2.4), (2.3, -2.4), (2.0, -4.2), (0.9, -5.6), (1.0, -7.2), (0.0, -8.4), (0.0, -10.0), (-1.2, -11.6),
        (-1.7, -14.2), (-8.6, -14.8), (-8.4, -12.5), (-6.9, -8.5), (-6.4, -5.2), (-7.6, -3.4)]
finish(side(grip, (-1.75, 1.75)), "Polymer", 0.85, segments=5)
finish(side([(-9.0, -14.5), (-1.5, -13.9), (-1.7, -14.9), (-8.8, -15.5)], (-1.9, 1.9)), "Metal", 0.2)  # Grip cap.
guard = [(1.8, -2.6), (1.4, -5.4), (2.4, -6.7), (6.0, -6.7), (6.85, -5.4), (6.85, -2.6)]
hole = [(2.4, -2.0), (2.1, -5.3), (2.8, -6.15), (5.8, -6.15), (6.3, -5.2), (6.3, -2.0)]
finish(side(guard, (-0.95, 0.95)), "Body", 0.12, [side(hole, (-3, 3))])
finish(side([(3.3, -2.2), (4.6, -2.2), (4.3, -3.4), (4.5, -4.6), (5.2, -5.5), (4.7, -5.7), (3.9, -4.8), (3.5, -3.6)], (-0.45, 0.45)), "Metal", 0.14)

current_piece = MAGAZINE
magazine = [(7.15, -2.3), (18.45, -2.3), (19.2, -17.0), (8.4, -17.0)]
finish(side(magazine, (-2.35, 2.35)), "Polymer", 0.35, [
    box((7.9, 20), (-1.15, 1.15), (-4.0, -1)),  # Open top between the feed lips, showing the first round.
] + [
    side([(9.2 + i * 2.7, -7.6), (10.7 + i * 2.7, -7.6), (11.3 + i * 2.7, -15.6), (9.8 + i * 2.7, -15.6)], ys)
    for i in range(3) for ys in ((-4, -2.15), (2.15, 4))
], segments=3)
finish(side([(7.8, -16.8), (19.8, -16.8), (19.9, -18.0), (19.3, -18.6), (8.3, -18.6), (7.8, -18.0)], (-2.75, 2.75)), "Polymer", 0.25)
round_profile = [(8.2, 0.85), (8.3, 0.95), (8.6, 0.95), (8.7, 0.82), (8.9, 0.82), (9.1, 0.95), (14.6, 0.9), (15.2, 0.62), (15.9, 0.6), (17.2, 0.4), (18.2, 0.08)]
finish(lathe(round_profile, "x", (0, 0, -2.55), 32), "Metal")
current_piece = FRAME

# ---- Stock: an open frame with a riser and a ribbed pad ----

frame = [(-11, 8.2), (-11, -0.8), (-16, -1.6), (-27, -4.8), (-40, -9.4), (-46.5, -9.8), (-46.5, 8.6), (-24, 8.6)]
window = [(-18, 4.2), (-18, 1.6), (-28, -1.6), (-37.5, -5.0), (-40.8, -5.0), (-40.8, 4.2)]
finish(side(frame, (-2.5, 2.5)), "Body", 0.35, [
    side(window, (-6, 6)),
    side([(-44.8, -8), (-42.6, -8), (-42.6, 6.6), (-44.8, 6.6)], (-6, -2.3)),
    side([(-44.8, -8), (-42.6, -8), (-42.6, 6.6), (-44.8, 6.6)], (2.3, 6)),
], segments=3)
finish(box((-15.5, -10.5), (-3.0, 3.0), (-0.9, 8.4)), "Body", 0.3, segments=3)  # Hinge block.
finish(rod("z", (-1.3, 8.9), 0.7, (-13.2, -3.0, 0), 0.12, 28), "Metal")
for x in (-36, -26):  # Riser posts.
    finish(rod("z", (8, 10), 0.6, (x, 0, 0), 0.05, 24), "Metal")
cheek = lambda grow: rounded(2.5 + grow, (9.1, 11.9 + grow * 0.4), 1.1)
finish(loft([[(x, y, z) for y, z in cheek(g)] for x, g in ((-41, -0.5), (-40.2, 0), (-22, 0), (-19.6, -0.7))]), "Polymer", 0)
finish(knurled("y", (2.4, 3.6), 1.05, (-31, 0, 6.6), 22), "Metal")  # Riser lock.
finish(box((-48.2, -46.2), (-2.7, 2.7), (-10.0, 8.8)), "Metal", 0.2)
pad = [(-48, 9.2), (-50.6, 9.0), (-51.6, 7.0), (-51.2, 0), (-51.6, -7.5), (-50.8, -10.2), (-48, -10.4)]
finish(side(pad, (-2.9, 2.9)), "Polymer", 0.55, [box((-50.2 + i * 0.75, -49.85 + i * 0.75), ys, (-9, 7.8)) for i in range(3) for ys in ((-4, -2.65), (2.65, 4))], segments=4)
finish(rod("y", (-3.1, 3.1), 0.75, (-20.2, 0, 6.4), 0.1, 28), "Metal")  # Sling socket.

# ---- Handguard, barrel, muzzle brake ----

octagon = symmetric([(1.7, 0.3), (3.4, 2.0), (3.4, 6.9), (2.0, 8.9)])
vents = [rod("x", (40, 80), 2.75, (0, 0, BARREL_Z), 0, 40)]
for i in range(4):
    vents.append(hexagon_slot((45.4 + i * 7.8, 51.2 + i * 7.8), BARREL_Z, 0.95, (-6, 6)))
for i in range(3):
    vents.append(box((49 + i * 7.8, 53.4 + i * 7.8), (-0.6, 0.6), (-1, 2.5)))
finish(section(octagon, (42.2, 78)), "Body", 0.14, vents)
finish(section(symmetric([(1.9, 0.0), (3.6, 1.8), (3.6, 7.0), (2.1, 9.05)]), (41.4, 43.4)), "Metal", 0.12)  # Barrel nut plate.
finish(section(symmetric([(1.6, 0.4), (3.3, 2.1), (3.3, 6.8), (2.0, 8.7)]), (77.6, 79)), "Polymer", 0.14,
       [rod("x", (75, 82), 2.3, (0, 0, BARREL_Z), 0, 40)])
for x in (44.2, 76.6):
    for facing in (-1, 1):
        screw("y", (x, 3.4 * facing, 6.2), facing, 0.36)

barrel = [(30, 2.1), (58, 2.1), (62, 1.95), (80, 1.9), (83, 1.75), (118, 1.55), (118.4, 1.75), (120.6, 1.75), (121, 1.5), (127, 1.5)]
flutes = []
for i in range(8):
    a = 2 * math.pi * i / 8
    c = (0, 2.05 * math.cos(a), BARREL_Z + 2.05 * math.sin(a))
    flutes.append(lathe([(84.5, 0.05), (86.5, 0.55), (113.5, 0.5), (115.5, 0.05)], "x", c, 16))
finish(lathe(barrel, "x", (0, 0, BARREL_Z), 64), "Metal", 0, flutes, smooth_angle=30)

ring = lambda x, w, h: [(x, y, z) for y, z in rounded(w, (BARREL_Z - h, BARREL_Z + h), 0.7)]
ports = [rod("x", (120, 142), 0.75, (0, 0, BARREL_Z), 0, 32), lathe([(137.2, 0.7), (138.6, 1.6)], "x", (0, 0, BARREL_Z), 32)]
for i in range(3):  # Side ports, raked back.
    x = 126.6 + i * 3.6
    ports.append(side([(x, BARREL_Z - 1.55), (x + 1.7, BARREL_Z - 1.55), (x + 0.9, BARREL_Z + 1.55), (x - 0.8, BARREL_Z + 1.55)], (-6, 6)))
for i in range(4):  # Top vents.
    ports.append(box((126.4 + i * 2.7, 127.4 + i * 2.7), (-0.9, 0.9), (BARREL_Z + 1.9, BARREL_Z + 5)))
finish(loft([ring(121.6, 1.9, 1.9), ring(124.4, 3.1, 2.6), ring(137.2, 3.3, 2.7), ring(138, 2.9, 2.3)]), "Metal", 0.1, ports)

# ---- Bipod, folded forward under the barrel ----

finish(side([(66, 0.8), (65.4, -1.6), (72.4, -1.6), (74, 0.8)], (-2.0, 2.0)), "Metal", 0.2)
finish(rod("y", (-3.1, 3.1), 0.75, (70.6, 0, -1.4), 0.12, 28), "Metal")
for s in (-1, 1):
    y = 2.35 * s
    finish(box((69.2, 74.6), (y - 0.75, y + 0.75), (-2.3, -0.4)), "Body", 0.2)
    finish(rod("x", (74, 90), 0.72, (0, y, -1.35), 0.1, 28), "Body")
    finish(knurled("x", (88.6, 91), 0.92, (0, y, -1.35), 20, 0.07), "Metal")
    finish(rod("x", (90.5, 101), 0.5, (0, y, -1.35), 0.08, 24), "Metal")
    finish(lathe([(100.4, 0.6), (101.2, 0.95), (102.8, 1.0), (103.6, 0.6)], "x", (0, y, -1.35), 28), "Polymer")

# ---- Scope ----

axis = (0, 0, SCOPE_Z)
# Eyepiece: an open cup with the glass set back inside its rim.
eyepiece = [(-10.2, 1.0), (-10.2, 2.9), (-11.4, 2.92), (-11.6, 2.98), (-11.6, 3.18), (-11.3, 3.32), (-7.4, 3.32), (-7.1, 3.12),
            (-4.6, 3.05), (-2.6, 2.35), (-2.2, 2.1), (-2.2, 1.0)]
finish(lathe(eyepiece, "x", axis, 96, closed=True), "Body")
finish(lathe([(-11.75, 2.93), (-11.75, 3.3), (-11.5, 3.42), (-10.2, 3.42), (-10.2, 2.93)], "x", axis, 96, closed=True), "Polymer")
finish(knurled("x", (-6.4, -4.2), 3.28, axis, 48, 0.12), "Polymer")
lens(-10.95, 2.92, 0.42, -1)
finish(lathe([(-2.6, 2.1), (9, 2.1), (9.3, 2.0), (15.7, 2.0), (16, 2.1), (25.5, 2.1), (27.5, 2.35), (32.5, 3.7), (33.2, 3.85), (40.2, 3.85),
              (40.5, 3.7), (40.5, 3.42), (38.2, 3.36), (38.2, 1.0), (-2.6, 1.0)], "x", axis, 96, closed=True), "Body")
finish(lathe([(39.4, 3.44), (39.4, 4.0), (39.6, 4.1), (41.0, 4.1), (41.2, 4.0), (41.2, 3.44)], "x", axis, 96, closed=True), "Metal")
finish(knurled("x", (33.6, 35.6), 3.98, axis, 60, 0.1), "Polymer")
lens(38.6, 3.4, 0.45, 1)
# Turrets: elevation on top, windage right, focus left.
finish(section(symmetric([(1.6, SCOPE_Z - 2.5), (2.6, SCOPE_Z - 1.5), (2.6, SCOPE_Z + 1.5), (1.6, SCOPE_Z + 2.5)]), (9.6, 15.4)), "Body", 0.3, segments=3)
for axis_name, direction, height, r in (("z", 1, 2.3, 1.5), ("y", 1, 1.7, 1.35), ("y", -1, 1.4, 1.5)):
    base = 2.4
    span = lambda a, b: tuple(sorted((direction * a, direction * b)))
    turret = (12.5, 0, SCOPE_Z)
    finish(rod(axis_name, span(base, base + 0.7), r + 0.12, turret, 0.08, 48), "Metal")
    finish(knurled(axis_name, span(base + 0.6, base + 0.6 + height), r, turret, 30, 0.1), "Polymer")
    finish(rod(axis_name, span(base + 0.5 + height, base + 0.72 + height), r - 0.35, turret, 0.08, 40), "Metal")
    for i in range(20):  # Click marks around the base ring.
        a = 2 * math.pi * i / 20
        p = on_axis(axis_name, turret, direction * (base + 0.35), r + 0.12, a)
        half = 0.035
        depth = 0.025
        finish(box(*[(c - (0.2 if n == axis_name and i % 5 == 0 else 0.12 if n == axis_name else half), c + (0.2 if n == axis_name and i % 5 == 0 else 0.12 if n == axis_name else half)) for n, c in zip("xyz", p)]), "Marking")
# Rings: clamp the tube to the rail.
for x in (3.0, 21.0):
    finish(section([(2.45, 9.7), (2.45, 11.0), (1.7, 11.9), (1.7, 13.2), (3.0, 14.6), (3.0, SCOPE_Z - 0.08), (-3.0, SCOPE_Z - 0.08), (-3.0, 14.6),
                    (-1.7, 13.2), (-1.7, 11.9), (-2.45, 11.0), (-2.45, 9.7)], (x, x + 3.4)), "Metal", 0.14, [rod("x", (x - 2, x + 6), 2.08, axis, 0, 48)])
    cap = [(3.0, SCOPE_Z + 0.08), (3.0, SCOPE_Z + 0.9)] + [(2.62 * math.cos(math.radians(a)), SCOPE_Z + 2.62 * math.sin(math.radians(a))) for a in range(30, 151, 10)] + [(-3.0, SCOPE_Z + 0.9), (-3.0, SCOPE_Z + 0.08)]
    finish(section(cap, (x, x + 3.4)), "Metal", 0.1, [rod("x", (x - 2, x + 6), 2.08, axis, 0, 48)])
    for sx in (x + 0.85, x + 2.55):
        for sy in (-2.68, 2.68):
            screw("z", (sx, sy, SCOPE_Z + 0.9), 1, 0.27)
    finish(rod("y", (-3.0, 3.0), 0.55, (x + 1.7, 0, 10.35), 0.1, 6), "Metal")  # Cross bolt.

# ---- Thermal display beside the eyepiece ----

SX, SY, SZ = -15.3, -6.85, 9.75  # Screen centre.
SCREEN_W, SCREEN_H = 6.4, 4.0
shell = [(-10.75, 6.9), (-10.25, 6.4), (-3.45, 6.4), (-2.95, 6.9), (-2.95, 12.3), (-3.65, 13.1), (-10.05, 13.1), (-10.75, 12.3)]
finish(section(shell, (-16.0, -6.4)), "Body", 0.2, [
    loft([[(x, SY + sy * (SCREEN_W / 2 + g), SZ + sz * (SCREEN_H / 2 + g)) for sy, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
          for x, g in ((SX, 0.03), (-17, 0.55))]),
] + [box((-13.6 + i * 1.0, -13.15 + i * 1.0), (-9.6, -4.1), (12.65, 14)) for i in range(6)], segments=3)
hood = [(-10.95, 11.6), (-10.95, 12.4), (-10.15, 13.32), (-3.55, 13.32), (-2.75, 12.4), (-2.75, 11.6), (-3.05, 11.6), (-3.05, 12.25), (-3.7, 12.98), (-10.0, 12.98), (-10.65, 12.25), (-10.65, 11.6)]
finish(section(hood, (-17.6, -14.4)), "Polymer", 0.07)  # Sun hood.
quad = mesh_object([(SX - 0.02, SY - SCREEN_W / 2, SZ - SCREEN_H / 2), (SX - 0.02, SY + SCREEN_W / 2, SZ - SCREEN_H / 2),
                    (SX - 0.02, SY + SCREEN_W / 2, SZ + SCREEN_H / 2), (SX - 0.02, SY - SCREEN_W / 2, SZ + SCREEN_H / 2)], [(0, 1, 2, 3)])
if quad.data.polygons[0].normal.x > 0:
    quad.data.flip_normals()
layer = quad.data.uv_layers.new(name="UVMap")
for loop in quad.data.loops:  # The picture upright: U to the right, V up.
    p = quad.data.vertices[loop.vertex_index].co
    layer.data[loop.index].uv = (0.5 + (-p.y - SY) / SCREEN_W, 0.5 + (p.z - SZ) / SCREEN_H)
quad.data.materials.append(MATERIALS["Screen"])
unwrapped.append(quad)
for i in range(4):  # Buttons on the outside, a knob in front of them.
    finish(rod("y", (-10.98, -10.4), 0.42, (-13.9 + i * 1.35, 0, 8.0), 0.1, 24), "Polymer")
finish(knurled("y", (-11.7, -10.6), 0.95, (-9.0, 0, 10.6), 22, 0.07), "Metal")
for y in (-10.2, -3.5):  # Bezel screws.
    for z in (6.95, 12.35):
        if z < 10:
            screw("x", (-16.0, y, z), -1, 0.24)
# The sensor looking forward out of the housing.
sensor = (0, -7.0, 9.7)
finish(lathe([(-6.6, 1.0), (-6.6, 2.3), (-5.8, 2.5), (-1.2, 2.5), (-0.8, 2.3), (1.8, 2.3), (2.1, 2.15), (2.1, 1.9), (0.8, 1.8), (0.8, 1.0)], "x", sensor, 64, closed=True), "Body")
finish(knurled("x", (-4.6, -2.4), 2.66, sensor, 40, 0.1), "Polymer")
lens(1.0, 1.85, 0.25, 1, sensor[1], sensor[2], 48, 8)
# Bracket to the receiver, and the cable to the scope.
finish(section([(-3.3, 6.6), (-1.0, 6.6), (-1.0, 8.9), (-3.3, 8.9)], (-11.6, -7.0)), "Metal", 0.2)
finish(rod("x", (-6.5, -5.2), 0.62, (0, -3.9, 12.0), 0.1, 24), "Metal")
finish(tube([(-5.4, -3.9, 12.0), (-3.0, -4.2, 12.1), (0.5, -4.6, 12.4), (4.5, -4.4, 13.0), (8.0, -3.6, 14.0), (10.4, -2.4, 14.9)], 0.3), "Polymer")

# ---- Lettering ----

def text(body, size, x, z, y, left_side=True):
    """Flat lettering standing just proud of the receiver's side."""
    curve = bpy.data.curves.new("text", "FONT")
    curve.body = body
    curve.size = size
    curve.extrude = 0.015
    curve.resolution_u = 3
    obj = bpy.data.objects.new("text", curve)
    scene.collection.objects.link(obj)
    # From the left (-Y in Unreal, +Y in Blender) the muzzle is on the viewer's left, so the text runs toward -X.
    obj.matrix_world = Matrix(((-1, 0, 0, x), (0, 0, 1, -y), (0, 1, 0, z), (0, 0, 0, 1)))
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.transform(obj.matrix_world)
    bpy.data.objects.remove(obj)
    result = bpy.data.objects.new("text", mesh)
    scene.collection.objects.link(result)
    finish(result, "Marking")


text("SWEEP SNIPE", 1.5, 34.3, 3.9, -3.13)
text("12.7 LONG RANGE", 0.8, 34.3, 2.6, -3.13)


# ---- One mesh, one atlas ----

def join(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    objects[0].name = name
    return objects[0]


rifle = join(parts, "SM_Rifle")
while rifle.data.uv_layers:
    rifle.data.uv_layers.remove(rifle.data.uv_layers[0])
rifle.data.uv_layers.new(name="UVMap")
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, area_weight=0.0)
bpy.ops.uv.average_islands_scale()
bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=0.0008)
bpy.ops.object.mode_set(mode="OBJECT")


# ---- Baking ----

def bake():
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for device in prefs.devices:
            device.use = device.type == "OPTIX"
        scene.cycles.device = "GPU"
    except Exception as error:
        print("Baking on the CPU:", error)
    scene.render.bake.margin = 8

    # Apart, so what one piece hides on another isn't baked black: it shows once they move.
    spread_pieces(1)
    originals = list(rifle.data.materials)
    for kind in ("Mask", "Normal"):
        image = bpy.data.images.new(f"T_Rifle_{kind}", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
        image.colorspace_settings.name = "Non-Color"
        for index, original in enumerate(originals):
            material = bpy.data.materials.new("bake")
            material.use_nodes = True
            tree = material.node_tree
            tree.nodes.clear()
            new = lambda t, **kw: (lambda n: [setattr(n, k, v) for k, v in kw.items()] and n or n)(tree.nodes.new(t))
            link = tree.links.new
            output = new("ShaderNodeOutputMaterial")
            target = new("ShaderNodeTexImage", image=image)
            tree.nodes.active = target
            coords = new("ShaderNodeTexCoord")
            if kind == "Mask":
                ao = new("ShaderNodeAmbientOcclusion", samples=16)
                ao.inputs["Distance"].default_value = 4.0
                # Edges: where the normal averaged over a small radius disagrees with the surface.
                bevel = new("ShaderNodeBevel", samples=16)
                bevel.inputs["Radius"].default_value = 0.22
                geometry = new("ShaderNodeNewGeometry")
                dot = new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
                link(bevel.outputs[0], dot.inputs[0])
                link(geometry.outputs["Normal"], dot.inputs[1])
                edge = new("ShaderNodeMapRange")
                edge.inputs["From Min"].default_value = 0.995
                edge.inputs["From Max"].default_value = 0.90
                link(dot.outputs["Value"], edge.inputs["Value"])
                convex = new("ShaderNodeMapRange")  # Inside corners are occluded and don't wear.
                convex.inputs["From Min"].default_value = 0.55
                convex.inputs["From Max"].default_value = 0.85
                link(ao.outputs["AO"], convex.inputs["Value"])
                worn = new("ShaderNodeMath", operation="MULTIPLY")
                link(edge.outputs["Result"], worn.inputs[0])
                link(convex.outputs["Result"], worn.inputs[1])
                noise = new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 0.35
                noise.inputs["Detail"].default_value = 9.0
                noise.inputs["Roughness"].default_value = 0.65
                link(coords.outputs["Object"], noise.inputs["Vector"])
                combine = new("ShaderNodeCombineColor")
                link(ao.outputs["AO"], combine.inputs[0])
                link(worn.outputs["Value"], combine.inputs[1])
                link(noise.outputs[0], combine.inputs[2])
                emission = new("ShaderNodeEmission")
                link(combine.outputs[0], emission.inputs["Color"])
                link(emission.outputs[0], output.inputs["Surface"])
            else:
                shader = new("ShaderNodeBsdfDiffuse")
                bump = new("ShaderNodeBump")
                grain = {"Polymer": (13.0, 0.010), "Body": (14.0, 0.006), "Metal": (16.0, 0.003)}.get(original.name)
                if grain:
                    texture = new("ShaderNodeTexVoronoi" if original.name == "Polymer" else "ShaderNodeTexNoise")
                    texture.inputs["Scale"].default_value = grain[0]
                    link(coords.outputs["Object"], texture.inputs["Vector"])
                    bump.inputs["Distance"].default_value = grain[1]
                    link(texture.outputs[0], bump.inputs["Height"])
                    link(bump.outputs[0], shader.inputs["Normal"])
                link(shader.outputs[0], output.inputs["Surface"])
            rifle.data.materials[index] = material
        bpy.ops.object.select_all(action="DESELECT")
        rifle.select_set(True)
        bpy.context.view_layer.objects.active = rifle
        bpy.ops.object.bake(type="EMIT" if kind == "Mask" else "NORMAL")
        image.filepath_raw = os.path.join(OUT, f"T_Rifle_{kind}.png")
        image.file_format = "PNG"
        image.save()
    for index, original in enumerate(originals):
        rifle.data.materials[index] = original
    spread_pieces(-1)


def spread_pieces(direction):
    pieces = rifle.data.attributes["piece"].data
    for vertex in rifle.data.vertices:
        vertex.co.y += direction * 100 * pieces[vertex.index].value
    rifle.data.update()


os.makedirs(OUT, exist_ok=True)
if "--no-bake" not in ARGS:
    bake()

rifle = join([rifle] + unwrapped, "SM_Rifle")
cleaned = bmesh.new()  # The last few zero-area slivers.
cleaned.from_mesh(rifle.data)
bmesh.ops.triangulate(cleaned, faces=cleaned.faces)
bmesh.ops.delete(cleaned, geom=[f for f in cleaned.faces if f.calc_area() < 1e-6], context="FACES")
cleaned.to_mesh(rifle.data)
cleaned.free()
rifle.data.name = "SM_Rifle"
rifle.data.calc_loop_triangles()
corners = [Vector(c) for c in rifle.bound_box]
print("RIFLE: %d triangles, slots %s" % (len(rifle.data.loop_triangles), [m.name for m in rifle.data.materials]))
print("RIFLE: x %.1f..%.1f, z %.1f..%.1f" % (min(c.x for c in corners), max(c.x for c in corners), min(c.z for c in corners), max(c.z for c in corners)))


def preview(folder):
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    scene.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4
    sun.rotation_euler = (0.7, 0.3, 0.6)
    scene.collection.objects.link(sun)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    camera.data.clip_end = 10000
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    scene.render.resolution_x, scene.render.resolution_y = 1600, 800
    # (eye, target, horizontal field of view), in Unreal axes.
    for name, eye, target, fov in (
        ("left", (44, -260, 40), (44, 0, 2), 44), ("right", (44, 260, 40), (44, 0, 2), 44),
        ("eye", (-58, -17, 21), (10, -4, 9), 70), ("scope", (-45, -45, 40), (6, -2, 11), 46),
        ("front", (185, -60, 25), (90, 0, 4), 50), ("rear_right", (-60, 60, 35), (0, 0, 4), 60),
    ):
        e, t = Vector((eye[0], -eye[1], eye[2])), Vector((target[0], -target[1], target[2]))
        camera.location = e
        camera.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler()
        camera.data.angle = math.radians(fov)
        scene.render.filepath = os.path.join(folder, f"{name}.png")
        bpy.ops.render.render(write_still=True)
    for obj in (sun, camera):
        bpy.data.objects.remove(obj)


if "--preview" in ARGS:
    preview(ARGS[ARGS.index("--preview") + 1])

# Metres for glTF, which Unreal reads back as centimetres.
rifle.data.transform(Matrix.Scale(0.01, 4))
bpy.ops.object.select_all(action="DESELECT")
rifle.select_set(True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Rifle.blend"), compress=True)


def export(obj, name):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f"{name}.glb"), use_selection=True, export_format="GLB",
                              export_materials="EXPORT", export_image_format="NONE", export_animations=False)


def separate(piece, name):
    """A copy of the rifle with only one piece's parts, and only the material slots they use."""
    mesh = rifle.data.copy()
    mesh.name = name
    bm = bmesh.new()
    bm.from_mesh(mesh)
    layer = bm.verts.layers.int["piece"]
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v[layer] != piece], context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.material_slot_remove_unused()
    mesh.calc_loop_triangles()
    print("RIFLE: %s has %d triangles, slots %s" % (name, len(mesh.loop_triangles), [m.name for m in mesh.materials]))
    return obj


export(rifle, "SM_Rifle")
for piece, name in PIECES.items():
    bpy.ops.object.select_all(action="DESELECT")
    export(separate(piece, name), name)
print("RIFLE: written to", OUT)
