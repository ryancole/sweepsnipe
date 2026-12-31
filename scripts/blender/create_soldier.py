"""Model the player's armored soldier, skin it to the mannequin skeleton and bake its textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_soldier.py -- [--no-bake] [--preview DIR]

Reads etc/art/soldier/Rig.fbx: the mannequin, exported by scripts/editor/export_soldier_rig.py, for its skeleton and skin
weights only.
Writes to etc/art/soldier: SKM_Soldier.fbx, T_Soldier_Mask.png (R ambient occlusion and dirt, G edge wear, B grain,
A paint: 0.1 for none to 1), T_Soldier_Normal.png (OpenGL green) and Soldier.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_soldier.py in the Unreal editor to import them.

An original design: a recon trooper in bone plates with rust markings over a dark suit. The helmet has no visor, just a ridged
faceplate with one big optic and two small ones, and the left (leading) shoulder carries the heavy pauldron. Plates are smooth
shells with rolled edges (Profile.shell); panel lines, vents, screws and paint aren't modelled but drawn flat on each plate
(Drawing) and baked into the textures, as are the suit's creases. Units are
centimetres in the rig's axes: +X the soldier's left, -Y forward, +Z up. Material slots: Plate, Accent, Suit, Metal,
Optic (lenses) and Glow. The Head damage section (USweepSnipeSettings) is fitted to the helmet: after changing
the helmet, fit the section to it again, not the other way round.
"""

import math
import os
import sys

import bmesh
import bpy
import numpy as np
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


# ---- Curves ----

def interpolate(xs, ys, x):
    """A smooth curve through the points that never overshoots them (monotone cubic)."""
    if x <= xs[0]:
        return ys[0]
    if x >= xs[-1]:
        return ys[-1]
    i = next(i for i in range(len(xs) - 1) if x <= xs[i + 1])
    slope = lambda j: (ys[j + 1] - ys[j]) / (xs[j + 1] - xs[j])

    def tangent(j):
        if j == 0 or j == len(xs) - 1:
            return slope(min(j, len(xs) - 2))
        a, b = slope(j - 1), slope(j)
        return 0.0 if a * b <= 0 else 2 * a * b / (a + b)
    h = xs[i + 1] - xs[i]
    t = (x - xs[i]) / h
    return ((2 * t**3 - 3 * t**2 + 1) * ys[i] + (t**3 - 2 * t**2 + t) * h * tangent(i)
            + (3 * t**2 - 2 * t**3) * ys[i + 1] + (t**3 - t**2) * h * tangent(i + 1))


def bent(xs, ys, x, soft):
    """Straight lines through the points, with the corners rounded over +-soft."""
    def line(v):
        i = next((i for i in range(len(xs) - 2) if v <= xs[i + 1]), len(xs) - 2)
        return ys[i] + (ys[i + 1] - ys[i]) * (v - xs[i]) / (xs[i + 1] - xs[i])
    return sum(line(x + soft * k / 4) for k in range(-4, 5)) / 9


def spline(points, count):
    """count points along a Catmull-Rom curve through the given ones."""
    points = [Vector(p) for p in points]
    padded = [points[0] * 2 - points[1]] + points + [points[-1] * 2 - points[-2]]
    result = []
    for i in range(count):
        t = i / (count - 1) * (len(points) - 1)
        j = min(int(t), len(points) - 2)
        t -= j
        a, b, c, d = padded[j:j + 4]
        result.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t**2 + (3 * b - a - 3 * c + d) * t**3))
    return result


def rounded_rectangle(width, height, radius, segments=3):
    points = []
    for cx, cy, start in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(segments + 1):
            a = math.radians(start + 90 * i / segments)
            points.append((cx * (width / 2 - radius) + radius * math.cos(a), cy * (height / 2 - radius) + radius * math.sin(a)))
    return points


# ---- Drawings: panel lines, vents, screws and paint, drawn flat per plate and baked into the textures ----

DENSITY = 20  # Pixels per centimetre.
drawings = []


class Drawing:
    """Height (cm), paint and dirt over one plate. Points are (degrees, along), as in Profile.shell."""

    def __init__(self, outline, scale, middle):
        self.scale, self.middle = scale, middle
        self.outline = [self.flat(p) for p in outline]
        xs, ys = zip(*self.outline)
        self.low = (min(xs) - 0.5, min(ys) - 0.5)
        self.size = (int((max(xs) - self.low[0] + 0.5) * DENSITY) + 1, int((max(ys) - self.low[1] + 0.5) * DENSITY) + 1)
        x, y = np.meshgrid(np.arange(self.size[0]), np.arange(self.size[1]))
        self.x, self.y = (x + 0.5) / DENSITY + self.low[0], (y + 0.5) / DENSITY + self.low[1]
        self.height, self.paint_mask, self.dirt = (np.zeros(self.x.shape, np.float32) for _ in range(3))
        self.edge = self.distance(self.outline)
        self.corner = None
        drawings.append(self)

    def flat(self, p):
        return ((p[0] - self.middle) * self.scale, p[1])

    def to_line(self, points):
        best = np.full(self.x.shape, 1e9)
        for (ax, ay), (bx, by) in zip(points, points[1:]):
            dx, dy = bx - ax, by - ay
            t = np.clip(((self.x - ax) * dx + (self.y - ay) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            best = np.minimum(best, np.hypot(self.x - ax - t * dx, self.y - ay - t * dy))
        return best

    def distance(self, points):
        """Signed distance to a polygon in flat centimetres: negative inside."""
        inside = np.zeros(self.x.shape, bool)
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            if ay != by:
                inside ^= ((ay > self.y) != (by > self.y)) & (self.x < (bx - ax) * (self.y - ay) / (by - ay) + ax)
        d = self.to_line(points + points[:1])
        return np.where(inside, -d, d)

    def cut(self, d, depth, slope=0.12, dirt=0.0):
        """Sinks (or with a negative depth raises) where d is below 0."""
        k = np.clip(-d / slope + 0.5, 0, 1)
        k = k * k * (3 - 2 * k)
        self.height -= depth * k
        self.dirt = np.maximum(self.dirt, dirt * k)
        return self

    def rim(self, inset=0.8):
        """A line all the way round, just inside the edge."""
        return self.cut(np.abs(self.edge + inset) - 0.09, 0.07, 0.12, 0.45)

    def groove(self, *points, width=0.22, depth=0.12):
        return self.cut(self.to_line([self.flat(p) for p in points]) - width / 2, depth, 0.12, 0.8)

    def panel(self, *points, depth=0.12, radius=0.4, line=True):
        """A raised (negative depth) or sunken area with rounded corners, outlined by a groove."""
        d = self.distance([self.flat(p) for p in points]) - radius
        self.cut(d, depth, 0.2)
        if line:
            self.cut(np.abs(d - 0.12) - 0.07, 0.08, 0.12, 0.6)
        return self

    def paint(self, *points, radius=0.0):
        d = self.distance([self.flat(p) for p in points]) - radius
        self.paint_mask = np.maximum(self.paint_mask, np.clip(0.5 - d * DENSITY / 2, 0, 1))
        return self

    def edge_paint(self, inset):
        self.paint_mask = np.maximum(self.paint_mask, np.clip(0.5 + (self.edge + inset) * DENSITY / 2, 0, 1))
        return self

    def screws(self, *points, radius=0.42):
        for p in points:
            cx, cy = self.flat(p)
            r = np.hypot(self.x - cx, self.y - cy)
            self.cut(r - radius, 0.1, 0.1, 0.35)
            hexagon = np.maximum(np.abs(self.x - cx), np.abs(self.x - cx) * 0.5 + np.abs(self.y - cy) * 0.866)
            self.cut(hexagon - radius * 0.45, 0.12, 0.08, 0.8)
        return self

    def slots(self, center, width, count, pitch, height=0.7, slant=0.0, upright=False):
        """A stack of vents, sizes in centimetres."""
        cx, cy = self.flat(center)
        for i in range(count):
            k = (i - (count - 1) / 2) * pitch
            u, v = (self.y - cy, self.x - cx - k) if upright else (self.x - cx, self.y - cy - k)
            v = v - u * slant
            d = np.hypot(np.maximum(np.abs(u) - width / 2 + height / 2, 0), v) - height / 2
            self.cut(d, 0.3, 0.16, 0.95)
        return self

    def digits(self, center, text, size):
        """Stencilled numbers, read with the along axis pointing down."""
        cx, cy = self.flat(center)
        w, h, t = size * 0.52, size, size * 0.2
        bars = {"a": (0, -h / 2, w, t), "g": (0, 0, w, t), "d": (0, h / 2, w, t), "f": (-w / 2, -h / 4, t, h / 2), "b": (w / 2, -h / 4, t, h / 2),
                "e": (-w / 2, h / 4, t, h / 2), "c": (w / 2, h / 4, t, h / 2)}
        solid = {"a", "d", "g"}
        lit = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg"}
        for i, digit in enumerate(text):
            x0 = cx + (i - (len(text) - 1) / 2) * size * 0.95
            for bar in lit[digit]:
                bx, by, bw, bh = bars[bar]
                gap = -0.02 * size if bar in solid else 0.07 * size
                d = np.maximum(np.abs(self.x - x0 - bx) - bw / 2 + (gap if bar in solid else 0), np.abs(self.y - cy - by) - bh / 2 + (0 if bar in solid else gap))
                self.paint_mask = np.maximum(self.paint_mask, np.clip(0.5 - d * DENSITY / 2, 0, 1))
        return self


def pack_drawings():
    """Lays the drawings out in one image (R height, G paint, B dirt) and points each part's Detail UVs at its own."""
    width, x, y, shelf = 6144, 8, 8, 0
    for drawing in sorted(drawings, key=lambda d: -d.size[1]):
        if x + drawing.size[0] + 8 > width:
            x, y, shelf = 8, y + shelf + 8, 0
        drawing.corner, x, shelf = (x, y), x + drawing.size[0] + 8, max(shelf, drawing.size[1])
    height = y + shelf + 8
    pixels = np.zeros((height, width, 4), np.float32)
    pixels[..., 3] = 1
    for drawing in drawings:
        x, y = drawing.corner
        area = pixels[y:y + drawing.size[1], x:x + drawing.size[0]]
        area[..., 0], area[..., 1], area[..., 2] = drawing.height, drawing.paint_mask, drawing.dirt
    image = bpy.data.images.new("Details", width, height, alpha=False, float_buffer=True)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(pixels.ravel())
    image.update()
    for part in parts:
        layer = part.data.uv_layers.get("Detail") or part.data.uv_layers.new(name="Detail")
        uv = np.zeros(len(layer.uv) * 2, np.float32)
        layer.uv.foreach_get("vector", uv)
        uv = uv.reshape(-1, 2)
        drawing = drawings[part["drawing"]] if "drawing" in part else None
        if drawing:
            uv = ((uv - drawing.low) * DENSITY + drawing.corner) / (width, height)
        else:
            uv[:] = 2 / width, 2 / height
        layer.uv.foreach_set("vector", uv.astype(np.float32).ravel())
    print("SOLDIER: %d drawings in %dx%d" % (len(drawings), width, height))
    return image


# ---- Building blocks ----

def mesh_object(verts, faces, flat=None, outside=None, inside=0):
    """flat: each vertex's Detail UV. outside: a point the first face looks away from, for open meshes. inside: how many of the
    last faces are a plate's inside, which gets less of the texture."""
    mesh = bpy.data.meshes.new("part")
    mesh.from_pydata([tuple(v) for v in verts], [], faces)
    hidden = mesh.attributes.new("Inside", "BOOLEAN", "FACE")
    for i in range(len(faces) - inside, len(faces)):
        hidden.data[i].value = True
    layer = mesh.uv_layers.new(name="Detail")
    if flat:
        for loop in mesh.loops:
            layer.uv[loop.index].vector = flat[loop.vertex_index]
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    if outside is not None:
        bm.normal_update()
        if sum((f.calc_center_median() - outside).normalized().dot(f.normal) for f in bm.faces[:40]) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    if outside is None:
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


def finish(obj, slot, bones, mirror=False, smooth_angle=42):
    """Shades, assigns the material and rigid bone weights. mirror adds the right-hand copy; "only" makes just that."""
    weights = {bones: 1.0} if isinstance(bones, str) else bones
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
        if "drawing" in obj:
            other["drawing"] = obj["drawing"]
        copies.append((other, mirrored(weights)))
        if mirror == "only":
            bpy.data.objects.remove(copies.pop(0)[0])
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


def edge_normals(points, scale, closed=True):
    """Outward plan directions, as (degrees, along) per centimetre, for a counter-clockwise outline."""
    count, result = len(points), []
    for i in range(count):
        a, b = (points[i - 1], points[(i + 1) % count]) if closed else (points[max(i - 1, 0)], points[min(i + 1, count - 1)])
        dx, dy = (b[0] - a[0]) * scale, b[1] - a[1]
        length = math.hypot(dx, dy) or 1
        result.append((dy / length / scale, -dx / length))
    return result


class Profile:
    """Radii around an axis. rows: (distance along, front, outer, back, inner). Angle 0 is the front, 90 the outside.
    square: 2 is an ellipse, more is boxier."""

    def __init__(self, origin, axis, front, rows, out=Vector((1, 0, 0)), square=2.2):
        self.origin, self.axis = Vector(origin), Vector(axis).normalized()
        self.front = (Vector(front) - self.axis * self.axis.dot(Vector(front))).normalized()
        self.out = self.front.cross(self.axis)
        if self.out.dot(out) < 0:
            self.out = -self.out
        self.rows, self.square = rows, square
        self.columns = list(zip(*rows))

    def radii(self, along):
        return [interpolate(self.columns[0], column, along) for column in self.columns[1:]]

    def radius(self, along, degrees):
        front, out, back, inner = self.radii(along)
        c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        n = self.square
        return (abs(c / (front if c > 0 else back)) ** n + abs(s / (out if s > 0 else inner)) ** n) ** (-1 / n)

    def point(self, along, degrees, offset=0.0):
        r = max(self.radius(along, degrees) + offset, 0.02)
        a = math.radians(degrees)
        return self.origin + self.axis * along + (self.front * math.cos(a) + self.out * math.sin(a)) * r

    def shell(self, along, angles, thickness=1.2, offset=0.0, top=None, bottom=None, corner=1.4, edge=0.3, crown=0.0, form=None,
              creases=(), back=False, step=7.0, rise=2.4, soft=3.0, draw=None):
        """A curved plate with rolled edges. top and bottom move the ends at each angle, for pointed and slanted outlines, whose
        bends are rounded over +-soft degrees. crown bulges the middle, form(degrees, along) adds height, creases are
        (degrees, height, reach) ridges. back closes the inside, for plates one can look behind. draw gets a Drawing."""
        first, last = angles[0], angles[-1]
        middle = (first + last) / 2
        scale = math.radians(1) * (self.radius(sum(along) / 2, middle) + offset)
        top, bottom = top or [0] * len(angles), bottom or [0] * len(angles)
        low = lambda a: along[0] + bent(angles, top, a, soft)
        high = lambda a: along[1] + bent(angles, bottom, a, soft)

        def lift(a, t):
            u = min(max((a - first) / (last - first), 0), 1) * 2 - 1
            w = min(max((t - low(a)) / (high(a) - low(a)), 0), 1) * 2 - 1
            ridge = sum(h * max(0, 1 - abs(a - at) / reach) for at, h, reach in creases)
            return offset + crown * (1 - abs(u) ** 2.5) * (1 - abs(w) ** 2.5) + ridge + (form(a, t) if form else 0)

        # The flat top of the plate: columns that crowd together at the ends, where the corners are round.
        start, end = first + edge / scale, last - edge / scale
        round_ = min(corner, (high(first) - low(first)) * 0.45, (high(last) - low(last)) * 0.45, (end - start) * scale * 0.45)
        turns = [math.radians(a) for a in ((0, 30, 60, 90) if round_ < 0.8 else (0, 22.5, 45, 67.5, 90))]
        inner = [start + round_ / scale, end - round_ / scale]
        count = max(1, math.ceil((inner[1] - inner[0]) / step))
        flat = [inner[0] + (inner[1] - inner[0]) * i / count for i in range(count + 1)]
        for at, _, _ in creases:
            nearest = min(range(len(flat)), key=lambda i: abs(flat[i] - at))
            if 0 < nearest < len(flat) - 1:
                flat[nearest] = at
        columns = [(start + round_ * (1 - math.cos(t)) / scale, round_ * (1 - math.sin(t))) for t in turns[:-1]]
        columns += [(a, 0) for a in flat] + [(end - round_ * (1 - math.cos(t)) / scale, round_ * (1 - math.sin(t))) for t in reversed(turns[:-1])]
        steps = max(1, math.ceil(max(high(a) - low(a) for a, _ in columns) / rise))
        grid = [[(a, low(a) + edge + cut + (high(a) - low(a) - 2 * (edge + cut)) * i / steps) for i in range(steps + 1)] for a, cut in columns]
        verts, faces, plan = [], [], []

        def add(points, drop):
            index = len(verts)
            for a, t in points:
                verts.append(self.point(t, a, lift(a, t) - drop))
                plan.append(((a - middle) * scale, t))
            return index
        height, wide = steps + 1, len(grid)
        add([p for column in grid for p in column], 0)
        cells = [(c * height + i, (c + 1) * height + i, (c + 1) * height + i + 1, c * height + i + 1) for c in range(wide - 1) for i in range(steps)]
        faces += cells
        loop = [c * height for c in range(wide)] + [(wide - 1) * height + i for i in range(1, height)]
        loop += [c * height + steps for c in range(wide - 2, -1, -1)] + [i for i in range(steps - 1, 0, -1)]
        border = [grid[i // height][i % height] for i in loop]
        normals = edge_normals(border, scale)
        moved = lambda out: [(a + x * out, t + y * out) for (a, t), (x, y) in zip(border, normals)]
        rims = [(edge * math.sin(math.radians(t)), edge * (1 - math.cos(math.radians(t)))) for t in (35, 65, 90)]
        rims += [(edge, thickness - edge * 0.4), (edge * 0.6, thickness)] + ([(0, thickness)] if back else [(-0.8, thickness)])
        previous = loop
        for out, drop in rims:
            index = add(moved(out), drop)
            ring = list(range(index, index + len(loop)))
            faces += [(previous[(i + 1) % len(loop)], previous[i], ring[i], ring[(i + 1) % len(loop)]) for i in range(len(loop))]
            previous = ring
        if back:
            index = add([p for column in grid for p in column], thickness)
            faces += [tuple(index + i for i in reversed(cell)) for cell in cells]
        axis_point = self.origin + self.axis * grid[0][0][1]
        obj = mesh_object(verts, faces, plan, axis_point, len(cells) if back else 0)
        if draw:
            draw(Drawing(moved(edge), scale, middle))
            obj["drawing"] = len(drawings) - 1
        return obj

    def band(self, along, thickness=1.0, offset=0.0, columns=36, radius=0.3):
        """A closed ring with rounded edges."""
        section = rounded_rectangle(along[1] - along[0], thickness, min(radius, thickness * 0.45))
        middle = sum(along) / 2
        rings = [[self.point(middle + t, 360 * i / columns, offset - thickness / 2 + o) for t, o in section] for i in range(columns)]
        return loft(rings + rings[:1], close=False)

    def solid(self, columns=24, steps=24):
        low, high = self.rows[0][0], self.rows[-1][0]
        return loft([[self.point(low + (high - low) * r / steps, 360 * i / columns) for i in range(columns)] for r in range(steps + 1)])


class Dome(Profile):
    """A rounded top over nearly straight sides. radii: front, outer, back, inner."""

    def __init__(self, origin, radii, waist, crown, taper=0.10, square=2.15):
        self.waist, self.crown, self.taper, self.sides = waist, crown, taper, radii
        super().__init__(origin, UP, FRONT, [(waist, *radii), (crown, *radii)], square=square)

    def radii(self, along):
        if along > self.waist:
            k = max(1 - min((along - self.waist) / self.crown, 1) ** 2.1, 0) ** (1 / 2.1)
        else:
            k = 1 - self.taper * ((self.waist - along) / 12) ** 2
        return [r * k for r in self.sides]

    def hood(self, angles, heights, thickness, soft=1.5, draw=None, edge=0.35, rows=16):
        """A whole helmet from one piece: closed at the crown, its lower edge at heights over the angles -180..180."""
        columns, a = [], -180.0
        while a < 180:
            columns.append(a)
            steep = abs(bent(angles, heights, a + 1, soft) - bent(angles, heights, a, soft))
            a += min(6.0, max(0.8, 1.6 / max(steep, 1e-3)))
        columns.append(180.0)
        scale = math.radians(1) * self.sides[1]

        def height(bottom, k):
            start = (bottom - self.waist) / self.crown
            start = math.asin(start) if start > 0 else start
            turn = start + (math.radians(88.5) - start) * k
            return self.waist + self.crown * (math.sin(turn) if turn > 0 else turn)
        border = [(a, bent(angles, heights, max(min(a, 179.9), -179.9), soft)) for a in columns]
        normals = edge_normals(border, scale, closed=False)
        verts, faces, plan = [], [], []

        def add(points, offset):
            for a, t in points:
                verts.append(self.point(t, a, offset))
                plan.append((a * scale, t))
        for drop, (out, first) in ((thickness, (0, None)), (thickness - edge, (edge, None)), (edge, (edge, None)), (edge * 0.3, (edge * 0.7, None))):
            add([(a + x * out, t + y * out) for (a, t), (x, y) in zip(border, normals)], -drop)
        for r in range(rows + 1):
            add([(a, height(t, r / rows)) for a, t in border], 0)
        wide = len(columns)
        faces = [(r * wide + i, r * wide + i + 1, (r + 1) * wide + i + 1, (r + 1) * wide + i) for r in range(rows + 4) for i in range(wide - 1)]
        faces.reverse()
        obj = mesh_object(verts, faces, plan, self.origin + UP * self.waist)
        if draw:
            draw(Drawing(border + [(180, self.waist + self.crown), (-180, self.waist + self.crown)], scale, 0))
            obj["drawing"] = len(drawings) - 1
        return obj


def lathe(origin, axis, profile, segments=32):
    """profile: (distance along, radius) from one end to the other."""
    origin, axis = Vector(origin), Vector(axis).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    return loft([[origin + axis * d + (u * math.cos(t) + v * math.sin(t)) * max(r, 0.01) for t in (2 * math.pi * i / segments for i in range(segments))]
                 for d, r in profile])


def chamfered(length, radius, edge=0.25, start=0.0):
    """A lathe profile for a plain cylinder with rounded ends."""
    return [(start, radius - edge), (start + edge * 0.3, radius - edge * 0.3), (start + edge, radius),
            (start + length - edge, radius), (start + length - edge * 0.3, radius - edge * 0.3), (start + length, radius - edge)]


def pod(center, x, y, z, size, radius=0.8, taper=1.0, segments=3):
    """A box with every edge rounded; taper narrows the +z end."""
    center = Vector(center)
    x, y, z = (Vector(v).normalized() for v in (x, y, z))
    rings = []
    turns = [90 * i / segments for i in range(segments + 1)]
    for t in [-90 + a for a in turns] + turns:
        s, c = math.sin(math.radians(t)), math.cos(math.radians(t))
        level = (size[2] / 2 - radius) * (1 if t > 0 or (t == 0 and len(rings) > segments) else -1) + radius * s
        k = 1 + (taper - 1) * (level / size[2] + 0.5)
        rings.append([center + z * level + x * a * k + y * b * k for a, b in
                      rounded_rectangle(size[0] - 2 * radius * (1 - c), size[1] - 2 * radius * (1 - c), max(radius * c, 0.05), segments)])
    return loft(rings)


def sweep(path, section, up):
    """section(k) gives the cross-section's (sideways, upwards) points at k = 0..1 along the path; up(k) its upward direction."""
    rings = []
    for i, p in enumerate(path):
        k = i / (len(path) - 1)
        along = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        high = Vector(up(k))
        high = (high - along * along.dot(high)).normalized()
        side = along.cross(high)
        rings.append([p + side * a + high * b for a, b in section(k)])
    return loft(rings)


def tube(points, radius, count=24, segments=10):
    circle = [(radius * math.cos(2 * math.pi * i / segments), radius * math.sin(2 * math.pi * i / segments)) for i in range(segments)]
    return sweep(spline(points, count), lambda k: circle, lambda k: (0.13, 0.31, 0.94))


def limb(a, b, rows, square=2.2):
    a, b = BONES[a], BONES[b]
    return Profile(a, b - a, (0, -1, 0), rows, square=square)


FRONT, LEFT, UP = Vector((0, -1, 0)), Vector((1, 0, 0)), Vector((0, 0, 1))


# ---- Undersuit: one soft skin with some muscle to it, and weights copied from the mannequin ----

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
    (84, 9.0, 9.5, 7.0, 9.5), (92, 12.3, 16.0, 11.0, 16.0), (100, 13.2, 15.4, 10.0, 15.4), (108, 13.5, 13.4, 7.3, 13.4),
    (116, 14.3, 13.4, 7.2, 13.4), (124, 15.0, 15.8, 10.0, 15.8), (134, 15.6, 17.5, 13.5, 17.5), (142, 13.8, 17.0, 13.4, 17.0),
    (149, 9.5, 14.0, 11.5, 14.0), (154, 6.5, 7.5, 8.0, 7.5)])


THUMB_BACK = Vector((-0.478, -0.715, 0.51)).normalized()  # Out of the left thumb's nail, in the rest pose.


def undersuit():
    body = [TORSO.solid(32), capsule((0, 1.8, 150), (0, -0.7, 166), 6.8, 6.4)]
    hands = []
    b = lambda n: BONES[n + "_l"]
    calf = b("calf_twist_02") + Vector((0, 2.5, 0))
    for p, q, ra, rb in (
        ((9, 2, 146), b("upperarm"), 7.5, 6.8), (b("upperarm"), b("upperarm_twist_02"), 6.8, 5.8), (b("upperarm_twist_02"), b("lowerarm"), 5.6, 5.0),
        (b("lowerarm"), b("lowerarm_twist_02"), 5.0, 5.2), (b("lowerarm_twist_02"), b("hand"), 5.0, 3.3),
        ((8.7, -2.5, 92), b("thigh_twist_01"), 8.6, 8.9), (b("thigh_twist_01"), b("thigh_twist_02"), 8.9, 8.0), (b("thigh_twist_02"), b("calf"), 8.0, 6.0),
        (b("calf"), calf, 5.8, 6.6), (calf, b("foot"), 6.6, 4.0),
        # Muscle: neck to shoulder, back, buttocks, outer thigh, calf, biceps and triceps.
        ((3, 2.5, 155), (15, 3.5, 146.5), 4.0, 4.5), ((11, 6, 134), (8, 4, 118), 6.0, 4.0), ((8.2, 4.0, 91), (9.0, 2.5, 86), 8.0, 6.5),
        ((12.5, -4.5, 84), (12.6, -5.0, 64), 7.0, 5.0), ((12.0, 3.0, 82), (11.8, 2.6, 62), 6.0, 4.5),
        ((12.0, 4.5, 40), (13.0, 4.0, 30), 4.6, 4.0), ((25, -0.6, 134), (31, -1.0, 126), 3.8, 3.4), ((25.5, 5.4, 134), (31, 4.8, 127), 3.8, 3.0),
    ):
        part = capsule(p, q, ra, rb)
        body += [part, mirror_solid(part)]
    for finger, r in (("index", 1.05), ("middle", 1.1), ("ring", 1.05), ("pinky", 0.92)):
        chain = [b(f"{finger}_metacarpal"), b(f"{finger}_01"), b(f"{finger}_02"), b(f"{finger}_03")]
        chain.append(chain[3] + (chain[3] - chain[2]) * 0.8)
        for i, radius in enumerate((1.6, r * 1.1, r, r * 0.92)):
            hands.append(capsule(chain[i], chain[i + 1], radius, radius * 0.95, 12))
        hands.append(capsule(b("hand"), chain[0], 2.8, 1.7, 12))
    thumb = [b("thumb_01"), b("thumb_02"), b("thumb_03")]
    thumb.append(thumb[2] + (thumb[2] - thumb[1]) * 0.95)
    nail = lambda k: THUMB_BACK * k
    # Narrow between its joints, which stand out at the back, with a soft pad under the tip.
    for p, q, ra, rb in ((thumb[0], thumb[1], 1.75, 1.3), (thumb[1], thumb[2], 1.12, 0.95), (thumb[2], thumb[3], 0.95, 0.72),
                         (thumb[1] + nail(0.2), thumb[1].lerp(thumb[2], 0.08) + nail(0.2), 1.36, 1.3),
                         (thumb[2] + nail(0.25), thumb[2].lerp(thumb[3], 0.05) + nail(0.25), 1.18, 1.12),
                         (thumb[2].lerp(thumb[3], 0.45) - nail(0.18), thumb[2].lerp(thumb[3], 0.8) - nail(0.12), 0.88, 0.76)):
        hands.append(capsule(p, q, ra, rb, 14))
    hands += [mirror_solid(h) for h in hands]
    suit = join([fuse(body, 0.8, 10, 0.2), fuse(hands, 0.28, 3, 0.16)], "suit")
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
    crumple(suit)
    parts.append(suit)


def crumple(suit):
    """Marks where the suit creases around the joints and where it's ribbed. Fold: (along the limb, cos, sin) round each
    joint, in centimetres; FoldAmount and RibAmount: how much. The materials turn these into bumps."""
    b = lambda n: BONES[n + "_l"]
    zones = [  # Center, direction, reach along it, reach across it, folds, ribs.
        (b("lowerarm"), b("hand") - b("upperarm"), 7, 9, 1.0, 0), (b("upperarm") + Vector((1, 0, -4)), b("lowerarm") - b("upperarm"), 8, 11, 0.8, 0),
        (b("calf"), b("foot") - b("thigh"), 9, 12, 1.0, 0), (b("thigh") + Vector((0, 0, -5)), b("calf") - b("thigh"), 9, 13, 0.8, 0),
        (b("foot") + Vector((0, 0, 3)), UP, 5, 9, 0.7, 0), (b("hand"), b("hand") - b("lowerarm"), 3.5, 6, 0.6, 0),
        (b("thumb_03"), b("thumb_03") - b("thumb_02"), 1.0, 1.7, 0.6, 0), (b("thumb_02"), b("thumb_03") - b("thumb_01"), 1.0, 1.9, 0.5, 0)]
    zones += [(Vector((-c.x, c.y, c.z)), Vector((-d.x, d.y, d.z)), *rest) for c, d, *rest in zones]
    zones.append((Vector((0, 0, 111)), UP, 9, 24, 0, 1.0))
    mesh = suit.data
    fold = mesh.attributes.new("Fold", "FLOAT_VECTOR", "POINT")
    folds, ribs = (mesh.attributes.new(n, "FLOAT", "POINT") for n in ("FoldAmount", "RibAmount"))
    for i, vertex in enumerate(mesh.vertices):
        best = None
        for center, axis, reach, across, creased, ribbed in zones:
            axis = axis.normalized()
            offset = vertex.co - center
            along = offset.dot(axis)
            aside = offset - axis * along
            amount = min(1, 2 * max(0, 1 - abs(along) / reach)) if aside.length < across else 0
            if amount > 0 and (not best or amount > best[0]):
                best = (amount, along, aside.normalized() if aside.length > 0.01 else aside, creased, ribbed)
        if best:
            amount, along, aside, creased, ribbed = best
            fold.data[i].vector = (along, aside.x + aside.z, aside.y)
            folds.data[i].value, ribs.data[i].value = amount * creased, amount * ribbed


undersuit()


# ---- Helmet ----

SKULL = Dome((0, -2.0, 0), (11.4, 10.4, 11.9, 10.4), 172.5, 13.6)
FACE = Profile((0, -2.0, 0), UP, FRONT, [(157, 9.6, 7.0, 8, 7.0), (163, 11.2, 8.6, 9, 8.6), (169, 11.6, 9.4, 9, 9.4), (176, 10.2, 9.0, 9, 9.0)])


def helmet():
    head = "head"
    # One shell with the face cut out of it: over the brow, down the cheeks and round the nape.
    cut = [(0, 174.6), (22, 175.6), (42, 174.6), (49, 171.5), (57, 164.0), (66, 160.8), (92, 160.2), (125, 160.6), (155, 159.6), (180, 159.2)]
    angles = [-a for a, _ in reversed(cut[1:])] + [a for a, _ in cut]
    heights = [h for _, h in reversed(cut[1:])] + [h for _, h in cut]

    def shell_lines(d):
        d.rim(0.9)
        for s in (-1, 1):
            d.groove((s * 60, 176.8), (s * 84, 178.6), (s * 128, 178.2), (s * 180, 176.4))
            d.groove((s * 62, 176.9), (s * 66, 161))
            d.screws((s * 70, 175.2), (s * 122, 175.6))
    finish(SKULL.hood(angles, heights, 1.5, draw=shell_lines), "Plate", head)
    finish(FACE.solid(24, 10), "Suit", head)  # Closes the inside.

    # Faceplate: a dark wedge with a ridge down the middle and breather slots low on either side.
    def face_lines(d):
        d.groove((-52, 167), (-13, 164.6), (0, 166.4), (13, 164.6), (52, 167))
        for s in (-1, 1):
            d.slots((s * 26, 162.6), 3.6, 3, 1.15, 0.55, -0.18 * s)
        d.panel((14, 166.8), (40, 168.0), (44, 172.8), (12, 172.6), depth=0.15)
        d.panel((-10, 166.8), (-42, 168.0), (-44, 172.8), (-8, 172.8), depth=0.15)
    finish(FACE.shell((158.4, 175.8), [-66, -44, -22, 0, 22, 44, 66], 1.2, 0.9, creases=[(0, 1.7, 42)], corner=1.0, step=5, soft=0, draw=face_lines), "Metal", head)
    # Brow: a ledge over the optics, coming to a point between them.
    def brow_lines(d):
        d.rim(0.6)
        d.paint((-47, 178.2), (-20, 177.6), (-21, 179.4), (-46, 180.0))
        d.screws((-54, 176.6), (54, 176.6), radius=0.35)
    finish(SKULL.shell((174.4, 181.2), [-62, -44, -22, 0, 22, 44, 62], 2.0, 1.9, top=[-1.8, 0.2, 0.9, -0.5, 0.9, 0.2, -1.8], bottom=[-3.6, -1.0, 0.2, 0.9, 0.2, -1.0, -3.6],
                       corner=1.6, edge=0.45, back=True, creases=[(0, 0.7, 20)], step=5, rise=1.8, draw=brow_lines), "Plate", head)
    # Jaw: one guard from cheek to cheek, cut away in the middle under the ridge.
    def jaw_lines(d):
        d.rim(0.6)
        for s in (-1, 1):
            d.groove((s * 15, 157), (s * 19, 166), width=0.2)
            d.slots((s * 31, 161.2), 2.4, 3, 1.05, 0.5, -0.25 * s)
            d.screws((s * 62, 166.0), radius=0.4)
    finish(FACE.shell((158.0, 163.8), [-84, -66, -46, -24, -9, 0, 9, 24, 46, 66, 84], 1.6, 2.5, top=[5.0, 3.6, 1.6, 0.5, 0, 0, 0, 0.5, 1.6, 3.6, 5.0],
                      bottom=[7.4, 5.8, 2.4, 0.2, -0.2, -1.6, -0.2, 0.2, 2.4, 5.8, 7.4], corner=1.2, edge=0.4, back=True, creases=[(0, 1.0, 30)], step=5, soft=2, rise=1.8, draw=jaw_lines), "Plate", head)
    # A low crest from brow to nape.
    path, ups = [], []
    for i in range(23):
        t = math.radians(38 + 118 * i / 22)
        path.append(Vector((0, -2.0 - math.cos(t) * (11.4 if t < math.pi / 2 else 11.9), 172.5 + math.sin(t) * 13.6)))
        ups.append(Vector((0, -math.cos(t), math.sin(t))))

    def crest(k):
        end = max(1 - abs(2 * k - 1) ** 4, 0.05)
        w, h = 2.3 * (0.5 + 0.5 * end), 1.2 * end
        return [(-w, -0.6), (-w, h * 0.35), (-w * 0.82, h * 0.6), (-w * 0.45, h * 0.92), (0, h), (w * 0.45, h * 0.92), (w * 0.82, h * 0.6), (w, h * 0.35), (w, -0.6)]
    finish(sweep(path, crest, lambda k: ups[min(22, round(k * 22))]), "Accent", head)
    # Occiput: a second layer round the back, vented.
    def nape_lines(d):
        d.rim(0.7)
        d.groove((112, 164.6), (155, 163.4), (180, 163.4), (205, 163.4), (248, 164.6))
        d.slots((180, 168.2), 5.0, 3, 1.3, 0.6)
        d.screws((126, 168.5), (234, 168.5))
    finish(SKULL.shell((160.4, 172.6), [112, 134, 157, 180, 203, 226, 248], 1.4, 1.2, top=[3.4, 1.0, 0, 0, 0, 1.0, 3.4], bottom=[-3.0, -0.4, 0.6, 1.2, 0.6, -0.4, -3.0],
                       corner=1.8, edge=0.4, draw=nape_lines), "Plate", head)
    # Optics: the big one over the right eye, two small ones stepped down the left. (distance out, radius)
    for x, z, r, y in ((-4.4, 169.6, 2.45, -13.2), (3.5, 170.7, 1.25, -14.0), (6.1, 167.9, 0.95, -12.8)):
        base, direction = Vector((x, y, z)), Vector((x * 0.035, -1, 0))
        if x < 0:
            finish(lathe(base, direction, [(-1.5, r + 1.35), (0.7, r + 1.35), (0.95, r + 1.2), (1.05, r + 0.95), (1.05, r + 0.4)], 40), "Plate", head)
        long = 2.7 if x < 0 else 2.0
        barrel = [(-1.5, r + 0.7), (long - 0.95, r + 0.7), (long - 0.85, r + 0.58), (long - 0.65, r + 0.58), (long - 0.55, r + 0.7), (long - 0.15, r + 0.7),
                  (long, r + 0.55), (long, r + 0.25), (long - 0.12, r + 0.12), (long - 0.7, r)]
        finish(lathe(base, direction, barrel, 40), "Metal", head)
        lens = [(long - 0.75, r + 0.05)] + [(long - 0.75 + 0.6 * math.sin(math.radians(a)), r * math.cos(math.radians(a))) for a in (0, 20, 40, 60, 75, 89)]
        finish(lathe(base, direction, lens, 32), "Optic", head)
        if x < 0:
            finish(lathe(base, direction, [(long - 0.3, 0.62), (long - 0.12, 0.6), (long - 0.04, 0.4), (long - 0.04, 0.02)], 20), "Glow", head)
    # Comms discs over the ears, the left with an aerial.
    ear = [(-2.0, 4.0), (0.6, 4.0), (0.95, 3.7), (1.0, 3.2), (0.7, 3.0), (0.7, 2.6), (1.35, 2.5), (1.6, 2.2)]
    finish(lathe((9.6, -0.6, 169.6), LEFT, ear + [(1.6, 0.02)], 36), "Metal", head, True)
    finish(lathe((9.6, -0.6, 169.6), LEFT, [(1.4, 1.75), (1.8, 1.7), (1.95, 1.45), (1.95, 0.7), (1.7, 0.6), (1.7, 0.02)], 24), "Accent", head, True)
    finish(tube([(10.6, 2.6, 171.5), (10.9, 3.6, 175), (10.6, 5.2, 180.5)], 0.32, 8, 8), "Metal", head)


helmet()


# ---- Torso ----

def torso():
    chest = "spine_04"
    t = TORSO
    # Collar: a gorget round the back and sides, and a ribbed neck seal.
    neck = Profile((0, 1.0, 0), UP, FRONT, [(148, 11.6, 12.6, 11.0, 12.6), (158, 9.8, 10.4, 10.4, 10.4)])
    finish(neck.shell((149.5, 156.4), [44, 66, 90, 120, 150, 180, 210, 240, 270, 294, 316], 1.4, 0.6, top=[-2.5, -1, 0, 0, 0, 0, 0, 0, 0, -1, -2.5],
                      bottom=[-4.4, -2.4, -0.6, 0.6, 1.6, 2.0, 1.6, 0.6, -0.6, -2.4, -4.4], corner=1.6, edge=0.5, back=True, draw=lambda d: d.rim(0.8)), "Plate", chest)
    for i in range(5):
        ring = Profile((0, 1.5 - i * 0.45, 0), UP, FRONT, [(0, 7.2, 7.2, 7.2, 7.2), (200, 7.2, 7.2, 7.2, 7.2)], square=2)
        finish(ring.band((151.6 + i * 1.75, 153.2 + i * 1.75), 1.2, 0.25, radius=0.5), "Suit", "neck_01" if i < 3 else "neck_02")

    # Cuirass: one breastplate, shaped over the chest, notched for the neck and cut away at the arms.
    def pecs(a, z):
        return 1.5 * math.exp(-((abs(a) - 36) / 24) ** 2 - ((z - 138.5) / 6.5) ** 2) - 1.0 * math.exp(-(a / 9) ** 2)

    def chest_lines(d):
        d.rim(0.9)
        for s in (-1, 1):
            d.groove((s * 10, 124), (s * 11, 133), (s * 17, 144), (s * 23, 151), width=0.26)
            d.groove((s * 11, 133), (s * 50, 131.6), (s * 80, 134.6), width=0.26)
            d.panel((s * 24, 126.2), (s * 52, 126.8), (s * 55, 129.4), (s * 25, 129.6), depth=0.45, radius=0.4)
            d.screws((s * 17, 127.6), (s * 64, 129.4), (s * 28, 147.4), (s * 63, 137.4))
        d.panel((30, 139.5), (52, 139.8), (48, 145.8), (30, 145.4), depth=-0.18)
        d.slots((40.5, 142.6), 4.6, 3, 1.35, 0.55)
        d.paint((-36, 153), (-27, 153), (-38, 134.4), (-47, 134.8))
        d.paint((-24.5, 153), (-22, 153), (-33, 134.0), (-35.5, 134.2))
    angles = [-80, -66, -48, -30, -14, 0, 14, 30, 48, 66, 80]
    finish(t.shell((124, 149), angles, 2.0, 2.3, top=[4.5, 2.2, 0.6, -0.8, -2.0, -2.8, -2.0, -0.8, 0.6, 2.2, 4.5], bottom=[-13.5, -8.5, 1.6, 2.0, 0.2, -1.8, 0.2, 2.0, 1.6, -8.5, -13.5],
                   corner=2.2, edge=0.55, form=pecs, back=True, step=6, rise=2.0, draw=chest_lines), "Plate", chest)
    finish(t.shell((123.4, 143.5), [-6.5, 0, 6.5], 1.4, 2.6, top=[0, -1.4, 0], corner=1.0, edge=0.3, form=lambda a, z: pecs(a, z) * 0.6, step=4,
                   draw=lambda d: d.rim(0.5).slots((0, 131), 1.8, 5, 1.5, 0.55)), "Metal", chest)
    finish(t.shell((127.2, 128.7), [29, 39, 49], 0.7, 2.42, corner=0.5, edge=0.15, form=pecs, step=5), "Glow", chest, True)
    # Straps over the shoulders tie the front to the back.
    path = spline([(9.6, -10.2, 146.0), (10.4, -7.4, 151.0), (11.0, -0.8, 154.6), (10.8, 5.6, 153.6), (9.8, 9.8, 147.0)], 17)
    finish(sweep(path, lambda k: rounded_rectangle(6.0, 1.6, 0.6), lambda k: (0.35, 0, 1) if 0.25 < k < 0.75 else (0.3, -0.75 if k < 0.5 else 0.75, 0.75)), "Plate", chest, True)
    finish(sweep(path[5:9], lambda k: rounded_rectangle(6.6, 2.2, 0.6), lambda k: (0.35, -0.15, 1)), "Metal", chest, True)
    # Flanks under the arms.
    finish(t.shell((118.5, 131.5), [70, 84, 98, 112], 1.3, 1.5, top=[1.5, 0, 0, 1.5], corner=1.8, edge=0.4,
                   draw=lambda d: d.rim(0.8).slots((90, 125.5), 6.0, 5, 1.7, 0.7, 0.15)), "Metal", chest, True)

    # Backplate, with the shoulder blades in it.
    def blades(a, z):
        return 1.2 * math.exp(-((abs(a - 180) - 42) / 20) ** 2 - ((z - 139) / 7) ** 2) - 0.7 * math.exp(-((a - 180) / 11) ** 2)

    def back_lines(d):
        d.rim(0.9)
        for s in (-1, 1):
            d.groove((180 + s * 15, 121), (180 + s * 15, 151))
            d.groove((180 + s * 15, 131), (180 + s * 48, 129.5), (180 + s * 80, 133))
            d.screws((180 + s * 58, 143), (180 + s * 62, 129))
    finish(t.shell((121, 149.5), [100, 114, 132, 156, 180, 204, 228, 246, 260], 2.0, 2.1, top=[5.5, 3, 0.6, -0.6, -1.4, -0.6, 0.6, 3, 5.5],
                   bottom=[-14, -8, 0.6, 1.4, 1.0, 1.4, 0.6, -8, -14], corner=2.2, edge=0.55, form=blades, back=True, step=6, draw=back_lines), "Plate", chest)
    for z, bone in ((103, "spine_01"), (109, "spine_02"), (115, "spine_03"), (121, chest), (127, chest), (133, chest), (139, chest), (145, chest)):
        finish(t.shell((z, z + 5.2), [166, 173, 180, 187, 194], 1.8, 2.0 + (1.7 if z >= 121 else 0), top=[1.6, 0.6, 0, 0.6, 1.6], bottom=[1.6, 0.6, 0, 0.6, 1.6],
                       corner=0.8, edge=0.35, creases=[(180, 0.8, 12)], soft=1.5, step=5), "Metal", bone)
    # Power cell on the right, radiator on the left, and a hose between them.
    cell = chamfered(21, 4.1, 0.9)
    finish(lathe((-8.8, 18.6, 125), (0, -0.05, 1), cell, 32), "Metal", chest)
    for z, slot in ((127.0, "Plate"), (134.0, "Accent"), (141.2, "Plate")):
        finish(lathe((-8.8, 18.6 - (z - 125) * 0.05, z), (0, -0.05, 1), [(0, 3.9), (0, 4.5), (0.15, 4.65), (2.2, 4.65), (2.35, 4.5), (2.35, 3.9)], 32), slot, chest)
    finish(lathe((-8.8, 17.55, 145.4), (0, -0.05, 1), [(0, 2.4), (1.1, 2.4), (1.4, 2.1), (1.4, 1.3), (2.4, 1.2), (2.6, 0.9)], 20), "Metal", chest)
    finish(pod((8.4, 17.2, 135.5), LEFT, (0, 1, 0), UP, (10.4, 6.6, 18.5), 1.5, 0.88, 4), "Plate", chest)
    finish(pod((8.4, 19.6, 135.0), LEFT, (0, 1, 0), UP, (7.8, 2.4, 14.0), 0.6, 0.9), "Metal", chest)
    for i in range(6):
        finish(pod((8.4, 20.8, 129.6 + i * 2.15), LEFT, (0, 1, -0.45), (0, 0.45, 1), (6.8, 1.6, 0.8), 0.3), "Metal", chest)
    finish(tube([(-8.8, 17.3, 147.6), (-8.0, 17.4, 150.3), (-3.0, 17.0, 150.6), (3.5, 17.0, 150.0), (7.6, 17.2, 147.6), (8.2, 17.3, 143.5)], 0.85, 26), "Suit", chest)

    # Belly: overlapping bands that bend with the spine.
    for z, bone, half in ((103.2, "spine_01", 66), (108.8, "spine_02", 61), (114.4, "spine_03", 57)):
        angles = [-half, -half * 0.66, -half * 0.33, 0, half * 0.33, half * 0.66, half]
        lines = lambda d, z=z, half=half: d.rim(0.7).groove((-half * 0.45, z - 1), (-half * 0.4, z + 7)).groove((half * 0.45, z - 1), (half * 0.4, z + 7))
        finish(t.shell((z, z + 6.8), angles, 1.3, 1.3 + (z - 103) * 0.07, top=[2.2, 1, 0, -0.9, 0, 1, 2.2], bottom=[0, 0, 0, -0.9, 0, 0, 0],
                       corner=1.6, edge=0.4, form=lambda a, h, z=z: 0.9 * (z + 6.8 - h) / 6.8 - 0.35 * math.exp(-(a / 6) ** 2), back=True, rise=1.8, draw=lines), "Plate", bone)
    # Belt, buckle, groin plate and pouches.
    finish(t.band((97.6, 102.4), 1.2, 1.6, 44), "Metal", "pelvis")
    finish(t.shell((96.6, 103.4), [-17, -8.5, 0, 8.5, 17], 1.4, 2.5, top=[0.8, 0, 0, 0, 0.8], bottom=[-0.8, 0, 0, 0, -0.8], corner=1.2, edge=0.4, step=5,
                   draw=lambda d: d.rim(0.6).panel((-7, 98.8), (7, 98.8), (7, 101.2), (-7, 101.2), depth=0.2).paint((-7, 98.8), (7, 98.8), (7, 101.2), (-7, 101.2), radius=0.4)), "Metal", "pelvis")
    groin = Profile((0, -1, 0), UP, FRONT, [(80, 7.5, 6, 6, 6), (88, 10.5, 9, 8, 9), (97, 13.0, 14, 11, 14)])
    finish(groin.shell((80.5, 97.2), [-36, -18, 0, 18, 36], 1.5, 1.1, top=[9.5, 3.6, 0, 3.6, 9.5], corner=1.5, edge=0.45, creases=[(0, 0.8, 26)], back=True, step=6,
                       draw=lambda d: d.rim(0.8).groove((-24, 94), (0, 91.5), (24, 94))), "Plate", "pelvis")
    finish(groin.shell((87, 97.2), [142, 161, 180, 199, 218], 1.5, 1.8, top=[5, 1.4, 0, 1.4, 5], corner=1.8, edge=0.45, back=True, draw=lambda d: d.rim(0.8)), "Plate", "pelvis")
    for degrees, wide in ((114, 5.4), (138, 6.2)):
        p = t.point(98.2, degrees, 3.6)
        out = (t.point(98.2, degrees, 4.6) - p).normalized()
        side = UP.cross(out)
        finish(pod(p, side, out, UP, (wide, 3.8, 7.4), 0.9), "Suit", "pelvis", True)
        finish(pod(p + UP * 2.3 + out * 0.25, side, out, UP, (wide + 0.4, 4.0, 3.2), 0.7), "Suit", "pelvis", True)
        finish(pod(p + UP * 1.4 + out * 2.3, side, out, UP, (1.5, 0.6, 1.6), 0.25), "Metal", "pelvis", True)
    # Hip plates ride halfway between pelvis and thigh, so crouching doesn't push the leg through them.
    hip = Profile((0, -1.5, 0), UP, FRONT, [(78, 13, 21.8, 13, 21.8), (88, 13.6, 20.8, 13, 20.8), (98, 13.5, 18.5, 12.5, 18.5)])
    finish(hip.shell((79, 98.4), [46, 64, 82, 100, 118], 1.5, 0.5, top=[8, 2.6, 0, 2, 7.5], bottom=[-1, 0, 0, 0, -1], corner=2.2, edge=0.5, crown=0.5, back=True,
                     draw=lambda d: d.rim(0.9).groove((46, 92.5), (118, 92.5)).paint((69, 92.1), (95, 92.1), (93, 85.4), (82, 82.8), (71, 85.4)).screws((56, 95), (108, 95))),
           "Plate", {"pelvis": 0.5, "thigh_l": 0.5}, True)


torso()


# ---- Arms ----

def arms():
    upper = limb("upperarm_l", "lowerarm_l", [
        (-10.5, 3.0, 3.0, 3.6, 3.0), (-9, 6.0, 6.0, 7.0, 5.6), (-6, 8.6, 8.4, 9.6, 7.4), (-1, 10.2, 9.8, 11.0, 8.0), (7, 10.0, 9.6, 10.6, 7.6), (14, 8.2, 8.0, 9.0, 7.0), (28, 6.2, 5.6, 7.0, 6.0)])
    shoulder = {"upperarm_l": 0.6, "clavicle_l": 0.4}
    wide = [-84, -56, -28, 0, 28, 56, 84, 112, 140, 168, 196]

    # Both shoulders have a cap and a band under it; the left carries a heavier one, over the top.
    def cap_lines(d):
        d.rim(0.9)
        d.paint((36, 0.5), (76, 0.5), (74, 6.6), (56, 8.4), (38, 6.6))
        d.screws((10, 1.5), (102, 1.5))
    finish(upper.shell((-9.3, 8.4), wide[1:-1], 1.5, 0.5, top=[3, 1.2, 0.2, 0, 0, 0, 0.2, 1.2, 3], bottom=[-6.5, -3.4, -1, 1, 1.8, 1, -1, -3.4, -6.5],
                       corner=2.4, edge=0.5, back=True, step=9, draw=cap_lines), "Plate", shoulder, "only")
    finish(upper.shell((6.2, 15), wide[1:-1], 1.3, -0.1, top=[-3, -2, 0, 0.8, 1.4, 0.8, 0, -2, -3], bottom=[-6, -3.2, -1, 0.8, 1.6, 0.8, -1, -3.2, -6],
                       corner=2, edge=0.4, back=True, step=9, draw=lambda d: d.rim(0.7)), "Plate", {"upperarm_l": 1.0}, "only")

    def heavy_lines(d):
        d.rim(1.1)
        d.groove((-60, 1.2), (0, -3.6), (56, -5.0), (112, -3.6), (172, 1.2), width=0.26)
        d.paint((-60, 1.6), (0, -3.2), (56, -4.6), (56, -2.8), (0, -1.4), (-60, 3.4))
        d.paint((172, 1.6), (112, -3.2), (56, -4.6), (56, -2.8), (112, -1.4), (172, 3.4))
        d.digits((56, 2.0), "07", 4.6)
        d.screws((-8, 1.4), (122, 1.4), radius=0.55)
    finish(upper.shell((-9.6, 6.6), wide, 1.8, 2.4, top=[4.5, 2.4, 0.8, 0, 0, 0, 0, 0, 0.8, 2.4, 4.5], bottom=[-6.5, -4.2, -2, 0, 1.4, 2.2, 1.4, 0, -2, -4.2, -6.5],
                       corner=2.6, edge=0.65, back=True, step=9, draw=heavy_lines), "Plate", shoulder)
    finish(upper.shell((4.4, 12.4), wide[1:-1], 1.5, 1.7, top=[-3, -2, 0, 1.2, 2, 1.2, 0, -2, -3], bottom=[-6, -3.4, -1, 1, 2, 1, -1, -3.4, -6],
                       corner=2.2, edge=0.55, back=True, step=9, draw=lambda d: d.rim(0.9)), "Plate", {"upperarm_l": 0.85, "clavicle_l": 0.15})
    finish(upper.shell((10.4, 17.2), wide[2:-2], 1.4, 0.7, top=[-2, 0, 1.0, 1.6, 1.0, 0, -2], bottom=[-3.4, -1, 0.8, 1.6, 0.8, -1, -3.4],
                       corner=2, edge=0.5, back=True, step=9, draw=lambda d: d.rim(0.9)), "Plate", "upperarm_l")
    # Upper arm guard and elbow.
    finish(upper.shell((15.2, 24), [-10, 20, 50, 80, 110, 140, 160], 1.2, 0.6, top=[2.4, 0.4, -0.6, -1, -0.6, 0.4, 2.4], bottom=[-2.4, -0.4, 0.8, 1.2, 0.8, -0.4, -2.4], corner=1.8,
                       edge=0.4, crown=0.4, step=9, draw=lambda d: d.rim(0.8).groove((20, 21.4), (80, 22.4), (140, 21.4))), "Plate", "upperarm_l", "only")
    finish(upper.shell((17.4, 24), [10, 45, 80, 115, 150], 1.2, 0.2, bottom=[-2, 0.4, 1.2, 0.4, -2], corner=1.8, edge=0.4, step=9, draw=lambda d: d.rim(0.8)), "Plate", "upperarm_l")
    fore = limb("lowerarm_l", "hand_l", [(-4, 5.4, 5.2, 6.4, 5.6), (3, 6.0, 6.2, 6.8, 6.4), (10, 6.4, 6.8, 6.8, 6.4), (18, 5.6, 5.9, 5.6, 5.2), (24, 4.5, 4.8, 4.4, 4.0), (28, 4.2, 4.4, 4.0, 3.7)])
    finish(fore.shell((-5, 4.2), [122, 142, 161, 180, 199, 218, 238], 1.4, 0.9, top=[3, 1.2, 0.2, 0, 0.2, 1.2, 3], bottom=[-3.4, -1, 0.4, 1.4, 0.4, -1, -3.4], corner=1.6, edge=0.45, crown=1.0,
                      back=True, step=9, rise=1.8, draw=lambda d: d.rim(0.8).screws((180, -0.4), radius=0.7)), "Metal", {"lowerarm_l": 0.5, "upperarm_l": 0.5}, True)

    # Forearm: an armored sleeve split along the inside, with a raised panel, a lit status bar and a wrist ring.
    def sleeve_lines(d):
        d.rim(0.8)
        d.groove((-72, 19.6), (0, 20.2), (80, 21.0), (160, 20.2), (232, 19.6))
        d.groove((16, 3), (24, 19.8))
        d.groove((150, 3), (142, 20))
        d.panel((50, 7.4), (116, 7.4), (110, 17.0), (83, 18.8), (56, 17.0), depth=-0.28, radius=0.5)
        d.paint((60, 7.6), (106, 7.6), (104, 11.6), (62, 11.6))
        d.panel((68, 14.0), (98, 14.0), (98, 15.0), (68, 15.0), depth=0.35, radius=0.3, line=False)
        d.screws((34, 6.5), (34, 17.6), (132, 6.5), (132, 17.6), radius=0.38)
    sleeve = {"lowerarm_l": 0.6, "lowerarm_twist_01_l": 0.4}
    finish(fore.shell((5.4, 23.6), [-72, -42, -12, 20, 50, 80, 110, 140, 170, 200, 232], 1.3, 0.8, top=[2, 1, 0, -0.8, -1.8, -2.4, -1.8, -0.8, 0, 1, 2],
                      bottom=[-1, 0, 0, 0.4, 0.8, 1, 0.8, 0.4, 0, 0, -1], corner=1.6, edge=0.45, back=True, step=9, draw=sleeve_lines), "Plate", sleeve, True)
    finish(fore.shell((13.9, 15.1), [68, 75.5, 83, 90.5, 98], 0.5, 0.95, corner=0.4, edge=0.12), "Glow", sleeve, True)
    finish(fore.band((24.2, 26.6), 1.1, 0.7, 32, 0.4), "Metal", "lowerarm_twist_01_l", True)

    # Hand: a curved plate on the back, a knuckle bar and a plate over each finger bone.
    b = lambda n: BONES[n + "_l"]
    along = (b("middle_01") - b("hand")).normalized()
    across = (b("pinky_01") - b("index_01")).normalized()
    back = along.cross(across).normalized()
    if (b("middle_03") - b("middle_01")).dot(back) > 0:  # Fingers curl toward the palm.
        back = -back
    across = back.cross(along).normalized()
    if across.dot(b("pinky_01") - b("index_01")) < 0:
        across = -across
    length = (b("middle_01") - b("hand")).length
    middle = (b("index_01") + b("pinky_01")) / 2 - b("middle_01")
    palm = Profile(b("hand"), along + middle / length, back, [(-1, 2.4, 3.2, 2, 3.2), (3, 2.3, 4.0, 2, 4.0), (length, 1.9, 4.7, 2, 4.7)], out=across, square=2.6)

    def hand_lines(d):
        d.rim(0.5)
        d.panel((-22, 2.4), (22, 2.4), (26, 5.4), (-26, 5.4), depth=-0.12, radius=0.3)
        d.slots((0, 3.9), 2.2, 2, 1.0, 0.4)
    finish(palm.shell((0.8, length - 0.8), [-66, -33, 0, 33, 66], 0.8, 0.6, top=[1.2, 0.2, 0, 0.2, 1.2], bottom=[-1.6, -0.2, 0, -0.2, -1.6], corner=0.9, edge=0.25, back=True, step=11, rise=1.6,
                      draw=hand_lines), "Plate", "hand_l", True)
    for finger, radius in (("index", 1.05), ("middle", 1.1), ("ring", 1.05), ("pinky", 0.92)):
        for joint, following, k in (("01", "02", 1.08), ("02", "03", 0.98)):
            a, c = b(f"{finger}_{joint}"), b(f"{finger}_{following}")
            r, size = radius * k, (c - a).length
            bone = Profile(a, c - a, back, [(-1, r, r, r, r), (size, r * 0.95, r * 0.95, r, r * 0.95)], out=across, square=2.4)
            finish(bone.shell((-0.35, size - 0.5) if joint == "01" else (0, size - 0.2), [-74, -37, 0, 37, 74], 0.4, 0.38, top=[0.6, 0.1, 0, 0.1, 0.6], bottom=[-0.4, 0, 0.1, 0, -0.4],
                              corner=0.5, edge=0.16, step=22, rise=1.4, soft=8), "Plate" if joint == "01" else "Metal", f"{finger}_{joint}_l", True)

    # Thumb: one plate that flares up over the middle joint into a squared knuckle, and a small flat one on the slimmer tip.
    a, c = b("thumb_02"), b("thumb_03")
    size = (c - a).length
    side = (c - a).cross(THUMB_BACK)
    first = Profile(a, c - a, THUMB_BACK, [(-1, 1.4, 1.3, 1.2, 1.3), (0.5, 1.3, 1.22, 1.1, 1.22), (size * 0.5, 1.06, 1.08, 1, 1.08), (size - 0.35, 1.42, 1.2, 1, 1.2), (size + 0.6, 1.46, 1.2, 1, 1.2)],
                    out=side, square=3.4)
    finish(first.shell((-0.2, size + 0.3), [-70, -46, 0, 46, 70], 0.45, 0.36, top=[0.6, 0.2, 0, 0.2, 0.6], bottom=[-0.7, -0.1, 0, -0.1, -0.7], corner=0.35, edge=0.13, back=True, step=12, rise=0.7,
                       soft=5), "Plate", "thumb_02_l", True)
    tip = Profile(c, c - a, THUMB_BACK, [(-1, 1.0, 1.0, 1, 1.0), (1.0, 0.98, 0.96, 1, 0.96), (3.2, 0.74, 0.78, 1, 0.78)], out=side, square=3.4)
    finish(tip.shell((0.95, 2.45), [-52, -26, 0, 26, 52], 0.3, 0.26, corner=0.3, edge=0.11, step=12, rise=0.7), "Metal", "thumb_03_l", True)


arms()


# ---- Legs ----

def legs():
    thigh = limb("thigh_l", "calf_l", [(0, 11.6, 10.4, 9.0, 8.0), (10, 12.2, 10.8, 9.8, 9.0), (22, 11.6, 10.4, 8.8, 8.6), (34, 9.6, 8.2, 7.4, 7.4), (43, 8.0, 6.8, 6.4, 6.0)])

    def thigh_lines(d):
        d.rim(1.0)
        d.panel((-12, 15.0), (24, 14.0), (26, 28.5), (8, 31.4), (-10, 28.5), depth=-0.3, radius=0.6)
        d.groove((40, 10), (38, 37), width=0.24)
        d.groove((38, 27.2), (128, 25.0), width=0.24)
        d.paint((42, 27.8), (126, 25.6), (126, 28.0), (42, 30.2))
        d.panel((60, 13.0), (98, 12.6), (98, 22.0), (60, 22.6), depth=0.22, radius=0.5)
        d.slots((79, 17.6), 4.6, 4, 1.8, 0.7, -0.1)
        d.screws((49, 13), (110, 13), (50, 24.4), (8, 17), (8, 27.6))
    finish(thigh.shell((9, 35.4), [-46, -24, 0, 21, 42, 63, 84, 105, 128], 1.6, 0.9, top=[8, 4.4, 1.6, 0.2, -0.4, 0, 1, 2.8, 6], bottom=[-6, -2.4, 0, 0.6, 0, -1.4, -2.8, -5, -9],
                       corner=2.4, edge=0.55, crown=0.7, creases=[(8, 0.7, 30)], back=True, step=7, draw=thigh_lines), "Plate", "thigh_l", True)
    finish(thigh.shell((13, 32), [148, 171, 194, 218], 1.4, 2.4, top=[2.4, 0, 0, 2.4], bottom=[-3.4, 0, 0, -3.4], corner=2.2, edge=0.5, crown=0.5,
                       draw=lambda d: d.rim(0.9).groove((148, 20), (218, 20)).slots((183, 25), 4.4, 3, 1.5, 0.6)), "Plate", "thigh_l", True)
    for along in (15, 27):  # Straps round the back.
        finish(thigh.shell((along, along + 2.6), [118, 145, 170, 195, 220, 245, 270, 295, 322], 0.6, 0.25, corner=0.4, edge=0.2, step=12), "Suit", "thigh_l", True)
        finish(thigh.shell((along - 0.3, along + 2.9), [250, 265, 280], 0.6, 0.6, corner=0.5, edge=0.2), "Metal", "thigh_l", True)

    shin = limb("calf_l", "foot_l", [(-9, 7.2, 6.0, 6.0, 5.6), (-2, 9.0, 7.0, 6.6, 6.4), (5, 8.2, 7.4, 8.4, 7.0), (14, 7.6, 8.2, 11.6, 7.4), (24, 6.6, 7.4, 10.8, 6.6), (36, 5.8, 6.0, 7.0, 5.6), (43, 6.0, 6.0, 6.4, 5.8)])
    knee = {"thigh_l": 0.5, "calf_l": 0.5}

    def knee_lines(d):
        d.rim(0.9)
        d.paint((-20, -3.6), (20, -3.6), (24, 0.6), (0, 4.6), (-24, 0.6))
        d.groove((-20, -4.0), (20, -4.0), (24.8, 0.7), (0, 5.2), (-24.8, 0.7), (-20, -4.0))
        d.screws((-46, 0), (46, 0))
    finish(shin.shell((-8.4, 6.2), [-72, -48, -24, 0, 24, 48, 72], 1.6, 0.8, top=[5, 1.6, 0.2, 0, 0.2, 1.6, 5], bottom=[-6, -1.8, 0.6, 2.4, 0.6, -1.8, -6], corner=2.2, edge=0.55, crown=1.4,
                      creases=[(0, 0.6, 30)], form=lambda a, z: 1.3 * max(0, z) / 6, back=True, step=7, rise=1.8, draw=knee_lines), "Plate", knee, True)
    # Greave: a sharp ridge down the shin, and a separate calf plate.
    greave = limb("calf_l", "foot_l", [(row[0], row[1] + 0.6, *row[2:]) for row in shin.rows])

    def greave_lines(d):
        d.rim(0.9)
        d.groove((-104, 13.6), (0, 14.8), (104, 12.8), width=0.24)
        d.groove((-104, 29.6), (0, 31.4), (104, 28.8), width=0.24)
        for s in (-1, 1):
            d.groove((s * 26, 14), (s * 22, 31), width=0.2)
        d.panel((42, 16.6), (84, 15.8), (84, 24.6), (62, 27.2), (42, 25.2), depth=-0.3, radius=0.5)
        d.paint((52, 17.8), (74, 17.4), (74, 22.0), (52, 22.4))
        d.slots((-55, 21.8), 3.6, 4, 1.7, 0.6)
        d.screws((-88, 17), (-84, 27), (96, 16.5), (92, 26.6))
    finish(greave.shell((7.4, 36.4), [-106, -80, -52, -26, 0, 26, 52, 80, 106], 1.6, 0.7, top=[-1.4, -0.4, 0, 0, 0, 0, 0, -0.4, -1.4], bottom=[1, 0.6, 0, -1.2, -2.6, -1.2, 0, 0.6, 1],
                        corner=2.0, edge=0.5, creases=[(0, 1.5, 26)], back=True, step=7, draw=greave_lines), "Plate", "calf_l", True)
    finish(shin.shell((8.6, 32), [118, 139, 160, 180, 200, 221, 242], 1.5, 0.8, top=[3, 0.8, 0, 0, 0, 0.8, 3], bottom=[-4.4, -1, 0.8, 1.6, 0.8, -1, -4.4], corner=2.2, edge=0.5, crown=0.4, step=8,
                      draw=lambda d: d.rim(0.9).slots((180, 17), 4.4, 4, 1.7, 0.7).groove((118, 24.6), (180, 26.4), (242, 24.6))), "Plate", "calf_l", True)
    finish(shin.band((35.5, 43.5), 3.0, 0.5, 36, 1.0), "Suit", "calf_l", True)
    finish(shin.band((38.2, 40.4), 0.9, 1.0, 36, 0.35), "Metal", "calf_l", True)

    # Boot, along the foot: (distance ahead of the ankle, half width, top).
    ankle, ball = BONES["foot_l"], BONES["ball_l"]
    ahead = Vector((ball.x - ankle.x, ball.y - ankle.y, 0)).normalized()
    across = ahead.cross(UP)
    if across.x < 0:
        across = -across
    floor = Vector((ankle.x, ankle.y, 0))
    LAST = [(-8.6, 2.2, 6.0), (-7.4, 3.8, 9.6), (-4.5, 4.9, 12.2), (0, 5.2, 13.2), (4, 5.0, 12.2), (9, 5.1, 9.6), (14, 5.5, 7.6), (19, 5.7, 6.4), (23.5, 5.2, 5.4), (26.5, 3.9, 4.4), (28, 2.2, 3.2)]
    at, halves, tops = zip(*LAST)

    def boot(start, end, slot, bone, grow=0.0, low=1.6, ends=(0.5, 0.5), height=None):
        """A piece of the boot between two distances, grow bigger than the foot; ends: how round it closes."""
        count = max(4, math.ceil((end - start) / 1.3))
        stations = []
        for i in range(count + 1):
            d = start + (end - start) * i / count
            stations.append((d, 0.0))
        e = 0.4
        stations = [(start, e)] + [(start + e * 0.3, e * 0.3)] + [(max(start + e, min(end - e, d)), 0) for d, _ in stations] + [(end - e * 0.3, e * 0.3), (end, e)]
        rings = []
        for d, shrink in stations:
            half, top = interpolate(at, halves, d) + grow - shrink, interpolate(at, tops, d) + grow - shrink
            if height:
                top = min(top, height(d) - shrink)
            c, ring = floor + ahead * d, []
            for i in range(17):
                a = math.radians(-8 + 196 * i / 16)
                x, z = math.cos(a), math.sin(a)
                x, z = math.copysign(abs(x) ** 0.75, x), math.copysign(abs(z) ** 0.85, z)
                lean = 1 - 0.28 * max(z, 0) ** 2 * min(1, max(0, (top - 6) / 6))
                ring.append(c + across * (half * x * lean) + UP * (low + shrink + max(z, -0.05) * (top - low)))
            rings.append(ring)
        finish(loft(rings), slot, bone, True)

    def sole(start, end, low, high, grow, bone):
        rings, count = [], 14
        ds = [start + (end - start) * (0.5 - 0.5 * math.cos(math.pi * i / count)) for i in range(count + 1)]
        outline = [(d, (interpolate(at, halves, d) + grow) * (0.62, 0.9, 1)[min(i, count - i, 2)]) for i, d in enumerate(ds)]
        for z, inset in ((low, 0.35), (low + 0.25, 0.05), (high - 0.3, 0), (high, 0.25)):
            ring = [floor + ahead * d + across * (h - inset) + UP * z for d, h in outline]
            rings.append(ring + [floor + ahead * d - across * (h - inset) + UP * z for d, h in reversed(outline)])
        finish(loft(rings), "Suit", bone, True)

    boot(-8.4, 15.4, "Suit", "foot_l")
    boot(14.2, 27.6, "Suit", "ball_l", 0.0)
    boot(17.6, 28.2, "Plate", "ball_l", 0.45)  # Toe cap.
    boot(-9.0, -3.6, "Plate", "foot_l", 0.5, height=lambda d: 9.6)  # Heel cup.
    boot(4.4, 9.4, "Plate", "foot_l", 0.65, low=3.4)  # Instep.
    boot(9.0, 14.6, "Plate", "foot_l", 0.5, low=3.0)
    boot(-3.2, 4.0, "Metal", "foot_l", 0.35, low=3.6, height=lambda d: 6.4)
    sole(-9.4, 3.2, 0.0, 2.3, 0.75, "foot_l")
    sole(2.6, 15.2, 0.9, 2.3, 0.45, "foot_l")
    sole(8.6, 15.0, 0.0, 1.4, 0.75, "foot_l")
    sole(14.8, 28.8, 0.0, 2.3, 0.75, "ball_l")


legs()


# ---- Join, unwrap, bake ----

details = pack_drawings()
soldier = join(parts, "SKM_Soldier")
cleaned = bmesh.new()
cleaned.from_mesh(soldier.data)
bmesh.ops.triangulate(cleaned, faces=[f for f in cleaned.faces if len(f.verts) > 4])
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


def math_node(nodes, link, operation, *values):
    node = nodes.new("ShaderNodeMath")
    node.operation = operation
    for socket, value in zip(node.inputs, values):
        if isinstance(value, (int, float)):
            socket.default_value = value
        else:
            link(value, socket)
    return node.outputs[0]


def surface(material_name, nodes, link):
    """The modelled surface's nodes: (normal, paint, clean), from the drawings, the suit's folds and a fine grain."""
    coords = nodes.new("ShaderNodeTexCoord")
    uv = nodes.new("ShaderNodeUVMap")
    uv.uv_map = "Detail"
    drawn = nodes.new("ShaderNodeTexImage")
    drawn.image, drawn.interpolation, drawn.extension = details, "Cubic", "EXTEND"
    link(uv.outputs[0], drawn.inputs[0])
    split = nodes.new("ShaderNodeSeparateColor")
    link(drawn.outputs[0], split.inputs[0])
    height, paint, dirt = split.outputs
    grain = nodes.new("ShaderNodeTexVoronoi" if material_name == "Suit" else "ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 1.9 if material_name == "Suit" else 7.0
    link(coords.outputs["Object"], grain.inputs["Vector"])
    height = math_node(nodes, link, "ADD", height, math_node(nodes, link, "MULTIPLY", grain.outputs[0], {"Suit": 0.05, "Metal": 0.004, "Optic": 0, "Glow": 0}.get(material_name, 0.006)))
    if material_name == "Suit":
        def attribute(name):
            node = nodes.new("ShaderNodeAttribute")
            node.attribute_name = name
            return node
        fold = attribute("Fold")
        stretch = nodes.new("ShaderNodeVectorMath")
        stretch.operation = "MULTIPLY"
        stretch.inputs[1].default_value = (0.34, 0.75, 0.75)
        link(fold.outputs["Vector"], stretch.inputs[0])
        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value, noise.inputs["Detail"].default_value, noise.inputs["Distortion"].default_value = 1.0, 1.5, 0.5
        link(stretch.outputs[0], noise.inputs["Vector"])
        crease = math_node(nodes, link, "ABSOLUTE", math_node(nodes, link, "SUBTRACT", noise.outputs[0], 0.5))
        crease = math_node(nodes, link, "MINIMUM", math_node(nodes, link, "MULTIPLY", crease, 7.0), 1.0)
        height = math_node(nodes, link, "ADD", height, math_node(nodes, link, "MULTIPLY", math_node(nodes, link, "MULTIPLY", crease, 0.55), attribute("FoldAmount").outputs["Fac"]))
        axis = nodes.new("ShaderNodeSeparateXYZ")
        link(fold.outputs["Vector"], axis.inputs[0])
        rib = math_node(nodes, link, "ABSOLUTE", math_node(nodes, link, "SINE", math_node(nodes, link, "MULTIPLY", axis.outputs[0], math.pi / 1.9)))
        rib = math_node(nodes, link, "MULTIPLY", math_node(nodes, link, "POWER", rib, 0.5), 0.5)
        ribbed = attribute("RibAmount").outputs["Fac"]
        height = math_node(nodes, link, "ADD", height, math_node(nodes, link, "MULTIPLY", rib, ribbed))
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = 1.0
    link(height, bump.inputs["Height"])
    return bump.outputs[0], paint, math_node(nodes, link, "SUBTRACT", 1.0, math_node(nodes, link, "MULTIPLY", dirt, 0.75))


PAINT = (0.36, 0.075, 0.02)
PAINT_FLOOR = 0.1  # Alpha never reaches 0, where Unreal's importer would overwrite the other channels.


def dress(procedural):
    """Gives the materials their surface, for looking at: straight from the nodes, or from the baked textures."""
    for material in soldier.data.materials:
        nodes, link = material.node_tree.nodes, material.node_tree.links.new
        shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
        output = next(n for n in nodes if n.type == "OUTPUT_MATERIAL")
        for node in list(nodes):
            if node not in (shader, output):
                nodes.remove(node)
        color = shader.inputs["Base Color"].default_value[:]
        if procedural:
            normal, paint, clean = surface(material.name, nodes, link)
            wear = None
        else:
            uv = nodes.new("ShaderNodeUVMap")
            uv.uv_map = "UVMap"
            images = {}
            for kind in ("Mask", "Normal"):
                images[kind] = nodes.new("ShaderNodeTexImage")
                images[kind].image = bpy.data.images[f"T_Soldier_{kind}"]
                link(uv.outputs[0], images[kind].inputs[0])
            split = nodes.new("ShaderNodeSeparateColor")
            link(images["Mask"].outputs[0], split.inputs[0])
            clean, wear, paint = split.outputs[0], split.outputs[1], math_node(nodes, link, "DIVIDE", math_node(nodes, link, "SUBTRACT", images["Mask"].outputs["Alpha"], PAINT_FLOOR), 1 - PAINT_FLOOR)
            bent_normal = nodes.new("ShaderNodeNormalMap")
            bent_normal.uv_map = "UVMap"
            link(images["Normal"].outputs[0], bent_normal.inputs["Color"])
            normal = bent_normal.outputs[0]
        link(normal, shader.inputs["Normal"])

        def mix(a, b, factor, kind="MIX"):
            node = nodes.new("ShaderNodeMix")
            node.data_type, node.blend_type = "RGBA", kind
            for value, socket in ((factor, node.inputs[0]), (a, node.inputs[6]), (b, node.inputs[7])):
                if isinstance(value, (int, float, tuple)):
                    socket.default_value = value
                else:
                    link(value, socket)
            return node.outputs[2]
        shade = mix(tuple(color), (*PAINT, 1), paint) if material.name in ("Plate", "Metal") else tuple(color)
        if wear and material.name in ("Plate", "Accent", "Metal"):
            shade = mix(shade, (0.12, 0.115, 0.11, 1) if material.name != "Metal" else (0.34, 0.34, 0.35, 1), math_node(nodes, link, "MULTIPLY", wear, 0.6))
        link(mix((0, 0, 0, 1), shade, clean), shader.inputs["Base Color"])


def unwrap():
    bpy.ops.object.select_all(action="DESELECT")
    soldier.select_set(True)
    bpy.context.view_layer.objects.active = soldier
    soldier.data.uv_layers.active = soldier.data.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    # A sleeve that wraps further round than this would fold over itself.
    bpy.ops.uv.smart_project(angle_limit=math.radians(44), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
    bm = bmesh.from_edit_mesh(soldier.data)
    layer, inside = bm.loops.layers.uv["UVMap"], bm.faces.layers.bool["Inside"]
    for face in bm.faces:
        if face[inside]:  # Moved clear of the rest, or islands that share an edge would stay joined.
            for loop in face.loops:
                loop[layer].uv = loop[layer].uv * 0.35 + Vector((3, 0))
    bmesh.update_edit_mesh(soldier.data)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method="ADD", margin=0.0007, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    soldier.data.uv_layers["UVMap"].active_render = True


def bake():
    scene.render.engine = "CYCLES"
    try:
        cycles = bpy.context.preferences.addons["cycles"].preferences
        cycles.compute_device_type = "OPTIX"
        cycles.get_devices()
        for device in cycles.devices:
            device.use = device.type == "OPTIX"
        scene.cycles.device = "GPU"
    except TypeError:
        print("SOLDIER: baking on the processor")
    scene.cycles.samples = 64
    scene.render.bake.margin = 8
    originals = list(soldier.data.materials)
    images = {}
    for kind in ("Mask", "Paint", "Normal"):
        image = images[kind] = bpy.data.images.new(f"T_Soldier_{kind}", TEXTURE_SIZE, TEXTURE_SIZE, alpha=kind == "Mask")
        image.colorspace_settings.name = "Non-Color"
        image.alpha_mode = "CHANNEL_PACKED"
        for index, original in enumerate(originals):
            material = bpy.data.materials.new("bake")
            material.use_nodes = True
            nodes, link = material.node_tree.nodes, material.node_tree.links.new
            nodes.clear()
            output = nodes.new("ShaderNodeOutputMaterial")
            target = nodes.new("ShaderNodeTexImage")
            target.image = image
            nodes.active = target
            normal, paint, clean = surface(original.name, nodes, link)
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
                link(geometry.outputs["True Normal"], dot.inputs[1])
                edge = nodes.new("ShaderNodeMapRange")
                edge.inputs["From Min"].default_value, edge.inputs["From Max"].default_value = 0.985, 0.88
                link(dot.outputs["Value"], edge.inputs["Value"])
                convex = nodes.new("ShaderNodeMapRange")
                convex.inputs["From Min"].default_value, convex.inputs["From Max"].default_value = 0.45, 0.8
                link(ao.outputs["AO"], convex.inputs["Value"])
                worn = math_node(nodes, link, "MULTIPLY", edge.outputs["Result"], convex.outputs["Result"])
                coords = nodes.new("ShaderNodeTexCoord")
                noise = nodes.new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 0.22
                noise.inputs["Detail"].default_value = 9.0
                link(coords.outputs["Object"], noise.inputs["Vector"])
                combine = nodes.new("ShaderNodeCombineColor")
                if original.name in ("Optic", "Glow"):  # Down in their barrels, they would come out black.
                    combine.inputs[0].default_value = 1.0
                else:
                    link(math_node(nodes, link, "MULTIPLY", ao.outputs["AO"], clean), combine.inputs[0])
                link(worn, combine.inputs[1])
                link(noise.outputs[0], combine.inputs[2])
                baked = combine.outputs[0]
            else:
                baked = paint
            if kind == "Normal":
                shader = nodes.new("ShaderNodeBsdfDiffuse")
                link(normal, shader.inputs["Normal"])
            else:
                shader = nodes.new("ShaderNodeEmission")
                link(baked, shader.inputs["Color"])
            link(shader.outputs[0], output.inputs["Surface"])
            soldier.data.materials[index] = material
        bpy.ops.object.bake(type="NORMAL" if kind == "Normal" else "EMIT")
    for index, original in enumerate(originals):
        soldier.data.materials[index] = original
    pixels = {}
    for kind in ("Mask", "Paint"):
        pixels[kind] = np.empty(TEXTURE_SIZE * TEXTURE_SIZE * 4, np.float32)
        images[kind].pixels.foreach_get(pixels[kind])
    pixels["Mask"][3::4] = PAINT_FLOOR + (1 - PAINT_FLOOR) * pixels["Paint"][0::4]
    images["Mask"].pixels.foreach_set(pixels["Mask"])
    bpy.data.images.remove(images["Paint"])
    for kind in ("Mask", "Normal"):
        images[kind].filepath_raw = os.path.join(OUT, f"T_Soldier_{kind}.png")
        images[kind].file_format = "PNG"
        images[kind].save()


if "--no-bake" in ARGS:
    dress(procedural=True)
else:
    unwrap()
    bake()
    dress(procedural=False)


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
        ("headside", (85, -25, 175), (0, 0, 168), 32, (900, 900)), ("chest", (-60, -150, 150), (0, 0, 135), 36, (900, 900)),
        ("legs", (110, -190, 60), (0, 0, 45), 34, (900, 900)), ("hand", (130, -90, 120), (50, -10, 108), 24, (900, 900)),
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

if "--no-bake" not in ARGS:  # Only the bake needed these.
    soldier.data.uv_layers.remove(soldier.data.uv_layers["Detail"])
    bpy.data.images.remove(details)
for name in ("Fold", "FoldAmount", "RibAmount", "Inside"):
    soldier.data.attributes.remove(soldier.data.attributes[name])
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
