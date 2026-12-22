"""Model the Drydock map. Runs headless, or inside an open Blender (it rebuilds a scene named Drydock and leaves others):

    blender --background --factory-startup --python scripts/blender/create_drydock.py -- [--no-export]

Writes to etc/art/drydock: Drydock.glb (one mesh per module), Drydock_Collision.glb (plain versions for collision),
Drydock.json (surface colours, placements, lights and starts), the surface textures and Drydock.blend (to look at; edits there are
lost on the next run). Then run scripts/editor/create_drydock_map.py in the Unreal editor.

An original map: a ship-repair hall, 112 m x 64 m, that matches itself turned 180 degrees, so neither end has an
advantage. Metres, +Z up. For the west side (x < 0; the east is the same, turned):

- Quay: the spawn platform, 3 m up, screened by a container, with ramps down to the floor.
- Crane catwalk: 6 m up along the north wall, reached from the quay, with a ramp down at its far end.
- Workshop: enclosed, along the south wall, with window slits onto the middle and a roof reached from the quay.
- Middle: a hull section across the hall, open at both ends, with cut-away plates to shoot through and an exposed deck
  5 m up. It stands over the slip, a trench 2.5 m deep along the hall: the long low sightline runs under the keel.
"""

import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = globals().get("REPO") or os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "drydock")
os.makedirs(OUT, exist_ok=True)

HALF_X, HALF_Y = 56.0, 32.0
EAVES, RIDGE = 14.0, 18.0
SLIP_X, SLIP_Y, SLIP_Z = 34.0, 5.0, -2.5
QUAY_Z, CATWALK_Z, ROOF_Z, DECK_Z = 3.0, 6.0, 4.2, 4.8

# Slot: colour, metallic, roughness, texture set, emission.
SURFACES = {
    "Concrete": ((0.30, 0.29, 0.27), 0.0, 0.72, "Concrete", 0),
    "ConcreteDark": ((0.13, 0.14, 0.14), 0.0, 0.55, "Concrete", 0),
    "SteelTeal": ((0.035, 0.17, 0.17), 0.1, 0.48, "Steel", 0),
    "SteelDark": ((0.07, 0.075, 0.08), 0.6, 0.5, "Steel", 0),
    "Cladding": ((0.33, 0.37, 0.36), 0.1, 0.6, "Steel", 0),
    "HullRed": ((0.30, 0.045, 0.025), 0.1, 0.62, "Steel", 0),
    "HullWhite": ((0.58, 0.57, 0.52), 0.1, 0.5, "Steel", 0),
    "Plaster": ((0.50, 0.49, 0.44), 0.0, 0.8, "Concrete", 0),
    "Orange": ((0.72, 0.17, 0.02), 0.1, 0.45, "Steel", 0),
    "Bronze": ((0.55, 0.30, 0.10), 1.0, 0.32, "Steel", 0),
    "Wood": ((0.24, 0.14, 0.07), 0.0, 0.8, "Concrete", 0),
    "Marking": ((0.75, 0.74, 0.68), 0.0, 0.6, "Concrete", 0),
    "LampWarm": ((1.0, 0.62, 0.30), 0.0, 0.5, None, 12),
    "LampCool": ((0.62, 0.85, 1.0), 0.0, 0.5, None, 12),
}
SLOTS = list(SURFACES)

modules = {}
current = None


class Module:
    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.slots = [], [], []
        self.cverts, self.cfaces = [], []


def module(name):
    global current
    current = modules[name] = Module(name)


def emit(verts, faces, slot):
    base = len(current.verts)
    current.verts += [tuple(v) for v in verts]
    current.faces += [tuple(base + i for i in f) for f in faces]
    current.slots += [SLOTS.index(slot)] * len(faces)


def collide(verts, faces):
    base = len(current.cverts)
    current.cverts += [tuple(v) for v in verts]
    current.cfaces += [tuple(base + i for i in f) for f in faces]


HEX = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]


def box_mesh(size, bevel):
    """A box centred on the origin with chamfered edges, as (verts, faces)."""
    h = [s / 2 for s in size]
    b = min(bevel, min(h) * 0.45)
    if b <= 0:
        sx, sy, sz = h
        return [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
                (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)], HEX
    verts, index = [], {}
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                for axis in range(3):
                    s = (sx, sy, sz)
                    index[s, axis] = len(verts)
                    verts.append(tuple(s[i] * (h[i] - (0 if i == axis else b)) for i in range(3)))
    faces = []

    def face(ids, outward):
        a, c, d = (Vector(verts[i]) for i in ids[:3])
        faces.append(tuple(ids) if (c - a).cross(d - a).dot(Vector(outward)) > 0 else tuple(reversed(ids)))

    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        for sign in (-1, 1):
            ids = []
            for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                s = [0, 0, 0]
                s[axis], s[u], s[v] = sign, su, sv
                ids.append(index[tuple(s), axis])
            face(ids, [sign if i == axis else 0 for i in range(3)])
        for su in (-1, 1):  # The four edges running along this axis.
            for sv in (-1, 1):
                lo, hi = [0, 0, 0], [0, 0, 0]
                lo[axis], hi[axis] = -1, 1
                lo[u] = hi[u] = su
                lo[v] = hi[v] = sv
                lo, hi = tuple(lo), tuple(hi)
                out = [0, 0, 0]
                out[u], out[v] = su, sv
                face([index[lo, u], index[hi, u], index[hi, v], index[lo, v]], out)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                face([index[(sx, sy, sz), a] for a in range(3)], (sx, sy, sz))
    return verts, faces


def solid(matrix, size, slot, bevel=0.02, col=True, show=True):
    if show:
        verts, faces = box_mesh(size, bevel)
        emit([matrix @ Vector(v) for v in verts], faces, slot)
    if col:
        verts, faces = box_mesh(size, 0)
        collide([matrix @ Vector(v) for v in verts], faces)


def box(x0, x1, y0, y1, z0, z1, slot, bevel=0.02, col=True, show=True):
    center = Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    solid(Matrix.Translation(center), (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), slot, bevel, col, show)


def tiles(x0, x1, y0, y1, z0, z1, slot, step, bevel=0.025):
    """A slab shown as separate pours with joints between them, over one collision box."""
    nx, ny = max(1, round((x1 - x0) / step)), max(1, round((y1 - y0) / step))
    for i in range(nx):
        for j in range(ny):
            box(x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx, y0 + (y1 - y0) * j / ny,
                y0 + (y1 - y0) * (j + 1) / ny, z0, z1, slot, bevel, col=False)
    box(x0, x1, y0, y1, z0, z1, slot, show=False)


def beam(a, b, width, depth, slot, bevel=0.012, col=True):
    """A box running from a to b. depth is its size across the upward direction."""
    a, b = Vector(a), Vector(b)
    along = b - a
    x = along.normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.99 else Vector((0, 1, 0))
    y = up.cross(x).normalized()
    z = x.cross(y)
    matrix = Matrix((x, y, z)).transposed().to_4x4()
    matrix.translation = (a + b) / 2
    solid(matrix, (along.length, width, depth), slot, bevel, col)
    return matrix


def girder(a, b, size, slot, col=True):
    """An I-beam from a to b."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.99 else Vector((0, 1, 0))
    z = x.cross(up.cross(x).normalized())
    t = size * 0.12
    off = z * (size - t) / 2
    beam(a + off, b + off, size * 0.8, t, slot, col=False)
    beam(a - off, b - off, size * 0.8, t, slot, col=False)
    beam(a, b, t, size - 2 * t, slot, bevel=0, col=False)
    if col:
        y = up.cross(x).normalized()
        matrix = Matrix((x, y, z)).transposed().to_4x4()
        matrix.translation = (a + b) / 2
        solid(matrix, ((b - a).length, size * 0.8, size), slot, show=False)


def tube(a, b, radius, slot, sides=12, inner=0.0, col=True):
    """A cylinder (or, with inner, a pipe) from a to b."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    u = x.orthogonal().normalized()
    v = x.cross(u)
    ring = [u * math.cos(2 * math.pi * i / sides) + v * math.sin(2 * math.pi * i / sides) for i in range(sides)]
    verts = [a + r * radius for r in ring] + [b + r * radius for r in ring]
    faces = [(i, (i + 1) % sides, sides + (i + 1) % sides, sides + i) for i in range(sides)]
    if inner > 0:
        verts += [a + r * inner for r in ring] + [b + r * inner for r in ring]
        for i in range(sides):
            j = (i + 1) % sides
            faces += [(2 * sides + j, 2 * sides + i, 3 * sides + i, 3 * sides + j),
                      (j, i, 2 * sides + i, 2 * sides + j), (sides + i, sides + j, 3 * sides + j, 3 * sides + i)]
    else:
        faces += [tuple(reversed(range(sides))), tuple(range(sides, 2 * sides))]
    emit(verts, faces, slot)
    if col:
        collide(verts, faces)


def plate(corners, thickness, slot, bevel_in=0.0, col=True):
    """A flat-ish slab from four corners (counter-clockwise seen from outside), growing inward."""
    p = [Vector(c) for c in corners]
    n = (p[2] - p[0]).cross(p[3] - p[1]).normalized()
    if bevel_in:
        mid = sum(p, Vector()) / 4
        p = [c + (mid - c).normalized() * bevel_in for c in p]
    verts = [c - n * thickness for c in p] + p
    emit(verts, HEX, slot)
    if col:
        full = [Vector(c) for c in corners]
        collide([c - n * thickness for c in full] + full, HEX)


def corrugated(origin, u, v, width, height, slot, pitch=0.3, depth=0.05):
    """A sheet of trapezoid ribs. Its front faces u x v; the ribs run along v. No collision: put a box behind it."""
    origin, u, v = Vector(origin), Vector(u).normalized(), Vector(v).normalized()
    n = u.cross(v)
    count = max(1, round(width / pitch))
    p = width / count
    profile = []
    for i in range(count):
        profile += [(i * p, 0), (i * p + p * 0.3, 0), (i * p + p * 0.5, depth), (i * p + p * 0.8, depth)]
    profile.append((width, 0))
    verts = [origin + u * s + n * d for s, d in profile] + [origin + u * s + n * d + v * height for s, d in profile]
    k = len(profile)
    emit(verts, [(i, i + 1, k + i + 1, k + i) for i in range(k - 1)], slot)


def ramp(low, high, width, slot, thickness=0.25, ribs=True):
    """A walkable slab whose top runs from low to high."""
    low, high = Vector(low), Vector(high)
    x = (high - low).normalized()
    y = Vector((0, 0, 1)).cross(x).normalized()
    z = x.cross(y)
    drop = z * thickness / 2
    beam(low - drop, high - drop, width, thickness, slot)
    if ribs:
        steps = int((high - low).length / 0.5)
        for i in range(1, steps):
            c = low + (high - low) * i / steps
            beam(c - y * (width / 2 - 0.15), c + y * (width / 2 - 0.15), 0.05, 0.03, "SteelDark", bevel=0, col=False)


def railing(a, b, slot="Orange", panel=False):
    a, b = Vector(a), Vector(b)
    count = max(1, round((b - a).length / 2.0))
    up = Vector((0, 0, 1))
    for i in range(count + 1):
        p = a + (b - a) * i / count
        beam(p, p + up * 1.1, 0.06, 0.06, slot)
    for h in (0.55, 1.1):
        beam(a + up * h, b + up * h, 0.06, 0.06, slot)
    beam(a + up * 0.08, b + up * 0.08, 0.03, 0.16, "SteelDark")
    if panel:
        beam(a + up * 0.6, b + up * 0.6, 0.05, 0.9, "SteelTeal")


def column(x, y, z0, z1, size, slot="SteelTeal"):
    girder((x, y, z0), (x, y, z1), size, slot)
    box(x - size * 0.8, x + size * 0.8, y - size * 0.8, y + size * 0.8, z0, z0 + 0.06, "SteelDark", col=False)


def text(string, size, matrix, slot, depth=0.02):
    curve = bpy.data.curves.new("text", "FONT")
    curve.body, curve.size, curve.extrude = string, size, depth
    curve.align_x, curve.align_y = "CENTER", "CENTER"
    curve.resolution_u = 3
    obj = bpy.data.objects.new("text", curve)
    mesh = bpy.data.meshes.new_from_object(obj)
    emit([matrix @ v.co for v in mesh.vertices], [tuple(p.vertices) for p in mesh.polygons], slot)
    bpy.data.objects.remove(obj)
    bpy.data.curves.remove(curve)
    bpy.data.meshes.remove(mesh)


def facing(position, yaw):
    """A matrix for upright text that is read by someone looking along yaw (degrees)."""
    return Matrix.Translation(position) @ Matrix.Rotation(math.radians(yaw - 90), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X")


# ---------------------------------------------------------------- Shell of the hall
module("Floor")  # Half the floor (north) and half the slip; placed twice.
box(-58, -SLIP_X, 0, 34, -4, 0, "Concrete", show=False)
box(SLIP_X, 58, 0, 34, -4, 0, "Concrete", show=False)
tiles(-58, -SLIP_X, 0, 8, -4, 0, "Concrete", 4)
tiles(SLIP_X, 58, 0, 8, -4, 0, "Concrete", 4)
tiles(-58, 58, 8, 34, -4, 0, "Concrete", 4.4)
tiles(-SLIP_X, 9.5, SLIP_Y, 8, -4, 0, "Concrete", 4)
tiles(18.5, SLIP_X, SLIP_Y, 8, -4, 0, "Concrete", 4)
tiles(-SLIP_X, SLIP_X, 0, 8, -4.5, SLIP_Z, "ConcreteDark", 4)
ramp((12, 6.5, SLIP_Z), (18.5, 6.5, 0), 3, "Concrete", 0.4)  # A way out half-way along.
wedge = [(12, 5.02, SLIP_Z), (18.5, 5.02, SLIP_Z), (18.5, 5.02, -0.05), (12, 7.98, SLIP_Z), (18.5, 7.98, SLIP_Z), (18.5, 7.98, -0.05)]
for add in (lambda f: emit(wedge, f, "ConcreteDark"), lambda f: collide(wedge, f)):
    add([(0, 1, 2), (5, 4, 3), (0, 2, 5, 3), (1, 4, 5, 2), (0, 3, 4, 1)])
plate([(28, 0, SLIP_Z), (SLIP_X, 0, 0), (SLIP_X, SLIP_Y, 0), (28, SLIP_Y, SLIP_Z)], 0.5, "Concrete")
plate([(-SLIP_X, 0, 0), (-28, 0, SLIP_Z), (-28, SLIP_Y, SLIP_Z), (-SLIP_X, SLIP_Y, 0)], 0.5, "Concrete")
for x0, x1 in ((-SLIP_X, 9.5), (18.5, SLIP_X)):  # Steel edge and paint along the slip.
    box(x0, x1, SLIP_Y - 0.02, SLIP_Y + 0.25, -0.3, 0.015, "SteelDark", 0.005, col=False)
    for i in range(int((x1 - x0) / 1.2)):
        x = x0 + 0.3 + i * 1.2
        plate([(x, 5.35, 0.008), (x + 0.55, 5.35, 0.008), (x + 0.95, 5.8, 0.008), (x + 0.4, 5.8, 0.008)], 0.01, "Orange", col=False)
for y in (1.4,):  # Cradle rail along the slip floor.
    box(-28, 28, y - 0.09, y + 0.09, SLIP_Z, SLIP_Z + 0.1, "SteelDark", 0.01, col=False)
for x in range(-26, 27, 4):  # Ribs down the slip wall.
    if not 8 < x < 20:
        box(x - 0.2, x + 0.2, SLIP_Y - 0.12, SLIP_Y + 0.1, SLIP_Z, -0.3, "Concrete", col=False)
box(-42, -9, 18.4, 18.55, -0.01, 0.008, "Marking", 0, col=False)
box(9, 42, 18.4, 18.55, -0.01, 0.008, "Marking", 0, col=False)

module("WallLong")  # North wall, facing south.
box(-57, 57, HALF_Y, HALF_Y + 0.6, 0, 9, "ConcreteDark")
box(-57, 57, HALF_Y, HALF_Y + 0.6, 13, EAVES + 0.6, "SteelDark")
box(-57, 57, HALF_Y + 0.25, HALF_Y + 0.35, 9, 13, "SteelDark", show=False)  # The windows still stop bullets.
corrugated((-57, HALF_Y, 2.4), (1, 0, 0), (0, 0, 1), 114, 6.4, "Cladding", 0.42, 0.07)
tiles(-57, 57, HALF_Y - 0.18, HALF_Y, 0, 2.4, "Concrete", 4.07)
for i in range(15):
    x = -56 + i * 8
    column(x, HALF_Y - 0.42, 0, EAVES, 0.55)
    for k in range(1, 5):
        if i < 14:
            box(x + k * 1.6 - 0.04, x + k * 1.6 + 0.04, HALF_Y + 0.2, HALF_Y + 0.4, 9, 13, "SteelDark", 0.01, col=False)
for z in (9.0, 11.0, 12.95):
    box(-57, 57, HALF_Y - 0.05, HALF_Y + 0.4, z - 0.07, z + 0.07, "SteelTeal", col=False)
girder((-56, HALF_Y - 1.1, 10.6), (56, HALF_Y - 1.1, 10.6), 0.7, "Orange")  # Travelling-crane rail.
for i in range(3):  # Service pipes.
    tube((-56, HALF_Y - 0.4, 7.2 + 0.4 * i), (56, HALF_Y - 0.4, 7.2 + 0.4 * i), 0.1, "SteelDark" if i else "HullRed", 10, col=False)

module("WallEnd")  # West wall, facing east: the shut dock door.
box(-HALF_X - 0.6, -HALF_X, -33, 33, 0, 19, "SteelDark")
corrugated((-HALF_X, -HALF_Y, 0), (0, 1, 0), (0, 0, 1), 20, 14.5, "Cladding", 0.42, 0.07)
corrugated((-HALF_X, 12, 0), (0, 1, 0), (0, 0, 1), 20, 14.5, "Cladding", 0.42, 0.07)
for i in range(16):
    z = 0.05 + i * 0.75
    box(-HALF_X, -HALF_X + 0.18, -11.6, 11.6, z, z + 0.7, "SteelTeal", 0.06, col=False)
for y in (-12, 12):
    column(-HALF_X + 0.4, y, 0, 14, 0.8, "Orange")
girder((-HALF_X + 0.4, -12.4, 12.6), (-HALF_X + 0.4, 12.4, 12.6), 1.0, "Orange")
for y in (-26, -19, 19, 26):
    column(-HALF_X + 0.35, y, 0, 15, 0.5)
text("DRYDOCK", 2.6, facing((-HALF_X + 0.2, 0, 9.4), 180), "Marking")
corrugated((-HALF_X, -12, 14), (0, 1, 0), (0, 0, 1), 24, 4.6, "Cladding", 0.42, 0.07)

module("Truss")  # Spans the hall across y; placed along x.
girder((0, -HALF_Y, EAVES), (0, HALF_Y, EAVES), 0.35, "SteelTeal")
for side in (-1, 1):
    girder((0, side * HALF_Y, EAVES + 0.35), (0, 0, RIDGE), 0.35, "SteelTeal")
    for i in range(1, 8):
        y, top = side * i * 4, RIDGE - i * 0.5
        beam((0, y, EAVES), (0, y, top), 0.12, 0.12, "SteelTeal")
        beam((0, y, EAVES), (0, y - side * 4, top + 0.5), 0.1, 0.1, "SteelTeal")
beam((0, 0, EAVES), (0, 0, RIDGE), 0.16, 0.16, "SteelTeal")

module("Roof")  # Half the roof (north). Skylight bays are open: the glass is long gone.
for i in range(14):
    x0 = -56 + 8 * i
    for j in range(4):
        y0, y1 = 8 * j, 8 * j + 8
        z0, z1 = RIDGE + 0.35 - y0 / 8, RIDGE + 0.35 - y1 / 8
        if j in (1, 2) and i % 3 != (0 if j == 1 else 2):
            for k in range(5):
                beam((x0 + 1.6 * k, y0, z0), (x0 + 1.6 * k, y1, z1), 0.07, 0.1, "SteelDark", col=False)
            for k in range(1, 3):
                y = y0 + 8 * k / 3
                beam((x0, y, z0 - k / 3), (x0 + 8, y, z0 - k / 3), 0.07, 0.1, "SteelDark", col=False)
        else:
            plate([(x0, y0, z0 + 0.12), (x0 + 8, y0, z0 + 0.12), (x0 + 8, y1, z1 + 0.12), (x0, y1, z1 + 0.12)], 0.12, "SteelDark")
            corrugated((x0, y0, z0), (0, 8, -1), (1, 0, 0), math.hypot(8, 1), 8, "Cladding", 0.42, 0.06)
    for j in range(5):
        beam((x0, 8 * j, RIDGE + 0.2 - j), (x0 + 8, 8 * j, RIDGE + 0.2 - j), 0.16, 0.22, "SteelTeal", col=False)

# ---------------------------------------------------------------- The hull
module("Hull")  # The east side (x > 0) and half of what lies between; placed twice.
SECTION = [(2.0, 0.7), (4.3, 1.1), (5.3, 2.6), (5.7, 4.6), (6.0, 5.9)]
CUT = {(1, 9), (2, 9), (2, 5), (2, 6), (2, 7), (3, 4)}  # (strake, bay): a door, windows and the way onto the deck.
for bay in range(12):
    y0, y1 = -15 + 2.5 * bay, -12.5 + 2.5 * bay
    for strake in range(4):
        if (strake, bay) in CUT:
            continue
        (xa, za), (xb, zb) = SECTION[strake], SECTION[strake + 1]
        slot = "HullRed" if strake < 2 else "HullWhite"
        plate([(xa, y0, za), (xa, y1, za), (xb, y1, zb), (xb, y0, zb)], 0.1, slot, bevel_in=0.012)
for i in range(13):  # Frames.
    y = -15 + 2.5 * i
    for strake in range(1, 4):
        (xa, za), (xb, zb) = SECTION[strake], SECTION[strake + 1]
        beam((xa - 0.2, y, za), (xb - 0.2, y, zb), 0.12, 0.3, "Orange" if i in (0, 12) else "SteelDark")
    if i % 2 == 0:
        beam((0, y, DECK_Z - 0.32), (5.5, y, DECK_Z - 0.32), 0.16, 0.24, "SteelDark")
box(0, 2.1, -15, 15, 0.66, 0.8, "HullRed")
box(0, 4.35, -15, 15, 1.2, 1.4, "SteelDark")  # Inner floor.
tiles(0, 5.65, -15, 15, DECK_Z - 0.2, DECK_Z, "SteelTeal", 2.5, 0.015)
for y0, y1 in ((-15, -5), (-2.5, 15)):  # Bulwark cap.
    beam((6.0, y0, 5.95), (6.0, y1, 5.95), 0.26, 0.09, "HullWhite")
ramp((2.0, 19, 0), (2.0, 15, 1.4), 4.0, "SteelDark", 0.2)
ramp((9.0, 9.0, 0), (4.4, 9.0, 1.4), 1.9, "Orange", 0.15)  # Gangway to the door, clear of the way out of the slip.
for bay in (0, 1, 2, 3, 8, 9, 10, 11):  # Keel blocks.
    y = -13.75 + 2.5 * bay
    box(0, 1.9, y - 0.5, y + 0.5, 0, 0.35, "Concrete")
    box(0, 1.7, y - 0.4, y + 0.4, 0.35, 0.68, "Wood")
for x, y in ((2.2, 2.6), (2.2, -2.6)):  # Props in the slip, thin enough to sweep past.
    tube((x, y, SLIP_Z), (x, y, 0.7), 0.18, "Orange", 12)
    box(x - 0.4, x + 0.4, y - 0.4, y + 0.4, SLIP_Z, SLIP_Z + 0.12, "SteelDark", col=False)
# Scaffold up to the deck.
ramp((7.5, -15.4, 0), (7.5, -5, DECK_Z), 2.0, "Wood", 0.12)
box(5.9, 8.5, -5, -2.5, DECK_Z - 0.12, DECK_Z, "Wood")
for x in (6.55, 8.45):
    for y in (-12, -9, -6, -2.6):
        top = DECK_Z if y > -5 else (y + 15.4) / 10.4 * DECK_Z
        tube((x, y, 0), (x, y, top + (1.1 if x > 8 else 0)), 0.045, "SteelDark", 8)
    beam((x, -12, 0.1), (x, -6, 4.1), 0.05, 0.05, "SteelDark")
beam((8.45, -15, 1.25), (8.45, -5, DECK_Z + 1.1), 0.06, 0.06, "SteelDark")
railing((8.45, -5, DECK_Z), (8.45, -2.5, DECK_Z), "SteelDark")
railing((6.6, -2.5, DECK_Z), (8.45, -2.5, DECK_Z), "SteelDark")
# Deckhouse, vents and hatches: cover on the deck.
box(0, 1.7, -3.2, 3.2, DECK_Z, DECK_Z + 2.5, "HullWhite", 0.05)
box(0, 1.9, -3.4, 3.4, DECK_Z + 2.5, DECK_Z + 2.65, "HullRed", 0.03)
for y in (-2, 0, 2):
    tube((1.68, y, DECK_Z + 1.6), (1.78, y, DECK_Z + 1.6), 0.24, "SteelDark", 16, col=False)
tube((0.0, 0, DECK_Z + 2.6), (0.0, 0, DECK_Z + 5.2), 0.8, "Orange", 20)
box(1.2, 3.4, 8.5, 11, DECK_Z, DECK_Z + 0.95, "HullWhite", 0.03)  # Cargo hatch.
box(1.05, 3.55, 8.35, 11.15, DECK_Z + 0.95, DECK_Z + 1.1, "Orange", 0.03)
for y in (8.9, 9.75, 10.6):
    box(1.12, 3.48, y - 0.06, y + 0.06, DECK_Z, DECK_Z + 1.0, "SteelDark", 0.01, col=False)
tube((3.9, -9.5, DECK_Z), (3.9, -9.5, DECK_Z + 1.5), 0.28, "HullWhite", 14)
tube((3.9, -9.5, DECK_Z + 1.5), (4.3, -9.5, DECK_Z + 1.75), 0.38, "HullRed", 14, inner=0.3)
text("K-17", 1.1, Matrix.Translation((5.545, -12, 3.65)) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(101.3), 4, "X"), "HullRed", 0.03)

# ---------------------------------------------------------------- One side's structures
module("Quay")
tiles(-HALF_X, -43, -13, 13, 0, QUAY_Z, "Concrete", 4.3, 0.04)
for y in (-11, 11):
    ramp((-36, y, 0), (-43, y, QUAY_Z), 4, "Concrete", 0.5, ribs=False)
    for s in (-1, 1):  # Kerbs.
        beam((-36, y + s * 1.9, 0.08), (-43, y + s * 1.9, QUAY_Z + 0.08), 0.2, 0.2, "Orange")
for i in range(6):  # Fenders and a recessed face.
    y = -7.5 + 3 * i
    tube((-42.85, y, 0.5), (-42.85, y, 2.5), 0.22, "SteelDark", 12, col=False)
box(-43.05, -42.95, -8.6, 8.6, 2.55, 2.85, "Orange", col=False)
text("SLIP 4", 1.1, facing((-42.93, 0.05, 1.4), 180), "Marking")
railing((-43.1, 4.2, QUAY_Z), (-43.1, 8.8, QUAY_Z), panel=True)
railing((-43.1, -8.8, QUAY_Z), (-43.1, -4.2, QUAY_Z), panel=True)
railing((-55.8, -12.9, QUAY_Z), (-48.8, -12.9, QUAY_Z))
railing((-45.2, -12.9, QUAY_Z), (-43.2, -12.9, QUAY_Z))
railing((-48.8, 12.9, QUAY_Z), (-43.2, 12.9, QUAY_Z))
for x, y in ((-44, 7.2), (-44, -7.2)):  # Bollards.
    tube((x, y, QUAY_Z), (x, y, QUAY_Z + 0.6), 0.2, "SteelDark", 14)
    tube((x, y, QUAY_Z + 0.6), (x, y, QUAY_Z + 0.75), 0.32, "SteelDark", 14)

module("Catwalk")
ramp((-50.5, 13, QUAY_Z), (-50.5, 20.5, CATWALK_Z), 3, "SteelDark", 0.2)
box(-55.8, -44, 20.5, 31, CATWALK_Z - 0.25, CATWALK_Z, "SteelDark")
box(-44, -10, 27.2, 30.6, CATWALK_Z - 0.25, CATWALK_Z, "SteelDark")
for y in (27.3, 30.5):
    girder((-44, y, CATWALK_Z - 0.5), (-10, y, CATWALK_Z - 0.5), 0.5, "SteelTeal")
girder((-55.6, 20.7, CATWALK_Z - 0.5), (-44.2, 20.7, CATWALK_Z - 0.5), 0.5, "SteelTeal")
girder((-44.2, 20.7, CATWALK_Z - 0.5), (-44.2, 30.6, CATWALK_Z - 0.5), 0.5, "SteelTeal")
for x, y in ((-55.4, 20.9), (-44.4, 20.9), (-44.4, 27.4)):
    column(x, y, 0, CATWALK_Z - 0.75, 0.4)
for x in (-36, -28, -20, -11):
    column(x, 27.4, 0, CATWALK_Z - 0.75, 0.35)
    beam((x, 27.4, 3.6), (x, 30.3, CATWALK_Z - 0.7), 0.12, 0.12, "SteelTeal")
ramp((3.6, 28.9, 0), (-10, 28.9, CATWALK_Z), 3, "SteelDark", 0.2)
railing((-48.9, 20.6, CATWALK_Z), (-44, 20.6, CATWALK_Z), panel=True)
railing((-44.05, 20.6, CATWALK_Z), (-44.05, 27.2, CATWALK_Z))
x = -44.0
for i, length in enumerate((6, 4, 6, 5, 4, 9)):  # Solid screens between open railing.
    railing((x, 27.25, CATWALK_Z), (x + length, 27.25, CATWALK_Z), panel=i % 2 == 0)
    x += length
railing((-10, 27.45, CATWALK_Z), (3.0, 27.45, 0.26))
# Crane operator's cab: the sniper's corner, open to the front.
for y in (26.9, 30.5):
    box(-54.9, -50.2, y - 0.06, y + 0.06, CATWALK_Z, CATWALK_Z + (2.7 if y > 28 else 1.0), "Orange")
for x, y in ((-54.9, 26.9), (-50.2, 26.9), (-50.2, 30.5)):
    beam((x, y, CATWALK_Z), (x, y, CATWALK_Z + 2.7), 0.16, 0.16, "Orange")
box(-55.2, -49.9, 26.6, 30.7, CATWALK_Z + 2.7, CATWALK_Z + 2.85, "Orange", 0.04)

module("Workshop")
X0, X1, Y0, Y1 = -38.0, -14.0, -31.4, -20.0
box(X0, X1, Y0, Y1, ROOF_Z - 0.3, ROOF_Z, "Concrete", 0.05)
box(X0 - 0.15, X1 + 0.15, Y1 - 0.05, Y1 + 0.2, ROOF_Z - 0.35, ROOF_Z + 0.12, "Orange", col=False)


def windowed(at, span, openings, along_x=True, height=ROOF_Z - 0.3):
    """A 0.35 m wall with openings: (start, end, sill, head)."""
    def piece(a, b, z0, z1):
        if b - a > 0.01 and z1 - z0 > 0.01:
            if along_x:
                box(a, b, at - 0.175, at + 0.175, z0, z1, "Plaster", 0.015)
            else:
                box(at - 0.175, at + 0.175, a, b, z0, z1, "Plaster", 0.015)
    pos = span[0]
    for a, b, sill, head in openings:
        piece(pos, a, 0, height)
        piece(a, b, 0, sill)
        piece(a, b, head, height)
        for s in (a, b):
            if along_x:
                box(s - 0.07, s + 0.07, at - 0.23, at + 0.23, sill, head, "SteelTeal", 0.01, col=False)
            else:
                box(at - 0.23, at + 0.23, s - 0.07, s + 0.07, sill, head, "SteelTeal", 0.01, col=False)
        pos = b
    piece(pos, span[1], 0, height)


windowed(Y1 - 0.175, (X0, X1), [(-36.5, -34, 1.0, 2.3), (-32.5, -30, 1.0, 2.3), (-27.4, -24.6, 0, 2.7), (-22, -19.5, 1.0, 2.3), (-18, -15.5, 1.0, 2.3)])
windowed(X0 + 0.175, (Y0, Y1), [(-28, -25.4, 0, 2.7)], along_x=False)
windowed(X1 - 0.175, (Y0, Y1), [(-28, -25.4, 0, 2.7)], along_x=False)
for x in (-32, -26, -20):  # Posts and roof beams inside.
    column(x, -25.8, 0, ROOF_Z - 0.6, 0.3)
    girder((x, Y0, ROOF_Z - 0.45), (x, Y1 - 0.3, ROOF_Z - 0.45), 0.3, "SteelTeal", col=False)
for x in (-34.5, -21.0):  # Workbenches.
    box(x, x + 3.4, -31.3, -30.3, 0.86, 0.95, "Wood")
    box(x + 0.1, x + 3.3, -31.2, -30.4, 0, 0.86, "SteelTeal")
    for k in range(4):
        box(x + 0.3 + k * 0.75, x + 0.75 + k * 0.75, -31.2, -30.8, 0.95, 1.15 + 0.12 * (k % 3), "Orange" if k % 2 else "SteelDark", col=False)
for x in (-29, -23, -17, -35):  # Strip lights.
    box(x - 0.9, x + 0.9, -23.6, -23.4, ROOF_Z - 0.42, ROOF_Z - 0.34, "LampCool", 0.01, col=False)
box(-30, -27.5, -28, -25.6, ROOF_Z, ROOF_Z + 1.3, "SteelDark", 0.05)  # Air handlers: cover on the roof.
box(-20.5, -18.2, -24.8, -23, ROOF_Z, ROOF_Z + 1.3, "SteelDark", 0.05)
for x in (-28.75, -19.35):
    tube((x, -26.8 if x < -25 else -23.9, ROOF_Z + 1.3), (x, -26.8 if x < -25 else -23.9, ROOF_Z + 1.5), 0.7, "SteelTeal", 18, inner=0.6, col=False)
ramp((-47, -13, QUAY_Z), (-47, -21, ROOF_Z), 3, "SteelDark", 0.2)  # Bridge from the quay.
box(-48.5, -38, -24, -21, ROOF_Z - 0.2, ROOF_Z, "SteelDark")
railing((-48.4, -24, ROOF_Z), (-48.4, -13.2, QUAY_Z + 0.02))
railing((-45.5, -20.95, ROOF_Z), (-38.2, -20.95, ROOF_Z))
railing((-48.4, -23.95, ROOF_Z), (-38.2, -23.95, ROOF_Z))
for x, y in ((-48.2, -23.7), (-48.2, -21.3), (-43, -23.7), (-43, -21.3)):
    column(x, y, 0, ROOF_Z - 0.2, 0.3)
text("WORKSHOP", 0.62, facing((-26, Y1 + 0.03, 3.3), -90), "HullRed")

# ---------------------------------------------------------------- Props
module("Container")
L, W, H = 6.1, 2.44, 2.6
box(-L / 2, L / 2, -W / 2, W / 2, 0, H, "SteelDark", show=False)
box(-L / 2 + 0.07, L / 2 - 0.07, -W / 2 + 0.07, W / 2 - 0.07, 0.05, H - 0.05, "SteelTeal", col=False)
for sx in (-1, 1):
    for sy in (-1, 1):
        cx, cy = sx * (L / 2 - 0.08), sy * (W / 2 - 0.08)
        box(cx - 0.08, cx + 0.08, cy - 0.08, cy + 0.08, 0, H, "SteelTeal", 0.015, col=False)
        for z in (0.09, H - 0.09):
            box(cx - 0.1, cx + 0.1, cy - 0.09, cy + 0.09, z - 0.09, z + 0.09, "SteelDark", 0.015, col=False)
for z in (0.08, H - 0.08):
    for s in (-1, 1):
        box(-L / 2, L / 2, s * (W / 2 - 0.05) - 0.05, s * (W / 2 - 0.05) + 0.05, z - 0.07, z + 0.07, "SteelTeal", 0.012, col=False)
        box(s * (L / 2 - 0.05) - 0.05, s * (L / 2 - 0.05) + 0.05, -W / 2, W / 2, z - 0.07, z + 0.07, "SteelTeal", 0.012, col=False)
corrugated((-L / 2 + 0.16, -W / 2 + 0.06, 0.15), (1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045)
corrugated((L / 2 - 0.16, W / 2 - 0.06, 0.15), (-1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045)
corrugated((-L / 2 + 0.06, W / 2 - 0.16, 0.15), (0, -1, 0), (0, 0, 1), W - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045)
for s in (-1, 1):  # Doors with locking bars.
    box(L / 2 - 0.08, L / 2 - 0.02, min(s * 0.02, s * 1.06), max(s * 0.02, s * 1.06), 0.16, H - 0.16, "SteelTeal", 0.015, col=False)
    for y in (0.3, 0.8):
        tube((L / 2, s * y, 0.15), (L / 2, s * y, H - 0.15), 0.022, "SteelDark", 8, col=False)
        box(L / 2 - 0.02, L / 2 + 0.03, s * y - 0.1, s * y + 0.1, 1.05, 1.1, "SteelDark", 0.005, col=False)

module("Crate")
box(-0.6, 0.6, -0.6, 0.6, 0, 1.2, "Wood", show=False)
box(-0.55, 0.55, -0.55, 0.55, 0.05, 1.15, "Wood", 0.01, col=False)
for a in (-1, 1):
    for b in (-1, 1):
        box(a * 0.6, a * 0.48, b * 0.6, b * 0.48, 0, 1.2, "Wood", 0.01, col=False)
        for z in (0.07, 1.13):
            box(-0.6, 0.6, b * 0.6, b * 0.54, z - 0.07, z + 0.07, "Wood", 0.01, col=False)
            box(b * 0.6, b * 0.54, -0.6, 0.6, z - 0.07, z + 0.07, "Wood", 0.01, col=False)
    beam((-0.5, a * 0.57, 0.12), (0.5, a * 0.57, 1.08), 0.04, 0.12, "Wood", col=False)
    beam((a * 0.57, -0.5, 0.12), (a * 0.57, 0.5, 1.08), 0.04, 0.12, "Wood", col=False)

module("PipeStack")  # Chest-high, with pipes you can see (and shoot) through.
for row, count in enumerate((5, 4, 3)):
    for i in range(count):
        y = (i - (count - 1) / 2) * 0.62
        tube((-2.6, y, 0.43 + row * 0.535), (2.6, y, 0.43 + row * 0.535), 0.305, "HullRed" if (row + i) % 3 else "SteelDark", 18, inner=0.265)
for x in (-1.7, 1.7):
    box(x - 0.1, x + 0.1, -1.7, 1.7, 0, 0.13, "Wood")
    for s in (-1, 1):
        beam((x, s * 1.62, 0), (x, s * 1.62, 0.9), 0.08, 0.08, "SteelDark")

module("Spool")
for z in (0.0, 1.1):
    tube((0, 0, z), (0, 0, z + 0.12), 0.95, "Wood", 28)
tube((0, 0, 0.12), (0, 0, 1.1), 0.62, "SteelDark", 24)
for i in range(7):
    tube((0, 0, 0.17 + i * 0.13), (0, 0, 0.27 + i * 0.13), 0.68, "Orange" if i < 3 else "SteelDark", 24, col=False)

module("Propeller")  # Landmark, propped on a cradle.
hub = Vector((0, 0, 1.75))
tube(hub + Vector((-0.55, 0, 0)), hub + Vector((0.45, 0, 0)), 0.42, "Bronze", 24)
tube(hub + Vector((0.45, 0, 0)), hub + Vector((0.85, 0, 0)), 0.26, "Bronze", 20)
for b in range(4):
    angle = math.radians(45 + 90 * b)
    rings = []
    for i in range(9):
        t = i / 8
        r = 0.35 + 1.75 * t
        chord = 0.95 * math.sin(math.pi * min(1, 0.16 + 0.8 * t)) + 0.08
        twist = math.radians(62 - 38 * t)
        rings.append([(r, chord * (k / 5 - 0.5), twist, 0.07 * (1 - t) + 0.018) for k in range(6)])
    verts = []
    for side in (1, -1):
        for ring in rings:
            for r, c, twist, thick in ring:
                edge = 1 - (2 * c / 1.03) ** 2
                a = angle + c * math.sin(twist) / r
                offset = c * math.cos(twist) + side * thick * max(edge, 0.12)
                verts.append(hub + Vector((offset, r * math.cos(a), r * math.sin(a))))
    n, faces = 9 * 6, []
    for i in range(8):
        for k in range(5):
            q = (i * 6 + k, i * 6 + k + 1, i * 6 + k + 7, i * 6 + k + 6)
            faces += [q, tuple(n + v for v in reversed(q))]
        for k, flip in ((0, 0), (5, 1)):
            q = (i * 6 + k, i * 6 + k + 6, n + i * 6 + k + 6, n + i * 6 + k)
            faces.append(tuple(reversed(q)) if flip else q)
    faces.append(tuple([48 + k for k in range(6)] + [n + 53 - k for k in range(6)]))
    emit(verts, faces, "Bronze")
    collide(verts, faces)
for s in (-0.42, 0.32):
    beam((s, -1.5, 0.12), (s, 1.5, 0.12), 0.24, 0.24, "Wood")
    for side in (-1, 1):
        beam((s, side * 1.2, 0.2), (s, side * 0.3, 1.42), 0.18, 0.18, "Wood")

module("Barrier")  # Chest-high concrete cover.
plate([(-1.6, -0.35, 0), (1.6, -0.35, 0), (1.6, -0.16, 1.15), (-1.6, -0.16, 1.15)], 0.16, "Concrete", col=False)
plate([(1.6, 0.35, 0), (-1.6, 0.35, 0), (-1.6, 0.16, 1.15), (1.6, 0.16, 1.15)], 0.16, "Concrete", col=False)
box(-1.6, 1.6, -0.17, 0.17, 0.01, 1.16, "Concrete", 0.02)
box(-1.62, 1.62, -0.36, 0.36, 0, 0.12, "Concrete", 0.02)
for x in (-1.2, -0.4, 0.4, 1.2):
    box(x - 0.2, x + 0.2, -0.19, 0.19, 0.93, 1.165, "Orange", 0.01, col=False)

module("Lamp")  # High-bay lamp on a drop rod; its origin is the light.
tube((0, 0, 0.35), (0, 0, 2.6), 0.03, "SteelDark", 8, col=False)
tube((0, 0, 0.1), (0, 0, 0.4), 0.2, "SteelDark", 16, col=False)
tube((0, 0, 0.0), (0, 0, 0.12), 0.5, "SteelTeal", 20, inner=0.42, col=False)
tube((0, 0, 0.06), (0, 0, 0.1), 0.42, "LampWarm", 20, col=False)

module("Crane")  # Bridge crane across the hall, on the wall rails.
for x in (-0.9, 0.9):
    girder((x, -HALF_Y + 1.1, 11.5), (x, HALF_Y - 1.1, 11.5), 1.1, "Orange")
for s in (-1, 1):
    box(-1.8, 1.8, s * (HALF_Y - 1.1) - 0.3, s * (HALF_Y - 1.1) + 0.3, 10.95, 11.4, "SteelDark", 0.04)
box(-1.3, 1.3, -10.2, -7.6, 12.0, 12.9, "SteelTeal", 0.06)
for x in (-0.2, 0.2):
    tube((x, -8.9, 9.6), (x, -8.9, 12.0), 0.025, "SteelDark", 6, col=False)
box(-0.35, 0.35, -9.15, -8.65, 8.9, 9.6, "Orange", 0.06)
for i in range(7):
    a0, a1 = math.radians(80 - 40 * i), math.radians(40 - 40 * i)
    tube((0.26 * math.cos(a0), -8.9, 8.55 + 0.26 * math.sin(a0)), (0.26 * math.cos(a1), -8.9, 8.55 + 0.26 * math.sin(a1)), 0.07, "SteelDark", 8, col=False)

# ---------------------------------------------------------------- Layout
places = []


def place(name, x=0.0, y=0.0, z=0.0, yaw=0.0, paint=None):
    places.append({"module": name, "at": [x, y, z], "yaw": yaw, "paint": paint})


def both(name, x=0.0, y=0.0, z=0.0, yaw=0.0, paint=None):
    """Placed for the west side, and turned 180 degrees about the centre for the east."""
    place(name, x, y, z, yaw, paint)
    place(name, -x, -y, z, yaw + 180, paint)


for name in ("Floor", "WallLong", "WallEnd", "Roof", "Hull", "Quay", "Catwalk", "Workshop"):
    both(name)
for i in range(1, 14):
    place("Truss", -56 + 8 * i)
place("Crane", -21)
both("Container", -44.4, 0, QUAY_Z, 90, "Orange")  # The spawn screen.
both("Container", -25, 11.2, 0, 14, "HullRed")
both("Container", -25.4, 11.0, 2.6, 8, "SteelTeal")
both("Container", -17.5, -11.5, 0, 90, "HullWhite")
both("Container", -34, 22, 0, 2, "SteelTeal")
both("Crate", -29.3, -9.0, 0, 8)
both("Crate", -29.5, -10.35, 0, -4)
both("Crate", -29.4, -9.6, 1.2, 20)
both("Crate", -51.5, 7.5, QUAY_Z, 12)
both("Crate", -21.5, -28.5, 0, 6)
both("Crate", -13.0, 13.6, 0, 30)
both("PipeStack", -15, 20.5, 0, 0)
both("PipeStack", -31.5, -15.6, 0, 90)
both("Spool", -20.5, 16.5, 0, 0)
both("Spool", -9.8, -17.0, 0, 0)
both("Barrier", -36.0, 0.0 + 7.2, 0, 90)
both("Barrier", -38.5, -4.0, 0, 84)
both("Barrier", -12.5, 7.6, 0, 90)
both("Barrier", -13.0, SLIP_Y - 7.6, SLIP_Z, 90)
both("Propeller", -11.5, 23.5, 0, -65)
lights = []
for x in (-44, -28, -12, 4, 20, 36):  # Paired by symmetry: (x, y) with (-x, -y).
    both("Lamp", x, 20 if x % 16 == 4 else 12, 11.2)
    for s in (1, -1):
        lights.append({"kind": "spot", "at": [s * x, s * (20 if x % 16 == 4 else 12), 11.1]})
for s in (1, -1):
    for x in (-35, -29, -23, -17):
        lights.append({"kind": "strip", "at": [s * x, s * -23.5, ROOF_Z - 0.48]})
    for y in (-9, 4):
        lights.append({"kind": "work", "at": [0, s * y, DECK_Z - 0.7]})
starts = [{"slot": 0, "at": [-51, 0, QUAY_Z], "yaw": 0}, {"slot": 1, "at": [51, 0, QUAY_Z], "yaw": 180}]


# ---------------------------------------------------------------- Textures
def noise(rng, size, slope, low=1):
    """Tileable noise, 0..1: random phases shaped by 1 / f^slope, without the lowest frequencies."""
    fx = np.fft.fftfreq(size)[:, None] * size
    fy = np.fft.rfftfreq(size)[None, :] * size
    f = np.hypot(fx, fy)
    amp = np.where(f >= low, np.maximum(f, 1) ** -slope, 0)
    field = np.fft.irfft2(amp * np.exp(2j * np.pi * rng.random(f.shape)), s=(size, size))
    field = (field - field.mean()) / field.std()
    return np.clip(field * 0.18 + 0.5, 0, 1)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def save(name, rgb):
    size = rgb.shape[0]
    image = bpy.data.images.get(name) or bpy.data.images.new(name, size, size)
    image.colorspace_settings.name = "Non-Color"
    pixels = np.ones((size, size, 4), dtype=np.float32)
    pixels[..., :3] = np.clip(rgb, 0, 1)
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = os.path.join(OUT, f"{name}.png")
    image.file_format = "PNG"
    image.save()
    return image


def normal_map(height, strength):
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    n = np.stack([-dx, -dy, np.ones_like(height)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5


def make_textures(size=1024):
    """Mask: R tone, G wear (bare metal or cracks), B roughness. Normal: OpenGL (+Y up)."""
    rng = np.random.default_rng(17)
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.1, 8), noise(rng, size, 0.3, 40)
    ridge = 1 - np.abs(2 * noise(rng, size, 1.9, 3) - 1)
    crack = step(0.988, 0.999, ridge) * step(0.5, 0.62, noise(rng, size, 1.8, 2))
    pits = step(0.74, 0.86, noise(rng, size, 0.7, 30))
    tone = 0.30 + 0.5 * broad + 0.18 * fine + 0.12 * grain - 0.35 * crack - 0.15 * pits
    images = {"Concrete": (save("T_Drydock_Concrete_Mask", np.stack([tone, crack, 0.35 + 0.4 * fine + 0.25 * grain], -1)),
                           save("T_Drydock_Concrete_Normal", normal_map(0.5 * fine + 0.25 * grain - 0.9 * crack - 0.5 * pits, 2.2)))}
    broad, fine, grain = noise(rng, size, 1.8, 2), noise(rng, size, 1.2, 6), noise(rng, size, 0.4, 50)
    chips = step(0.79, 0.82, 0.55 * noise(rng, size, 1.35, 5) + 0.45 * noise(rng, size, 0.9, 14) + 0.10)
    streak = np.repeat(noise(rng, size, 1.2, 4)[:1], size, 0)
    tone = 0.35 + 0.35 * broad + 0.15 * fine + 0.2 * streak + 0.05 * grain
    images["Steel"] = (save("T_Drydock_Steel_Mask", np.stack([tone, chips, 0.3 + 0.35 * fine + 0.3 * broad], -1)),
                       save("T_Drydock_Steel_Normal", normal_map(0.25 * fine + 0.05 * grain - 0.35 * chips, 2.0)))
    return images


# ---------------------------------------------------------------- Blender scene
def make_material(slot, images):
    color, metallic, roughness, texture, glow = SURFACES[slot]
    old = bpy.data.materials.get(slot)
    if old:
        bpy.data.materials.remove(old)
    material = bpy.data.materials.new(slot)
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    if glow:
        shader.inputs["Emission Color"].default_value = (*color, 1)
        shader.inputs["Emission Strength"].default_value = glow
    if texture:
        uv = nodes.new("ShaderNodeUVMap")
        scale = nodes.new("ShaderNodeVectorMath")
        scale.operation = "SCALE"
        scale.inputs["Scale"].default_value = 0.25
        mask, normal = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeTexImage")
        mask.image, normal.image = images[texture]
        split = nodes.new("ShaderNodeSeparateColor")
        tone = nodes.new("ShaderNodeMix")
        tone.data_type, tone.blend_type = "RGBA", "MULTIPLY"
        tone.inputs["Factor"].default_value = 1
        tone.inputs["A"].default_value = (*[c * 1.6 for c in color], 1)
        wear = nodes.new("ShaderNodeMix")
        wear.data_type = "RGBA"
        wear.inputs["B"].default_value = (0.10, 0.045, 0.02, 1)
        bump = nodes.new("ShaderNodeNormalMap")
        links.new(uv.outputs[0], scale.inputs[0])
        for image in (mask, normal):
            links.new(scale.outputs[0], image.inputs[0])
        links.new(mask.outputs[0], split.inputs[0])
        colors = [s for s in tone.inputs if s.type == "RGBA"]
        links.new(split.outputs[0], colors[1])
        colors[0].default_value = (*[c * 1.6 for c in color], 1)
        mix = [s for s in wear.inputs if s.type == "RGBA"]
        links.new(next(s for s in tone.outputs if s.type == "RGBA"), mix[0])
        mix[1].default_value = (0.10, 0.045, 0.02, 1)
        links.new(split.outputs[1], wear.inputs[0])
        links.new(next(s for s in wear.outputs if s.type == "RGBA"), shader.inputs["Base Color"])
        links.new(normal.outputs[0], bump.inputs["Color"])
        links.new(bump.outputs[0], shader.inputs["Normal"])
    return material


def make_mesh(name, verts, faces, slots=None, materials=()):
    old = bpy.data.meshes.get(name)
    if old:
        bpy.data.meshes.remove(old)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    used = sorted(set(slots)) if slots else []
    for index in used:
        mesh.materials.append(materials[SLOTS[index]])
    if slots:
        mesh.polygons.foreach_set("material_index", [used.index(s) for s in slots])
    # UVs in metres, projected along each face's main axis, so every surface shares one texture scale.
    layer = mesh.uv_layers.new(name="UVMap")
    coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get("co", coords)
    coords = coords.reshape(-1, 3)
    loop_vert = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("vertex_index", loop_vert)
    normals = np.empty(len(mesh.polygons) * 3, dtype=np.float32)
    mesh.polygons.foreach_get("normal", normals)
    totals = np.empty(len(mesh.polygons), dtype=np.int32)
    mesh.polygons.foreach_get("loop_total", totals)
    axis = np.repeat(np.abs(normals.reshape(-1, 3)).argmax(1), totals)
    p = coords[loop_vert]
    u = np.where(axis == 0, p[:, 1], p[:, 0])
    v = np.where(axis == 2, p[:, 1], p[:, 2])
    layer.data.foreach_set("uv", np.stack([u, v], 1).astype(np.float32).ravel())
    mesh.update()
    return mesh


previous = bpy.data.scenes.get("Drydock")
scene = bpy.data.scenes.new("DrydockNew")
if previous:
    for obj in list(previous.objects):
        bpy.data.objects.remove(obj)
    bpy.data.scenes.remove(previous)
scene.name = "Drydock"
if bpy.context.window:
    bpy.context.window.scene = scene
images = make_textures()
materials = {slot: make_material(slot, images) for slot in SLOTS}
meshes = {}
for name, m in modules.items():
    meshes[name] = make_mesh(f"SM_Drydock_{name}", m.verts, m.faces, m.slots, materials)
collision = {name: make_mesh(f"SM_Drydock_{name}_Collision", m.cverts, m.cfaces) for name, m in modules.items() if m.cfaces}

for i, p in enumerate(places):
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
    if p["paint"]:  # This one's own colour in place of the teal.
        for index, slot in enumerate(obj.material_slots):
            if slot.material and slot.material.name == "SteelTeal":
                slot.link = "OBJECT"
                slot.material = materials[p["paint"]]


def add_light(name, kind, at, energy, color, **settings):
    data = bpy.data.lights.new(name, kind)
    data.energy, data.color = energy, color
    for key, value in settings.items():
        setattr(data, key, value)
    obj = bpy.data.objects.new(name, data)
    obj.location = at
    scene.collection.objects.link(obj)
    return obj


for l in lights:
    if l["kind"] == "spot":
        add_light("lamp", "SPOT", l["at"], 2600, (1, 0.72, 0.45), spot_size=math.radians(110), spot_blend=0.8, shadow_soft_size=0.4)
    elif l["kind"] == "strip":
        add_light("strip", "AREA", l["at"], 90, (0.7, 0.88, 1), shape="RECTANGLE", size=1.8, size_y=0.3)
    else:
        add_light("work", "POINT", l["at"], 160, (1, 0.6, 0.3), shadow_soft_size=0.15)
sun = add_light("sun", "SUN", (0, 0, 30), 7, (1, 0.86, 0.68), angle=0.01)
sun.rotation_euler = Vector((0.42, -0.50, -0.85)).to_track_quat("-Z", "Y").to_euler()
world = bpy.data.worlds.get("Drydock") or bpy.data.worlds.new("Drydock")
world.use_nodes = True
background = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
background.inputs[0].default_value = (0.42, 0.60, 0.85, 1)
background.inputs[1].default_value = 1.6
scene.world = world
CAMERAS = {
    "Overview": ((-40, 26, 8.2), (6, -6, 1.5), 78),
    "Spawn": ((-42.8, 7.8, 4.65), (0, -2, 3), 80),
    "Slip": ((-27, -1.6, -0.85), (20, 1, -0.6), 72),
    "Deck": ((4.6, -13, 6.45), (-44, 14, 3), 80),
    "Workshop": ((-37, -26, 1.65), (-16, -22, 1.7), 80),
    "InHull": ((0.8, -14.2, 3.05), (0.6, 14, 2.6), 78),
    "Plan": ((0, 0, 13.3), (0, 0.001, 0), 150),
    "Catwalk": ((-45, 29, 7.65), (30, 0, 1.5), 75),
}
for name, (eye, target, fov) in CAMERAS.items():
    data = bpy.data.cameras.new(name)
    data.angle = math.radians(fov)
    data.clip_start = 0.05
    obj = bpy.data.objects.new(f"Cam{name}", data)
    obj.location = eye
    obj.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(obj)
scene.camera = scene.objects["CamOverview"]
scene.render.engine = "CYCLES"
scene.cycles.samples = 48
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y = 1280, 720
scene.view_settings.exposure = 0.4

triangles = {n: sum(len(f) - 2 for f in m.faces) for n, m in modules.items()}
total = sum(triangles[p["module"]] for p in places)
print("DRYDOCK: %d modules, %d placed, %d triangles in the map" % (len(modules), len(places), total))
print("DRYDOCK:", ", ".join(f"{n} {t}" for n, t in triangles.items()))


def export(path, items):
    """Each mesh once, at the origin."""
    temp = bpy.data.scenes.new("DrydockExport")
    for mesh in items:
        temp.collection.objects.link(bpy.data.objects.new(mesh.name, mesh))
    window = bpy.context.window
    if window:
        window.scene = temp
    with bpy.context.temp_override(scene=temp, view_layer=temp.view_layers[0]):
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_active_scene=True, export_materials="EXPORT",
                                  export_image_format="NONE", export_animations=False, export_cameras=False, export_lights=False)
    if window:
        window.scene = scene
    for obj in list(temp.objects):
        bpy.data.objects.remove(obj)
    bpy.data.scenes.remove(temp)


if "--no-export" not in ARGS and not globals().get("NO_EXPORT"):
    export(os.path.join(OUT, "Drydock.glb"), meshes.values())
    export(os.path.join(OUT, "Drydock_Collision.glb"), collision.values())
    with open(os.path.join(OUT, "Drydock.json"), "w", newline="\n") as f:
        json.dump({"surfaces": SURFACES, "places": places, "lights": lights, "starts": starts,
                   "collision": sorted(collision), "size": {n: [[min(v[i] for v in m.verts) for i in range(3)], [max(v[i] for v in m.verts) for i in range(3)]] for n, m in modules.items()}}, f, indent=1)
    print("DRYDOCK: written to", OUT)
bpy.context.preferences.filepaths.save_version = 0
if bpy.app.background:
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Drydock.blend"), compress=True)
