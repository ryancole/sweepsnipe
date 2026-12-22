"""Model the player's armored soldier, skin it to the mannequin skeleton and bake its textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_soldier.py -- [--no-bake] [--preview DIR]

Reads etc/art/soldier/Rig.fbx: the mannequin, exported by scripts/editor/export_soldier_rig.py, for its skeleton and skin
weights only.
Writes to etc/art/soldier: SKM_Soldier.fbx, T_Soldier_Mask.png (R ambient occlusion, G edge wear, B grain),
T_Soldier_Normal.png (OpenGL green) and Soldier.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_soldier.py in the Unreal editor to import them.

An original design: a recon trooper in bone and rust plates over a dark suit. The helmet has no visor, just a ridged
faceplate with one big optic and two small ones, and the left (leading) shoulder carries the heavy pauldron. Units are
centimetres in the rig's axes: +X the soldier's left, -Y forward, +Z up. Material slots: Plate, Accent, Suit, Metal,
Optic (lenses) and Glow. The Head damage section (USweepSnipeSettings) is fitted to the helmet: change one, check the other.
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "soldier"))
TEXTURE_SIZE = 4096

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
bpy.ops.import_scene.fbx(filepath=os.path.join(OUT, "Rig.fbx"))
rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
donor = next(o for o in bpy.data.objects if o.type == "MESH")
bpy.context.view_layer.update()
BONES = {b.name: rig.matrix_world @ b.head_local * 100 for b in rig.data.bones}
BONE_NAMES = {b.name for b in rig.data.bones}

MATERIALS = {}
for slot, color, metallic, roughness, glow in (
    ("Plate", (0.40, 0.37, 0.31), 0.0, 0.5, 0), ("Accent", (0.36, 0.075, 0.02), 0.0, 0.5, 0),
    ("Suit", (0.016, 0.018, 0.022), 0.0, 0.75, 0), ("Metal", (0.09, 0.09, 0.10), 1.0, 0.4, 0),
    ("Optic", (0.03, 0.012, 0.05), 1.0, 0.06, 0), ("Glow", (1.0, 0.30, 0.04), 0.0, 0.4, 5),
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

parts = []


# ---- Building blocks ----

def mesh_object(verts, faces):
    mesh = bpy.data.meshes.new("part")
    mesh.from_pydata([tuple(v) for v in verts], [], faces)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("part", mesh)
    scene.collection.objects.link(obj)
    return obj


def apply_modifiers(obj):
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    obj.modifiers.clear()
    obj.data = mesh


def weigh(obj, weights):
    for bone, weight in weights.items():
        assert bone in BONE_NAMES, bone
        obj.vertex_groups.new(name=bone).add(range(len(obj.data.vertices)), weight, "REPLACE")


def mirrored(weights):
    return {(b[:-2] + "_r" if b.endswith("_l") else b): w for b, w in weights.items()}


def finish(obj, slot, bones, bevel=0.3, mirror=False, smooth_angle=35, segments=2):
    """Rounds the edges, shades, assigns the material and rigid bone weights. mirror adds the right-hand copy."""
    weights = {bones: 1.0} if isinstance(bones, str) else bones
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width, mod.segments, mod.limit_method = bevel, segments, "ANGLE"
        mod.angle_limit = math.radians(11)
        apply_modifiers(obj)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-3)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.shade_smooth()
    obj.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
    mod = obj.modifiers.new("normals", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    apply_modifiers(obj)
    obj.data.materials.clear()
    obj.data.materials.append(MATERIALS[slot])
    copies = [(obj, weights)]
    if mirror:
        other = bpy.data.objects.new("part", obj.data.copy())
        other.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
        other.data.flip_normals()
        scene.collection.objects.link(other)
        copies.append((other, mirrored(weights)))
    for copy, copy_weights in copies:
        weigh(copy, copy_weights)
        parts.append(copy)


def loft(rings, close=True):
    count = len(rings[0])
    verts = [p for ring in rings for p in ring]
    faces = [(r * count + i, r * count + (i + 1) % count, (r + 1) * count + (i + 1) % count, (r + 1) * count + i)
             for r in range(len(rings) - 1) for i in range(count)]
    if close:
        faces += [tuple(range(count)), tuple((len(rings) - 1) * count + i for i in range(count))]
    return mesh_object(verts, faces)


class Profile:
    """Radii around an axis. rows: (distance along, front, outer, back, inner). Angle 0 is the front, 90 the outside."""

    def __init__(self, origin, axis, front, rows, out=Vector((1, 0, 0))):
        self.origin, self.axis = Vector(origin), Vector(axis).normalized()
        self.front = (Vector(front) - self.axis * self.axis.dot(Vector(front))).normalized()
        self.out = self.front.cross(self.axis)
        if self.out.dot(out) < 0:
            self.out = -self.out
        self.rows = rows

    def radius(self, along, degrees):
        rows = self.rows
        along = min(max(along, rows[0][0]), rows[-1][0])
        for low, high in zip(rows, rows[1:]):
            if along <= high[0]:
                t = (along - low[0]) / (high[0] - low[0])
                front, out, back, inner = (a + (b - a) * t for a, b in zip(low[1:], high[1:]))
                break
        c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        return 1 / math.hypot(c / (front if c > 0 else back), s / (out if s > 0 else inner))

    def point(self, along, degrees, offset=0.0):
        r = max(self.radius(along, degrees) + offset, 0.02)
        a = math.radians(degrees)
        return self.origin + self.axis * along + (self.front * math.cos(a) + self.out * math.sin(a)) * r

    def shell(self, along, angles, thickness=1.2, offset=0.0, top=None, bottom=None, steps=4):
        """A curved plate. top and bottom move each column's ends, for pointed and slanted outlines."""
        top, bottom = top or [0] * len(angles), bottom or [0] * len(angles)
        grid = [[(along[0] + top[j] + (along[1] + bottom[j] - along[0] - top[j]) * i / steps, a) for j, a in enumerate(angles)]
                for i in range(steps + 1)]
        rings = []
        for row in grid:
            rings.append([self.point(t, a, offset) for t, a in row] + [self.point(t, a, offset - thickness) for t, a in reversed(row)])
        return loft(rings)

    def band(self, along, thickness=1.0, offset=0.0, columns=24):
        """A closed ring."""
        angles = [360 * i / columns for i in range(columns)]
        a, b = along
        return loft([[self.point(t, d, o) for d in angles] for t, o in
                     ((a, offset - thickness), (a, offset), (b, offset), (b, offset - thickness), (a, offset - thickness))], close=False)

    def solid(self, columns=24, steps=None):
        angles = [360 * i / columns for i in range(columns)]
        return loft([[self.point(row[0], d) for d in angles] for row in self.rows])


def cylinder(a, b, radius, end_radius=None, segments=24):
    a, b = Vector(a), Vector(b)
    axis = (b - a).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    ring = lambda c, r: [c + (u * math.cos(t) + v * math.sin(t)) * r for t in (2 * math.pi * i / segments for i in range(segments))]
    return loft([ring(a, radius), ring(b, radius if end_radius is None else end_radius)])


def block(center, x, y, z, size, taper=1.0):
    """A box from its axes; taper narrows the +z end."""
    center = Vector(center)
    x, y, z = (Vector(v).normalized() * s / 2 for v, s in zip((x, y, z), size))
    ring = lambda s, k: [center + z * s + (x * a + y * b) * k for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    return loft([ring(-1, 1), ring(1, taper)])


def bolt(at, normal, radius=0.45, bones="spine_04", mirror=False):
    at, normal = Vector(at), Vector(normal).normalized()
    finish(cylinder(at - normal * 0.4, at + normal * 0.22, radius, segments=10), "Metal", bones, 0.08, mirror, segments=1)


def plate_bolt(profile, along, degrees, offset, bones, radius=0.45, mirror=True):
    p = profile.point(along, degrees, offset)
    bolt(p, profile.point(along, degrees, offset + 1) - p, radius, bones, mirror)


def seam(profile, along, angles, offset, bones, width=0.45, mirror=True):
    """A dark line across a plate made with the same angles and offset."""
    finish(profile.shell((along, along + width), angles, 0.3, offset + 0.06, steps=1), "Suit", bones, 0, mirror)


def limb(a, b, rows):
    a, b = BONES[a], BONES[b]
    return Profile(a, b - a, (0, -1, 0), rows)


FRONT, LEFT, UP = Vector((0, -1, 0)), Vector((1, 0, 0)), Vector((0, 0, 1))


# ---- Undersuit: one soft skin, with weights copied from the mannequin ----

def capsule(a, b, ra, rb, segments=20):
    a, b = Vector(a), Vector(b)
    axis = (b - a).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    stations = [(a - axis * ra * math.cos(t), ra * math.sin(t)) for t in (math.pi / 2 * i / 5 for i in range(6))]
    stations += [(b + axis * rb * math.sin(t), rb * math.cos(t)) for t in (math.pi / 2 * i / 5 for i in range(6))]
    return loft([[c + (u * math.cos(t) + v * math.sin(t)) * max(r, 0.01) for t in (2 * math.pi * i / segments for i in range(segments))]
                 for c, r in stations])


def join(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    objects[0].name = name
    return objects[0]


def mirror_solid(obj):
    other = bpy.data.objects.new("m", obj.data.copy())
    other.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
    other.data.flip_normals()
    scene.collection.objects.link(other)
    return other


def fuse(objects, voxel, smooth, ratio):
    obj = join(objects, "suit")
    mod = obj.modifiers.new("fuse", "REMESH")
    mod.mode, mod.voxel_size = "VOXEL", voxel
    mod = obj.modifiers.new("smooth", "SMOOTH")
    mod.factor, mod.iterations = 0.5, smooth
    mod = obj.modifiers.new("reduce", "DECIMATE")
    mod.ratio = ratio
    apply_modifiers(obj)
    return obj


TORSO = Profile((0, 0, 0), UP, FRONT, [
    # height, front, side, back
    (84, 9.0, 9.5, 7.0, 9.5), (92, 12.3, 16.0, 11.0, 16.0), (100, 13.2, 15.8, 10.0, 15.8), (108, 13.5, 13.6, 7.3, 13.6),
    (116, 14.3, 13.4, 7.2, 13.4), (124, 15.0, 15.8, 10.0, 15.8), (134, 15.6, 17.5, 13.5, 17.5), (142, 13.8, 17.0, 13.4, 17.0),
    (149, 9.5, 14.0, 11.5, 14.0), (154, 6.5, 7.5, 8.0, 7.5)])


def undersuit():
    body = [TORSO.solid(32), capsule((0, 1.8, 150), (0, -0.7, 166), 6.6, 6.2)]
    hands = []
    b = lambda n: BONES[n + "_l"]
    for p, q, ra, rb in (
        ((9, 2, 146), b("upperarm"), 7.5, 6.8), (b("upperarm"), b("upperarm_twist_02"), 6.8, 5.6), (b("upperarm_twist_02"), b("lowerarm"), 5.6, 5.0),
        (b("lowerarm"), b("lowerarm_twist_02"), 5.0, 5.0), (b("lowerarm_twist_02"), b("hand"), 5.0, 3.2),
        ((8.7, -2.5, 92), b("thigh_twist_01"), 8.6, 8.9), (b("thigh_twist_01"), b("thigh_twist_02"), 8.9, 8.0), (b("thigh_twist_02"), b("calf"), 8.0, 6.0),
        (b("calf"), b("calf_twist_02") + Vector((0, 2.5, 0)), 5.8, 6.6), (b("calf_twist_02") + Vector((0, 2.5, 0)), b("foot"), 6.6, 4.0),
    ):
        part = capsule(p, q, ra, rb)
        body += [part, mirror_solid(part)]
    for finger, r in (("index", 1.0), ("middle", 1.05), ("ring", 1.0), ("pinky", 0.88)):
        chain = [b(f"{finger}_metacarpal"), b(f"{finger}_01"), b(f"{finger}_02"), b(f"{finger}_03")]
        chain.append(chain[3] + (chain[3] - chain[2]) * 0.8)
        for i, radius in enumerate((1.45, r * 1.08, r, r * 0.92)):
            hands.append(capsule(chain[i], chain[i + 1], radius, radius * 0.95, 12))
        hands.append(capsule(b("hand"), chain[0], 2.6, 1.5, 12))
    thumb = [b("thumb_01"), b("thumb_02"), b("thumb_03")]
    thumb.append(thumb[2] + (thumb[2] - thumb[1]) * 1.1)
    for i, radius in enumerate((1.5, 1.15, 1.05)):
        hands.append(capsule(thumb[i], thumb[i + 1], radius, radius * 0.92, 12))
    hands += [mirror_solid(h) for h in hands]
    suit = join([fuse(body, 0.8, 14, 0.16), fuse(hands, 0.28, 3, 0.16)], "suit")
    suit.data.materials.clear()
    suit.data.materials.append(MATERIALS["Suit"])
    suit.data.shade_smooth()

    # The donor lives under the rig, in metres: bring a copy into this space.
    source = bpy.data.objects.new("weights", donor.data.copy())
    source.data.transform(Matrix.Scale(100, 4) @ donor.matrix_world)
    scene.collection.objects.link(source)
    for group in donor.vertex_groups:
        source.vertex_groups.new(name=group.name)
        suit.vertex_groups.new(name=group.name)
    mod = suit.modifiers.new("weights", "DATA_TRANSFER")
    mod.object = source
    mod.use_vert_data = True
    mod.data_types_verts = {"VGROUP_WEIGHTS"}
    mod.vert_mapping = "POLYINTERP_NEAREST"
    apply_modifiers(suit)
    bpy.data.objects.remove(source)
    parts.append(suit)


undersuit()


# ---- Helmet ----

SKULL = Profile((0, -2.2, 0), UP, FRONT, [
    (161, 8.0, 7.6, 8.6, 7.6), (165, 9.6, 9.0, 10.2, 9.0), (171, 10.4, 9.8, 11.2, 9.8), (177, 10.2, 9.6, 11.2, 9.6),
    (181.5, 8.4, 7.8, 9.6, 7.8), (184.5, 5.4, 5.0, 6.6, 5.0), (185.8, 2.0, 1.8, 2.6, 1.8)])


def helmet():
    head = "head"
    finish(SKULL.solid(16), "Plate", head, 0.35)
    # Faceplate: a dark wedge with a ridge down the middle, (height, half width, ridge y, edge y).
    rows = ((159.2, 3.4, -12.6, -9.5), (163, 5.8, -14.4, -9.8), (169, 8.0, -14.7, -9.6), (175, 8.6, -13.8, -9.0), (180.5, 7.2, -11.0, -7.0))
    rings = [[(-w, e + 3, z), (-w, e, z), (-w * 0.5, r + 0.9, z), (0, r, z), (w * 0.5, r + 0.9, z), (w, e, z), (w, e + 3, z)] for z, w, r, e in rows]
    finish(loft(rings), "Metal", head, 0.3)
    # Hood: a heavy brow coming to a point between the optics, running down into the cheeks.
    brow = [-70, -48, -24, 0, 24, 48, 70]
    finish(SKULL.shell((174.6, 183.5), brow, 2.2, 2.6, top=[-3, 0.6, 0.8, -1.6, 0.8, 0.6, -3], bottom=[-3, -1.5, 0, 0.8, 0, -1.5, -3]), "Plate", head, 0.35)
    finish(SKULL.shell((179.2, 180.6), [-40, -24, -8], 0.6, 2.9, bottom=[0, 0, 0]), "Accent", head, 0.12)
    finish(SKULL.shell((160.2, 175.5), [40, 52, 66, 82], 1.6, 2.0, top=[0, 1, 3, 6], bottom=[-9, -4, -1, 0], steps=5), "Plate", head, 0.35, True)
    # Chin guard, split by the ridge.
    finish(loft([[(x0, -12.3 + abs(x0) * 0.45, 158.6), (x1, -12.3 + abs(x1) * 0.45, 158.6), (x1 * 1.25, -15.6 + abs(x1) * 0.6, 162.2), (x0, -15.6 + abs(x0) * 0.6, 163.4), ]
                 if k == 0 else [(x0, -8.5, 158.6), (x1, -8.0, 158.6), (x1 * 1.25, -8.5, 162.2), (x0, -8.5, 163.4)]
                 for k in (0, 1) for x0, x1 in ((0.35, 4.4),)]), "Plate", head, 0.25, True)
    # A low keel from brow to nape.
    keel = [(-10.6, 181.5), (-7.5, 185.6), (-1.0, 187.4), (5.0, 186.2), (9.6, 181.8), (10.4, 178.0), (6.0, 179.0), (-6.0, 180.0)]
    finish(loft([[(w, y, z) for y, z in keel] for w in (-1.3, 1.3)]), "Accent", head, 0.45)
    for side in (62, 298):
        finish(SKULL.shell((178, 183), [side - 10, side, side + 10], 0.8, 0.5), "Metal", head, 0.2)
    # Optics: the big one over the right eye, two small ones stepped down the left.
    for x, z, r, out in ((-3.9, 170.6, 2.5, 1.5), (3.2, 171.2, 1.25, 1.0), (5.3, 168.3, 0.95, 1.0)):
        y = -12.9 if x < 0 else -13.0 + (abs(x) - 3.2) * 0.65
        direction = Vector((x * 0.03, -1, 0))
        base = Vector((x, y, z))
        finish(cylinder(base, base + direction * (1.2 + out), r + 0.75, r + 0.45, 32), "Plate" if x < 0 else "Metal", head, 0.2)
        finish(cylinder(base, base + direction * (1.35 + out), r + 0.25, r + 0.15, 32), "Metal", head, 0.1)
        finish(cylinder(base, base + direction * (1.5 + out), r, r * 0.9, 32), "Optic", head, 0.3)
        if x < 0:
            front = base + direction * (1.5 + out)
            finish(cylinder(front, front + direction * 0.08, 0.5, segments=16), "Glow", head, 0)
    # Comms discs and a neck guard.
    finish(cylinder((8.0, -1.0, 170), (11.2, -1.0, 170), 3.6, 3.0, 12), "Metal", head, 0.3, True)
    finish(cylinder((10.0, -1.0, 170), (11.7, -1.0, 170), 1.9, 1.5, 6), "Accent", head, 0.2, True)
    nape = [112, 134, 157, 180, 203, 226, 248]
    finish(SKULL.shell((159.5, 172), nape, 1.6, 1.4, top=[4, 1, 0, 0, 0, 1, 4], bottom=[-2, 0, 1, 2, 1, 0, -2]), "Plate", head, 0.35)
    seam(SKULL, 165, nape, 1.4, head, mirror=False)


helmet()


# ---- Torso ----

def torso():
    chest = "spine_04"
    t = TORSO
    # Collar: a high gorget, open at the front, and a ribbed neck seal.
    neck = Profile((0, 1.0, 0), UP, FRONT, [(148, 10.5, 12.0, 10.5, 12.0), (158, 9.2, 9.8, 10.0, 9.8)])
    finish(neck.shell((147, 156), [38, 62, 90, 120, 150, 180, 210, 240, 270, 298, 322], 1.3, 0.6,
                      bottom=[-4, -2, 0, 1, 2, 2, 2, 1, 0, -2, -4]), "Plate", chest, 0.35)
    for i in range(4):
        ring = Profile((0, 1.4 - i * 0.55, 0), UP, FRONT, [(0, 7, 7, 7, 7), (200, 7, 7, 7, 7)])
        finish(ring.band((152.4 + i * 2.1, 153.8 + i * 2.1), 0.9, 0.15), "Suit", "neck_01" if i < 2 else "neck_02", 0.25)
    # Breastplates overlap a keel down the middle.
    finish(t.shell((121, 148), [-16, -7, 0, 7, 16], 2.0, 2.6, top=[4, 1.5, 0, 1.5, 4], bottom=[0, -2, -3, -2, 0], steps=6), "Metal", chest, 0.35)
    finish(t.shell((125, 148), [9, 24, 42, 60, 76], 2.2, 3.4, top=[0, -1, 0, 2.5, 5], bottom=[-3, -1, 0, -1, -5], steps=6), "Plate", chest, 0.45, True)
    # A yoke over the top of the chest, and a seam below it.
    finish(t.shell((138.5, 149), [13, 28, 44, 60, 72], 1.6, 4.4, top=[-2.5, 0, 1, 2.5, 5], bottom=[-1, -0.5, 0, 0, -1.5]), "Plate", chest, 0.35, True)
    seam(t, 134.2, [9, 24, 42, 60, 76], 3.4, chest)
    finish(t.shell((127.5, 133), [30, 42, 54], 1.0, 4.1, top=[1.5, 0, 0], bottom=[0, 0, -1.5]), "Metal", chest, 0.25, True)
    finish(t.shell((141.5, 147), [-56, -50, -44], 0.8, 4.9, top=[0, 0, 0]), "Accent", chest, 0.2)  # A stripe on the right only.
    finish(t.shell((129.4, 130.6), [35, 42, 49], 0.6, 4.4), "Glow", chest, 0.1, True)
    for along, degrees in ((131.5, 66), (131.5, 14)):
        plate_bolt(t, along, degrees, 3.4, chest)
    # Ribs under the arms.
    for i in range(3):
        finish(t.shell((121 + i * 5, 125 + i * 5), [70, 84, 98, 112], 1.2, 1.6 + i * 0.2, top=[1.5, 0.5, 0, 0], bottom=[1.5, 0.5, 0, 0]), "Metal", chest, 0.3, True)
    # Back.
    finish(t.shell((122, 149), [106, 122, 140, 160, 172], 2.0, 2.8, top=[5, 2, 0, -1, -1], bottom=[-6, -2, 0, 0, 0], steps=6), "Plate", chest, 0.45, True)
    for i, (z, bone) in enumerate(((103, "spine_01"), (109, "spine_02"), (115, "spine_03"), (121, chest), (127, chest), (133, chest), (139, chest), (145, chest))):
        finish(t.shell((z, z + 4.8), [168, 180, 192], 2.0, 2.2 + (1.8 if z >= 121 else 0), top=[1.2, 0, 1.2], bottom=[1.2, 0, 1.2], steps=2), "Metal", bone, 0.3)
    # Power cell: an upright canister on the right, a squat radiator on the left.
    finish(cylinder((-8.5, 18.5, 125), (-8.5, 17.5, 146), 4.0, segments=28), "Metal", chest, 0.7)
    for z in (127.5, 134, 141.5):
        y = 18.5 - (z - 125) / 21
        finish(cylinder((-8.5, y, z), (-8.5, y - 0.1, z + 2.2), 4.45, segments=28), "Accent" if z == 134 else "Plate", chest, 0.25)
    finish(block((8.0, 17.5, 135.5), LEFT, (0, 1, 0), UP, (9.5, 5.5, 17), 0.85), "Plate", chest, 0.6)
    for i in range(5):
        finish(block((8.0, 20.0, 130 + i * 2.7), LEFT, (0, 1, 0), UP, (7.0, 1.8, 1.0)), "Metal", chest, 0.15)
    # Ribbed suit at the waist.
    for i in range(6):
        finish(t.shell((104.5 + i * 2.8, 106.3 + i * 2.8), [62, 80, 98, 116, 134, 152], 0.8, 0.5, steps=1), "Suit", ("spine_01", "spine_02", "spine_02", "spine_03", "spine_03", "spine_04")[i], 0.3, True)
    # Belly: overlapping bands that bend with the spine.
    for z, bone, half in ((103.5, "spine_01", 66), (109, "spine_02", 60), (114.5, "spine_03", 56)):
        angles = [-half, -half * 0.66, -half * 0.33, 0, half * 0.33, half * 0.66, half]
        finish(t.shell((z, z + 6.4), angles, 1.2, 1.5 + (z - 103) * 0.05, top=[2, 1, 0, -1, 0, 1, 2], bottom=[0, 0, 0, -1, 0, 0, 0], steps=2), "Plate", bone, 0.3)
    # Belt, buckle, groin plate and pouches.
    finish(t.band((97.5, 102.5), 1.2, 1.5, 32), "Metal", "pelvis", 0.3)
    finish(t.shell((96.5, 103.5), [-16, -8, 0, 8, 16], 1.4, 2.9, top=[1, 0, 0, 0, 1], bottom=[-1, 0, 0, 0, -1], steps=2), "Accent", "pelvis", 0.3)
    groin = Profile((0, -1, 0), UP, FRONT, [(80, 7.5, 6, 6, 6), (88, 10.5, 9, 8, 9), (97, 13.0, 14, 11, 14)])
    finish(groin.shell((81, 97), [-34, -17, 0, 17, 34], 1.4, 1.2, top=[8, 3, 0, 3, 8]), "Plate", "pelvis", 0.35)
    finish(groin.shell((88, 97), [146, 163, 180, 197, 214], 1.4, 1.6, top=[4, 1, 0, 1, 4]), "Plate", "pelvis", 0.35)
    for degrees in (118, 140):
        p = t.point(98.5, degrees, 3.0)
        out = (t.point(98.5, degrees, 4.0) - p).normalized()
        finish(block(p, UP.cross(out), out, UP, (5.2, 3.6, 7.0)), "Suit", "pelvis", 0.6, True)
        finish(block(p + UP * 2.4 + out * 0.4, UP.cross(out), out, UP, (5.5, 3.6, 2.4)), "Metal", "pelvis", 0.3, True)
    # Hip plates ride halfway between pelvis and thigh, so crouching doesn't push the leg through them.
    hip = Profile((0, -1.5, 0), UP, FRONT, [(78, 13, 21.8, 13, 21.8), (98, 13.5, 18.5, 12.5, 18.5)])
    finish(hip.shell((80, 98), [48, 66, 84, 102, 118], 1.4, 0.6, top=[7, 3, 0, 2, 7], bottom=[-1, 0, 0, 0, -1]), "Plate", {"pelvis": 0.5, "thigh_l": 0.5}, 0.4, True)
    finish(hip.shell((85, 95), [70, 84, 98], 1.0, 1.4, top=[2, 0, 2]), "Accent", {"pelvis": 0.5, "thigh_l": 0.5}, 0.25, True)


torso()


# ---- Arms ----

def arms():
    upper = limb("upperarm_l", "lowerarm_l", [
        (-10, 4.0, 4.0, 5.0, 4.0), (-7, 8.0, 7.8, 9.0, 7.0), (-1, 10.2, 9.8, 11.0, 8.0), (7, 10.0, 9.6, 10.6, 7.6), (14, 8.0, 7.8, 8.8, 7.0), (28, 6.2, 5.6, 7.0, 6.0)])
    shoulder = {"upperarm_l": 0.6, "clavicle_l": 0.4}
    wide = [-84, -56, -28, 0, 28, 56, 84, 112, 140, 168, 196]
    # Both shoulders have a cap; the left carries two more layers over it.
    finish(upper.shell((-9, 9), wide[1:-1], 1.5, 0.3, top=[2, 0.5, 0, 0, 0, 0, 0, 0.5, 2], bottom=[-6, -3, -1, 1, 2.5, 1, -1, -3, -6], steps=6), "Plate", shoulder, 0.45, True)
    finish(upper.shell((-8.5, 5), wide, 1.6, 2.6, top=[3, 1, 0, 0, 0, 0, 0, 0, 0, 1, 3], bottom=[-6, -4, -2, 0, 1.5, 3, 1.5, 0, -2, -4, -6], steps=6), "Plate", shoulder, 0.5)
    finish(upper.shell((5.5, 14), wide[1:-1], 1.4, 2.2, top=[-3, -2, 0, 1.5, 3, 1.5, 0, -2, -3], bottom=[-6, -3, -1, 1, 3, 1, -1, -3, -6], steps=4), "Plate", {"upperarm_l": 1.0}, 0.45)
    finish(upper.shell((-5, 2.5), [44, 58, 72, 86, 100], 1.0, 3.4, bottom=[-1.5, 0, 1.5, 0, -1.5]), "Accent", shoulder, 0.3)
    for degrees in (0, 140):
        plate_bolt(upper, -1.5, degrees, 2.6, shoulder, 0.6, False)
    # Right shoulder: a slim accent bar, clear of the rifle's stock.
    bar = upper.shell((-3, 5), [50, 62, 74, 86], 0.9, 1.0)
    bar.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
    bar.data.flip_normals()
    finish(bar, "Accent", mirrored(shoulder), 0.25)
    # Upper arm guard and elbow.
    finish(upper.shell((14.5, 23.5), [0, 30, 60, 90, 120, 150], 1.2, 0.7, top=[2, 0, -1, -1, 0, 2], bottom=[-2, 0, 1, 1, 0, -2]), "Plate", "upperarm_l", 0.35, True)
    fore = limb("lowerarm_l", "hand_l", [(-4, 5.4, 5.2, 6.4, 5.6), (3, 6.0, 6.2, 6.8, 6.4), (11, 6.2, 6.6, 6.6, 6.2), (20, 5.2, 5.4, 5.2, 4.8), (27, 4.4, 4.6, 4.2, 3.8)])
    elbow = fore.shell((-4.5, 4), [130, 155, 180, 205, 230], 1.3, 0.9, top=[2, 0.5, 0, 0.5, 2], bottom=[-2, 0, 1, 0, -2])
    finish(elbow, "Metal", {"lowerarm_l": 0.5, "upperarm_l": 0.5}, 0.35, True)
    for i in range(3):  # Ribbed suit inside the arm.
        finish(upper.shell((13.5 + i * 3, 15.3 + i * 3), [160, 190, 220, 250, 280, 310, 340], 0.7, 0.1, steps=1), "Suit", "upperarm_l", 0.25, True)
    # Forearm: an armored sleeve split along the inside, with a raised outer plate and a wrist ring.
    finish(fore.shell((5.5, 23.5), [-70, -40, -10, 20, 50, 80, 110, 140, 170, 200, 230], 1.2, 0.8,
                      top=[2, 1, 0, -0.5, -1.5, -2, -1.5, -0.5, 0, 1, 2], steps=5), "Plate", {"lowerarm_l": 0.6, "lowerarm_twist_01_l": 0.4}, 0.35, True)
    finish(fore.shell((6, 20), [48, 66, 84, 102, 120], 1.2, 1.9, top=[2.5, 0.5, -1, 0.5, 2.5], bottom=[-4, -1, 1, -1, -4], steps=4), "Plate", {"lowerarm_l": 0.6, "lowerarm_twist_01_l": 0.4}, 0.35, True)
    finish(fore.shell((9.5, 15), [74, 84, 94], 0.8, 2.5), "Accent", {"lowerarm_l": 0.6, "lowerarm_twist_01_l": 0.4}, 0.2, True)
    finish(fore.shell((16.5, 17.5), [76, 84, 92], 0.6, 2.2), "Glow", {"lowerarm_l": 0.6, "lowerarm_twist_01_l": 0.4}, 0.08, True)
    finish(fore.band((23.8, 26.2), 1.0, 0.5), "Metal", "lowerarm_twist_01_l", 0.3, True)

    # Hand: a plate on the back and one on each finger.
    b = lambda n: BONES[n + "_l"]
    along = (b("middle_01") - b("hand")).normalized()
    across = (b("pinky_01") - b("index_01")).normalized()
    back = along.cross(across).normalized()
    if (b("middle_03") - b("middle_01")).dot(back) > 0:  # Fingers curl toward the palm.
        back = -back
    across = back.cross(along).normalized()
    center = (b("hand") + b("middle_01")) / 2 + along * 0.6 + back * 1.9
    finish(block(center, across, back, along, (7.0, 1.4, 6.4), 0.95), "Plate", "hand_l", 0.4, True)
    finish(block(center + back * 0.7 - along * 0.4, across, back, along, (3.6, 0.9, 3.8), 0.8), "Metal", "hand_l", 0.2, True)
    for finger in ("index", "middle", "ring", "pinky"):
        for joint, following, size in (("01", "02", 1.0), ("02", "03", 0.85)):
            a, c = b(f"{finger}_{joint}"), b(f"{finger}_{following}")
            d = (c - a).normalized()
            n = (back - d * back.dot(d)).normalized()
            finish(block((a + c) / 2 + n * 0.85, d.cross(n), n, d, (1.75 * size, 0.8, (c - a).length * 0.8)), "Plate" if joint == "01" else "Metal", f"{finger}_{joint}_l", 0.18, True)


arms()


# ---- Legs ----

def legs():
    thigh = limb("thigh_l", "calf_l", [(0, 11.6, 10.4, 9.0, 8.0), (10, 12.0, 10.6, 9.8, 9.0), (22, 11.6, 10.4, 8.8, 8.6), (34, 9.8, 8.4, 7.4, 7.4), (43, 8.0, 6.8, 6.4, 6.0)])
    finish(thigh.shell((9, 35), [-42, -21, 0, 21, 42, 63, 84, 105, 126], 1.5, 0.9, top=[7, 4, 1.5, 0, -0.5, 0, 1, 3, 6],
                       bottom=[-5, -2, 0, 0, -1, -2, -3, -5, -8], steps=6), "Plate", "thigh_l", 0.45, True)
    finish(thigh.shell((14, 31), [-14, 0, 14, 28], 1.2, 1.9, top=[3, 0, 0, 2], bottom=[-3, 0, 1, -2], steps=4), "Plate", "thigh_l", 0.35, True)
    finish(thigh.shell((13, 24), [70, 82, 94, 106], 1.4, 1.9, top=[0, -1, -1, 0], bottom=[-1, 0, 0, -1]), "Metal", "thigh_l", 0.35, True)
    seam(thigh, 27.5, [21, 42, 63, 84], 0.9, "thigh_l")
    finish(thigh.shell((14, 32), [150, 172, 194, 216], 1.3, 0.8, top=[2, 0, 0, 2], bottom=[-3, 0, 0, -3], steps=4), "Plate", "thigh_l", 0.35, True)
    for along, degrees in ((12, 48), (30, 48)):
        plate_bolt(thigh, along, degrees, 0.9, "thigh_l")
    for along in (14, 28):  # Straps round the back.
        finish(thigh.shell((along, along + 2.4), [120, 145, 170, 195, 220, 245, 270, 295, 318], 0.6, -0.2, steps=1), "Suit", "thigh_l", 0.15, True)

    shin = limb("calf_l", "foot_l", [(-9, 7.2, 6.0, 6.0, 5.6), (-2, 9.0, 7.0, 6.6, 6.4), (5, 8.2, 7.4, 8.4, 7.0), (14, 7.6, 8.2, 11.6, 7.4), (24, 6.6, 7.4, 10.8, 6.6), (36, 5.8, 6.0, 7.0, 5.6), (43, 6.0, 6.0, 6.4, 5.8)])
    knee = {"thigh_l": 0.5, "calf_l": 0.5}
    finish(shin.shell((-8, 5), [-66, -44, -22, 0, 22, 44, 66], 1.5, 1.0, top=[4, 1.5, 0, -1, 0, 1.5, 4], bottom=[-3, 0, 2, 4, 2, 0, -3], steps=6), "Plate", knee, 0.45, True)
    finish(shin.shell((-5, 2), [-24, -12, 0, 12, 24], 1.2, 1.9, top=[2, 0.5, 0, 0.5, 2], bottom=[-2, 0, 1.5, 0, -2]), "Accent", knee, 0.3, True)
    # Greave: a sharp ridge down the shin, and a separate calf plate.
    greave = limb("calf_l", "foot_l", [(row[0], row[1] + 1.6, *row[2:]) for row in shin.rows])
    finish(greave.shell((6.5, 36), [-104, -78, -52, -26, 0, 26, 52, 78, 104], 1.5, 0.8, top=[-1, 0, 1, 2.5, 4, 2.5, 1, 0, -1],
                        bottom=[1, 0, -1, -2, -4, -2, -1, 0, 1], steps=7), "Plate", "calf_l", 0.45, True)
    finish(greave.shell((13, 31), [30, 48, 66, 84], 1.2, 1.7, top=[2, 0, 0, 2.5], bottom=[-5, -1, 0, -3], steps=5), "Plate", "calf_l", 0.35, True)
    seam(greave, 29, [-78, -52, -26, 0, 26, 52, 78], 0.8, "calf_l")
    seam(greave, 12.5, [-78, -52, -26, 0, 26], 0.8, "calf_l")
    finish(greave.shell((17, 24), [50, 60, 70], 0.8, 2.3, bottom=[-1, 0, 0]), "Accent", "calf_l", 0.2, True)
    finish(shin.shell((8, 31), [122, 141, 160, 180, 200, 219, 238], 1.4, 0.8, top=[3, 1, 0, 0, 0, 1, 3], bottom=[-3, 0, 1.5, 3, 1.5, 0, -3], steps=6), "Plate", "calf_l", 0.45, True)
    for i in range(3):
        finish(shin.shell((13 + i * 3.4, 15 + i * 3.4), [168, 180, 192], 0.8, 1.4, steps=1), "Metal", "calf_l", 0.2, True)
    finish(shin.band((36.5, 39.5), 1.2, 0.8), "Metal", "calf_l", 0.35, True)

    # Boot: sections from heel to toe, (distance ahead of the ankle, half width, top).
    ankle, ball = BONES["foot_l"], BONES["ball_l"]
    ahead = Vector((ball.x - ankle.x, ball.y - ankle.y, 0)).normalized()
    across = ahead.cross(UP)
    floor = Vector((ankle.x, ankle.y, 0))

    def boot(sections, slot, bone, bevel=0.6, low=0.0):
        rings = []
        for d, half, height in sections:
            c = floor + ahead * d
            rings.append([c + across * x + UP * z for x, z in ((-half, low), (half, low), (half * 1.04, low + (height - low) * 0.45),
                                                               (half * 0.62, height), (-half * 0.62, height), (-half * 1.04, low + (height - low) * 0.45))])
        finish(loft(rings), slot, bone, bevel, True)

    boot(((-8.0, 3.6, 7.0), (-5.5, 5.0, 10.5), (0, 5.4, 12.0), (6, 5.4, 10.5), (12, 5.7, 7.6), (15.2, 5.8, 6.6)), "Suit", "foot_l", low=1.4)
    boot(((14.6, 5.8, 6.6), (20, 5.9, 5.8), (25, 5.2, 4.6), (28, 3.4, 3.2)), "Plate", "ball_l", low=1.4)
    boot(((-8.8, 4.0, 1.9), (-6, 5.6, 1.9), (14.8, 6.2, 1.9)), "Metal", "foot_l", 0.3)
    boot(((14.9, 6.2, 1.9), (24, 6.1, 1.9), (28.8, 3.8, 1.9)), "Metal", "ball_l", 0.3)
    boot(((-9.2, 3.4, 6.8), (-7, 5.2, 8.0), (-2.5, 5.9, 7.2)), "Plate", "foot_l", 0.5, 2.0)
    boot(((3.5, 4.6, 12.4), (8.5, 5.4, 10.4), (13.8, 6.1, 8.0)), "Plate", "foot_l", 0.5, 4.0)
    boot(((17.5, 3.2, 6.9), (22, 2.8, 6.0)), "Accent", "ball_l", 0.25, 4.0)


legs()


# ---- Join, unwrap, bake ----

soldier = join(parts, "SKM_Soldier")
cleaned = bmesh.new()
cleaned.from_mesh(soldier.data)
bmesh.ops.triangulate(cleaned, faces=cleaned.faces)
bmesh.ops.delete(cleaned, geom=[f for f in cleaned.faces if f.calc_area() < 1e-6], context="FACES")
cleaned.to_mesh(soldier.data)
cleaned.free()
soldier.data.name = "SKM_Soldier"
for polygon in soldier.data.polygons:
    assert polygon.material_index < len(soldier.data.materials)
print("SOLDIER: %d triangles, slots %s" % (len(soldier.data.polygons), [m.name for m in soldier.data.materials]))
corners = [Vector(c) for c in soldier.bound_box]
print("SOLDIER: " + ", ".join("%s %.1f..%.1f" % (axis, min(c[i] for c in corners), max(c[i] for c in corners)) for i, axis in enumerate("xyz")))
loose = sum(1 for v in soldier.data.vertices if sum(g.weight for g in v.groups) < 0.5)
print("SOLDIER: %d vertices without weights" % loose)


def unwrap():
    bpy.ops.object.select_all(action="DESELECT")
    soldier.select_set(True)
    bpy.context.view_layer.objects.active = soldier
    while soldier.data.uv_layers:
        soldier.data.uv_layers.remove(soldier.data.uv_layers[0])
    soldier.data.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0008, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def bake():
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.render.bake.margin = 8
    originals = list(soldier.data.materials)
    for kind in ("Mask", "Normal"):
        image = bpy.data.images.new(f"T_Soldier_{kind}", TEXTURE_SIZE, TEXTURE_SIZE, alpha=False)
        image.colorspace_settings.name = "Non-Color"
        for index, original in enumerate(originals):
            material = bpy.data.materials.new("bake")
            material.use_nodes = True
            nodes, link = material.node_tree.nodes, material.node_tree.links.new
            nodes.clear()
            output = nodes.new("ShaderNodeOutputMaterial")
            target = nodes.new("ShaderNodeTexImage")
            target.image = image
            nodes.active = target
            coords = nodes.new("ShaderNodeTexCoord")
            if kind == "Mask":
                ao = nodes.new("ShaderNodeAmbientOcclusion")
                ao.samples = 16
                ao.inputs["Distance"].default_value = 9.0
                # Edges: where a rounded normal leaves the true one, on convex (unoccluded) spots.
                bevel, geometry = nodes.new("ShaderNodeBevel"), nodes.new("ShaderNodeNewGeometry")
                bevel.samples = 8
                bevel.inputs["Radius"].default_value = 0.45
                dot = nodes.new("ShaderNodeVectorMath")
                dot.operation = "DOT_PRODUCT"
                link(bevel.outputs[0], dot.inputs[0])
                link(geometry.outputs["Normal"], dot.inputs[1])
                edge = nodes.new("ShaderNodeMapRange")
                edge.inputs["From Min"].default_value, edge.inputs["From Max"].default_value = 0.995, 0.90
                link(dot.outputs["Value"], edge.inputs["Value"])
                convex = nodes.new("ShaderNodeMapRange")
                convex.inputs["From Min"].default_value, convex.inputs["From Max"].default_value = 0.45, 0.8
                link(ao.outputs["AO"], convex.inputs["Value"])
                worn = nodes.new("ShaderNodeMath")
                worn.operation = "MULTIPLY"
                link(edge.outputs["Result"], worn.inputs[0])
                link(convex.outputs["Result"], worn.inputs[1])
                noise = nodes.new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 0.22
                noise.inputs["Detail"].default_value = 9.0
                link(coords.outputs["Object"], noise.inputs["Vector"])
                combine = nodes.new("ShaderNodeCombineColor")
                link(ao.outputs["AO"], combine.inputs[0])
                link(worn.outputs["Value"], combine.inputs[1])
                link(noise.outputs[0], combine.inputs[2])
                emission = nodes.new("ShaderNodeEmission")
                link(combine.outputs[0], emission.inputs["Color"])
                link(emission.outputs[0], output.inputs["Surface"])
            else:
                shader = nodes.new("ShaderNodeBsdfDiffuse")
                grain = {"Suit": (1.5, 0.06), "Plate": (7.0, 0.008), "Accent": (7.0, 0.008), "Metal": (9.0, 0.005)}.get(original.name)
                if grain:
                    bump = nodes.new("ShaderNodeBump")
                    texture = nodes.new("ShaderNodeTexVoronoi" if original.name == "Suit" else "ShaderNodeTexNoise")
                    texture.inputs["Scale"].default_value = grain[0]
                    link(coords.outputs["Object"], texture.inputs["Vector"])
                    bump.inputs["Distance"].default_value = grain[1]
                    link(texture.outputs[0], bump.inputs["Height"])
                    link(bump.outputs[0], shader.inputs["Normal"])
                link(shader.outputs[0], output.inputs["Surface"])
            soldier.data.materials[index] = material
        bpy.ops.object.bake(type="EMIT" if kind == "Mask" else "NORMAL")
        image.filepath_raw = os.path.join(OUT, f"T_Soldier_{kind}.png")
        image.file_format = "PNG"
        image.save()
    for index, original in enumerate(originals):
        soldier.data.materials[index] = original


if "--no-bake" not in ARGS:
    unwrap()
    bake()


def preview(folder):
    os.makedirs(folder, exist_ok=True)
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    scene.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (0.8, 0.15, -0.6)
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    camera.data.clip_end = 10000
    scene.collection.objects.link(sun)
    scene.collection.objects.link(camera)
    scene.camera = camera
    donor.hide_render = True
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 32
    for name, eye, target, fov, size in (
        ("front", (120, -420, 130), (0, 0, 93), 27, (800, 1200)), ("back", (-170, 400, 150), (0, 0, 93), 27, (800, 1200)),
        ("side", (430, -40, 110), (0, -4, 93), 27, (800, 1200)), ("head", (28, -85, 178), (0, -2, 168), 32, (900, 900)),
        ("chest", (-60, -150, 150), (0, 0, 135), 36, (900, 900)),
    ):
        scene.render.resolution_x, scene.render.resolution_y = size
        camera.location = eye
        camera.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        camera.data.angle = math.radians(fov)
        scene.render.filepath = os.path.join(folder, f"{name}.png")
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(sun)
    bpy.data.objects.remove(camera)


if "--preview" in ARGS:
    preview(ARGS[ARGS.index("--preview") + 1])


# ---- Put the mesh under the rig in place of the mannequin's, in the rig's own units ----

soldier.data.transform(donor.matrix_world.inverted() @ Matrix.Scale(0.01, 4))
soldier.parent = donor.parent
soldier.matrix_parent_inverse = donor.matrix_parent_inverse.copy()
soldier.matrix_basis = donor.matrix_basis.copy()
bpy.data.objects.remove(donor)
modifier = soldier.modifiers.new("Armature", "ARMATURE")
modifier.object = rig
bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Soldier.blend"), compress=True)
bpy.ops.object.select_all(action="DESELECT")
for obj in (soldier, rig):
    obj.select_set(True)
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SKM_Soldier.fbx"), use_selection=True, object_types={"ARMATURE", "MESH"},
                         add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_tspace=False, path_mode="STRIP")
print("SOLDIER: written to", OUT)
