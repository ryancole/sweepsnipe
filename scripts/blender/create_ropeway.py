"""Model the Ropeway map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_ropeway.py

Writes to etc/art/ropeway: Ropeway.glb (one mesh per module), Ropeway_Collision.glb (plain versions for collision),
Ropeway.json (surface colours, placements, starts and the cable cars' path) and Ropeway.blend (to look at; edits there are
lost on the next run). Then run scripts/editor/create_ropeway_map.py in the Unreal editor.

An original map: the top of a derelict cableway, on two sandstone mesas above a sea of cloud, about 116 m x 60 m, that
matches itself turned 180 degrees. Falling off is death. Metres, +Z up. For the west side (x < 0; the east is the same, turned):

- Winding house: masonry, with windows over the chasm and a roof to stand on. The spawn is behind it, to the north.
- Shoulder: 3 m up in the north-east corner, with a waiting shelter. The high end of the north footbridge.
- Ledge: 5 m down along the chasm, by a broad ramp or a stair. A causeway leads from it to the Stack.
- South corner: level with the house. The low end of the south footbridge.
- Middle: the Stack, a rock standing in the chasm, low and seen from everywhere. On both sides of it the cable cars
  still run along the chasm, across every line of sight from one mesa to the other.
"""

import json
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "ropeway")
os.makedirs(OUT, exist_ok=True)

MESA_X, HALF_X, HALF_Y = -37.0, 21.0, 30.0
SHOULDER_Z, LEDGE_Z, STACK_Z = 3.0, -5.0, -4.5
ROPE_X, TOWER_Y, TERMINAL_Y = 12.0, 26.5, 72.0
BRIDGE_X, BRIDGE_Y = 18.6, 22.0

# Slot: colour, metallic, roughness, texture set.
SURFACES = {
    "Ground": ((0.36, 0.22, 0.12), 0.0, 0.9, "Ground"),
    "Cloud": ((0.85, 0.87, 0.90), 0.0, 1.0, "Cloud"),
    "Masonry": ((0.52, 0.47, 0.39), 0.0, 0.85, "Stone"),
    "MasonryDark": ((0.20, 0.18, 0.16), 0.0, 0.85, "Stone"),
    "Timber": ((0.17, 0.10, 0.055), 0.0, 0.8, "Stone"),
    "Copper": ((0.13, 0.30, 0.25), 0.3, 0.6, "Steel"),
    "SteelRed": ((0.42, 0.06, 0.035), 0.2, 0.5, "Steel"),
    "SteelDark": ((0.06, 0.065, 0.07), 0.6, 0.5, "Steel"),
    "CarBlue": ((0.05, 0.16, 0.34), 0.2, 0.4, "Steel"),
    "CarCream": ((0.62, 0.55, 0.40), 0.1, 0.45, "Steel"),
    "FlagRed": ((0.60, 0.05, 0.03), 0.0, 0.8, None),
    "FlagBlue": ((0.03, 0.17, 0.60), 0.0, 0.8, None),
}
SLOTS = list(SURFACES)


# ---------------------------------------------------------------- Modules
modules = {}
current = None


class Module:
    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.slots, self.smooth = [], [], [], []
        self.cverts, self.cfaces = [], []


def module(name):
    global current
    current = modules[name] = Module(name)


def emit(verts, faces, slot, soft=False):
    base = len(current.verts)
    current.verts += [tuple(v) for v in verts]
    current.faces += [tuple(base + i for i in f) for f in faces]
    current.slots += [SLOTS.index(slot)] * len(faces)
    current.smooth += [soft] * len(faces)


def collide(verts, faces):
    base = len(current.cverts)
    current.cverts += [tuple(v) for v in verts]
    current.cfaces += [tuple(base + i for i in f) for f in faces]


HEX = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]


def solid(matrix, size, slot, col=True, show=True):
    sx, sy, sz = (s / 2 for s in size)
    verts = [matrix @ Vector(v) for v in ((-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
                                          (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz))]
    if show:
        emit(verts, HEX, slot)
    if col:
        collide(verts, HEX)


def box(x0, x1, y0, y1, z0, z1, slot, col=True, show=True):
    solid(Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)), (x1 - x0, y1 - y0, z1 - z0), slot, col, show)


def beam(a, b, width, depth, slot, col=True):
    """A box running from a to b. depth is its size across the upward direction."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.99 else Vector((0, 1, 0))
    y = up.cross(x).normalized()
    matrix = Matrix((x, y, x.cross(y))).transposed().to_4x4()
    matrix.translation = (a + b) / 2
    solid(matrix, ((b - a).length, width, depth), slot, col)


def ramp(low, high, width, slot, thickness=0.3):
    """A walkable slab whose top runs from low to high."""
    low, high = Vector(low), Vector(high)
    x = (high - low).normalized()
    normal = x.cross(Vector((0, 0, 1)).cross(x).normalized())
    beam(low - normal * thickness / 2, high - normal * thickness / 2, width, thickness, slot)


def tube(a, b, ra, rb, slot, sides=12, col=True, soft=True):
    """A cylinder or cone from a to b."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    u = x.orthogonal().normalized()
    v = x.cross(u)
    ring = [u * math.cos(2 * math.pi * i / sides) + v * math.sin(2 * math.pi * i / sides) for i in range(sides)]
    verts = [a + r * ra for r in ring] + [b + r * rb for r in ring]
    walls = [(i, (i + 1) % sides, sides + (i + 1) % sides, sides + i) for i in range(sides)]
    ends = [tuple(reversed(range(sides))), tuple(range(sides, 2 * sides))]
    emit(verts, walls, slot, soft)
    emit(verts, ends, slot)
    if col:
        collide(verts, walls + ends)


def railing(a, b, slot="SteelRed"):
    a, b = Vector(a), Vector(b)
    count = max(1, round((b - a).length / 2.0))
    up = Vector((0, 0, 1))
    for i in range(count + 1):
        p = a + (b - a) * i / count
        beam(p, p + up * 1.05, 0.06, 0.06, slot)
    for h in (0.55, 1.05):
        beam(a + up * h, b + up * h, 0.06, 0.06, slot)


def hexa(bottom, top, slot, col=True):
    """Any six-sided block: four corners below and the four above them, anticlockwise from above."""
    verts = [Vector(v) for v in (*bottom, *top)]
    emit(verts, HEX, slot)
    if col:
        collide(verts, HEX)


def wedge(x0, x1, y0, y1, z0, z1, floor, slot):
    """A solid ramp along Y: its top goes from z0 at y0 to z1 at y1."""
    ya, yb, za, zb = (y0, y1, z0, z1) if y0 < y1 else (y1, y0, z1, z0)
    hexa([(x0, ya, floor), (x1, ya, floor), (x1, yb, floor), (x0, yb, floor)], [(x0, ya, za), (x1, ya, za), (x1, yb, zb), (x0, yb, zb)], slot)


# ---------------------------------------------------------------- Rock
def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def rough(x, y, size, seed=0.0):
    return mnoise.noise(Vector((x / size + seed, y / size - seed, seed * 0.37)))


def mesa_radius(a):
    c, s = abs(math.cos(a)) / HALF_X, abs(math.sin(a)) / HALF_Y
    r = (c ** 4 + s ** 4) ** -0.25
    calm = smooth(0.35, 0.8, math.cos(a))  # The side the bridges and causeway meet.
    return r + (1 - 0.8 * calm) * 1.3 * mnoise.noise(Vector((math.cos(a) * 3.1, math.sin(a) * 3.1, 7.0)))


def mesa_top(x, y):
    """The west mesa's ground."""
    bumps = 0.10 * rough(x, y, 5.0) + 0.05 * rough(x, y, 1.3)
    if y > 12.0:
        return SHOULDER_Z * min(max((x + 43.0) / 7.0, 0.0), 1.0) + bumps
    if x > -26.2 and -15.5 < y < 10.0:
        return LEDGE_Z * min(1.0, (10.0 - y) / 10.0) + bumps * 0.6
    return bumps


def rock(name, seed, radius, top, sectors, rings, depth, flare=0.10, centre=(0.0, 0.0), col=True):
    """A pillar of banded sandstone. radius(angle) is its outline at the top, top(x, y) its ground."""
    module(name)
    verts, faces = [(centre[0], centre[1], top(*centre))], []
    angles = [2 * math.pi * j / sectors for j in range(sectors)]
    outline = [radius(a) for a in angles]
    for i in range(1, rings + 1):
        for a, r in zip(angles, outline):
            x, y = centre[0] + r * i / rings * math.cos(a), centre[1] + r * i / rings * math.sin(a)
            verts.append((x, y, top(x, y)))
    edge = [verts[1 + (rings - 1) * sectors + j][2] for j in range(sectors)]
    drops = [0.35]
    while drops[-1] < depth:
        drops.append(drops[-1] + 0.55 + 0.05 * drops[-1])
    for d in drops:
        for a, r, z in zip(angles, outline, edge):
            low = z - d
            band = mnoise.noise(Vector((low * 0.55, seed, 0.0))) * 0.55 + mnoise.noise(Vector((low * 0.17, seed + 9, 0.0))) * 1.0
            cut = mnoise.noise(Vector((math.cos(a) * r * 0.22, math.sin(a) * r * 0.22, low * 0.03 + seed)))
            crag = mnoise.noise(Vector((math.cos(a) * r * 0.7, math.sin(a) * r * 0.7, low * 0.35 + seed)))
            out = r + 0.12 + min(1.0, d / 4.0) * (0.7 * band + 1.5 * cut + 0.4 * crag) + flare * d
            verts.append((centre[0] + out * math.cos(a), centre[1] + out * math.sin(a), low))
    total = rings + len(drops)
    for j in range(sectors):
        k = (j + 1) % sectors
        faces.append((0, 1 + j, 1 + k))
        for i in range(total - 1):
            a, b, c, d = 1 + i * sectors + j, 1 + (i + 1) * sectors + j, 1 + (i + 1) * sectors + k, 1 + i * sectors + k
            faces += [(a, b, c), (a, c, d)] if (i + j) % 2 else [(a, b, d), (b, c, d)]
    emit(verts, faces, "Ground", True)
    if col:
        collide(verts, faces)


rock("Mesa", 3.0, mesa_radius, mesa_top, 330, 74, 60.0, centre=(MESA_X, 0.0))
rock("Stack", 11.0, lambda a: 8.6 + 0.8 * (mnoise.noise(Vector((math.cos(a) * 1.7, math.sin(a) * 1.7, 2.0))) + mnoise.noise(Vector((-math.cos(a) * 1.7, -math.sin(a) * 1.7, 2.0)))) / 2,
     lambda x, y: STACK_Z + 0.05 * (rough(x, y, 3.0) + rough(-x, -y, 3.0)), 110, 22, 55.0, 0.06)
for name, seed, size, flare in (("SpireA", 21.0, 9.0, 0.10), ("SpireB", 34.0, 16.0, 0.16), ("SpireC", 47.0, 26.0, 0.22)):
    rock(name, seed, lambda a, size=size, seed=seed: size * (1 + 0.28 * mnoise.noise(Vector((math.cos(a) * 1.3, math.sin(a) * 1.3, seed)))),
         lambda x, y, size=size, seed=seed: 0.22 * size * rough(x, y, size * 0.6, seed), 90, 14, 130.0, flare, col=False)
rock("TerminalRock", 58.0, lambda a: 25.0 + 2.5 * mnoise.noise(Vector((math.cos(a) * 1.6, math.sin(a) * 1.6, 5.0))), lambda x, y: 0.3 * rough(x, y, 4.0), 140, 20, 80.0, 0.12, col=False)

module("CloudSea")
steps = np.sinh(np.linspace(-6.0, 6.0, 171)) / math.sinh(6.0) * 12000.0
verts = [(x, y, 5.0 * rough(x, y, 60.0, 2.0) + 2.2 * rough(x, y, 21.0, 4.0) + 0.9 * rough(x, y, 8.0, 6.0)) for x in steps.tolist() for y in steps.tolist()]
n = len(steps)
emit(verts, [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)], "Cloud", True)
near = np.arange(-150.0, 150.1, 2.5).tolist()  # What the bodies of the fallen lie on: a little under the top, so they sink in.
n = len(near)
collide([(x, y, 5.0 * rough(x, y, 60.0, 2.0) + 2.2 * rough(x, y, 21.0, 4.0) + 0.9 * rough(x, y, 8.0, 6.0) - 0.35) for x in near for y in near],
        [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)])

for name, seed, size in (("BoulderA", 1, (1.5, 1.2, 1.15)), ("BoulderB", 2, (2.3, 1.7, 1.7)), ("BoulderC", 3, (0.9, 1.0, 0.75))):
    module(name)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1)
    ico = bpy.context.object
    verts = []
    for v in ico.data.vertices:
        p = v.co.copy()
        cell = mnoise.voronoi(p * 1.1 + Vector((seed * 7, 3, 0)))[0]
        k = 0.78 + 0.32 * (cell[1] - cell[0]) + 0.12 * mnoise.noise(p * 2.3 + Vector((3, seed * 5, 0)))
        verts.append((p.x * size[0] * k, p.y * size[1] * k, p.z * size[2] * k + size[2] * 0.35))
    faces = [tuple(f.vertices) for f in ico.data.polygons]
    bpy.data.objects.remove(ico)
    emit(verts, faces, "Ground", True)
    collide(verts, faces)

# ---------------------------------------------------------------- Walls holding up the terraces (in place, west)
module("Walls")
box(-26.9, -25.5, -16.2, 1.0, LEDGE_Z - 1, 0.12, "Masonry")  # Behind the ledge.
hexa([(-26.9, 1.0, LEDGE_Z - 1), (-25.5, 1.0, LEDGE_Z - 1), (-25.5, 10.6, -1.0), (-26.9, 10.6, -1.0)],
     [(-26.9, 1.0, 0.12), (-25.5, 1.0, 0.12), (-25.5, 10.6, 0.12), (-26.9, 10.6, 0.12)], "Masonry")
box(-25.5, -16.6, -16.2, -14.8, LEDGE_Z - 1, 0.12, "Masonry")  # Its south end.
for y0, y1 in ((-9.5, -4.0), (-1.0, 5.0)):  # Parapets: cover on the terrace over it.
    box(-26.9, -26.3, y0, y1, 0.12, 1.1, "Masonry")
    box(-27.0, -26.2, y0 - 0.1, y1 + 0.1, 1.1, 1.22, "MasonryDark")
hexa([(-43.0, 11.3, -1), (-36.0, 11.3, -1), (-36.0, 12.7, -1), (-43.0, 12.7, -1)],  # Under the shoulder.
     [(-43.0, 11.3, 0.1), (-36.0, 11.3, SHOULDER_Z + 0.12), (-36.0, 12.7, SHOULDER_Z + 0.12), (-43.0, 12.7, 0.1)], "Masonry")
box(-36.0, -16.7, 11.3, 12.7, -1, SHOULDER_Z + 0.12, "Masonry")
for x0, x1 in ((-33.5, -28.0), (-21.5, -17.0)):
    box(x0, x1, 11.4, 12.0, SHOULDER_Z + 0.12, SHOULDER_Z + 1.1, "Masonry")
    box(x0 - 0.1, x1 + 0.1, 11.3, 12.1, SHOULDER_Z + 1.1, SHOULDER_Z + 1.22, "MasonryDark")
wedge(-25.5, -23.3, -3.6, -13.0, LEDGE_Z, 0.12, LEDGE_Z - 1, "Masonry")  # The stair up from the ledge.
box(-25.5, -23.3, -14.8, -13.0, LEDGE_Z - 1, 0.12, "Masonry")
railing((-23.4, -5.0, LEDGE_Z + 0.75), (-23.4, -13.0, 0.12))
railing((-23.4, -13.0, 0.12), (-23.4, -14.8, 0.12))

# ---------------------------------------------------------------- Winding house (origin at its middle, front +X)
module("House")
W, D, H, TH = 6.0, 7.0, 3.5, 0.45
box(-W - 0.5, W + 0.5, -D - 0.5, D + 0.5, -1.0, 0.15, "MasonryDark")
box(-W, -W + TH, -D, D, 0.15, H, "Masonry")
box(W - TH, W, -D, D, 0.15, 1.15, "Masonry")
box(W - TH, W, -D, D, 2.25, H, "Masonry")
for y0, y1 in ((-D, -5.6), (-3.2, -1.2), (1.2, 3.2), (5.6, D)):
    box(W - TH, W, y0, y1, 1.15, 2.25, "Masonry")
for y in (-4.4, 0.0, 4.4):
    box(W - 0.02, W + 0.14, y - 1.35, y + 1.35, 1.03, 1.15, "MasonryDark")
for s in (1, -1):
    y = sorted((s * D, s * (D - TH)))
    box(-W, 0.6, *y, 0.15, H, "Masonry")
    box(2.6, W, *y, 0.15, H, "Masonry")
    box(0.6, 2.6, *y, 2.5, H, "Masonry")
    box(0.4, 2.8, *sorted((s * D, s * (D + 0.14))), 2.5, 2.75, "SteelRed")
ROOF = H + 0.35
box(-W - 0.3, W + 0.4, -D - 0.3, D + 0.3, H, ROOF, "MasonryDark")
for y0, y1 in ((-D - 0.3, -1.6), (1.6, D + 0.3)):  # Crenel in the middle.
    box(W, W + 0.4, y0, y1, ROOF, ROOF + 1.0, "Masonry")
for s in (1, -1):
    box(-1.0, W, *sorted((s * (D + 0.3), s * (D - 0.1))), ROOF, ROOF + 1.0, "Masonry")
wedge(-W - 2.9, -W - 0.3, -D - 2.6, 5.0, 0.05, ROOF, -1.0, "Masonry")  # Up the back to the roof.
box(-W - 2.9, -W - 0.3, 5.0, D + 0.3, -1.0, ROOF, "Masonry")
railing((-W - 2.8, -2.0, 2.0), (-W - 2.8, 5.0, ROOF))
railing((-W - 2.8, 5.0, ROOF), (-W - 2.8, D + 0.2, ROOF))
railing((-W - 2.8, D + 0.2, ROOF), (-W - 0.4, D + 0.2, ROOF))
# The machine: two great wheels on one shaft, and the engine's block.
box(-3.6, 0.2, -1.3, 1.3, 0.15, 0.75, "MasonryDark")
for y in (-0.75, 0.75):
    ring = [Vector((-1.7 + 1.25 * math.cos(a), y, 1.85 + 1.25 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, 21)]
    for p, q in zip(ring, ring[1:]):
        beam(p, q, 0.24, 0.16, "SteelRed")
    for p in ring[:-1:4]:
        beam((-1.7, y, 1.85), p, 0.1, 0.1, "SteelRed", col=False)
tube((-1.7, -1.2, 1.85), (-1.7, 1.2, 1.85), 0.14, 0.14, "SteelDark", 10)
box(-5.4, -4.4, 2.6, 5.4, 0.15, 1.9, "SteelDark")
# A stub of a chimney on the roof: cover up there.
box(-3.4, -1.8, -4.4, -2.8, ROOF, ROOF + 4.6, "Masonry")
box(-3.55, -1.65, -4.55, -2.65, ROOF + 4.6, ROOF + 4.9, "MasonryDark")
box(1.0, 2.2, 2.2, 4.4, ROOF, ROOF + 1.15, "Copper")

# ---------------------------------------------------------------- Shelter (origin at its middle, open to +X)
module("Shelter")
box(-2.6, 2.8, -4.2, 4.2, -1.0, 0.14, "MasonryDark")
box(-2.4, -2.0, -4.0, 4.0, 0.14, 2.7, "Masonry")
for s in (1, -1):
    y = sorted((s * 4.0, s * 3.6))
    box(-2.4, 0.2, *y, 0.14, 1.1, "Masonry")
    box(-2.4, 0.2, *y, 2.0, 2.7, "Masonry")
    box(-2.4, -1.4, *y, 1.1, 2.0, "Masonry")
    box(-0.4, 0.2, *y, 1.1, 2.0, "Masonry")
    beam((2.3, s * 3.7, 0.14), (2.3, s * 3.7, 2.75), 0.22, 0.22, "Timber")
hexa([(-2.9, -4.5, 2.7), (3.1, -4.5, 2.7), (3.1, 4.5, 2.7), (-2.9, 4.5, 2.7)], [(-2.9, -4.5, 2.95), (3.1, -4.5, 3.5), (3.1, 4.5, 3.5), (-2.9, 4.5, 2.95)], "Copper")
box(-1.95, -1.45, -3.0, 3.0, 0.45, 0.57, "Timber")
for y in (-2.6, 0.0, 2.6):
    box(-1.9, -1.5, y - 0.06, y + 0.06, 0.14, 0.45, "SteelDark")
box(0.9, 1.3, -1.6, 1.6, 0.14, 1.15, "Masonry")  # Turnstile wall: cover in the opening.

# ---------------------------------------------------------------- Footbridge (north, in place: west end high)
module("Bridge")
A, B = Vector((-BRIDGE_X, BRIDGE_Y, SHOULDER_Z + 0.08)), Vector((BRIDGE_X, BRIDGE_Y, 0.08))
at = lambda t: A + (B - A) * t
beam(at(0) - Vector((0, 0, 0.12)), at(1) - Vector((0, 0, 0.12)), 2.8, 0.24, "Timber")
for s in (1, -1):
    off = Vector((0, s * 1.4, 0))
    railing(at(0.02) + off, at(0.98) + off)
    beam(at(0) + off - Vector((0, 0, 0.3)), at(1) + off - Vector((0, 0, 0.3)), 0.16, 0.36, "SteelRed")
    low = lambda t: at(t) + off - Vector((0, 0, 0.5 + 2.6 * 4 * t * (1 - t)))
    for i in range(14):  # A bow of steel under it.
        beam(low(i / 14), low((i + 1) / 14), 0.16, 0.2, "SteelRed")
        beam(at(i / 14) + off - Vector((0, 0, 0.4)), low((i + 1) / 14) if i < 7 else low(i / 14), 0.09, 0.09, "SteelRed", col=False)
def sheet(t0, t1, s):  # Windbreaks: chest-high plates, on one side and then the other.
    a, b = at(t0) + Vector((0, s * 1.4, 0)), at(t1) + Vector((0, s * 1.4, 0))
    up, side = Vector((0, 0, 1.2)), Vector((0, 0.03, 0))
    hexa([a - side, b - side, b + side, a + side], [a - side + up, b - side + up, b + side + up, a + side + up], "Copper")
sheet(0.14, 0.30, 1); sheet(0.14, 0.30, -1); sheet(0.42, 0.58, 1); sheet(0.42, 0.58, -1); sheet(0.70, 0.86, 1); sheet(0.70, 0.86, -1)
mid = at(0.5)
for s in (1, -1):  # Half-way, a staggered pair of plates across it: nobody shoots its whole length.
    x = mid.x + s * 1.1
    box(x - 0.05, x + 0.05, *sorted((BRIDGE_Y + s * 1.4, BRIDGE_Y + s * 0.05)), mid.z - 0.2, mid.z + 2.1, "Copper")

# ---------------------------------------------------------------- Causeway (in place, west) and what stands on the Stack
module("Causeway")
hexa([(-18.2, -6.6, -6.2), (-7.0, -6.6, -5.7), (-7.0, -3.4, -5.7), (-18.2, -3.4, -6.2)],
     [(-18.2, -6.6, LEDGE_Z + 0.06), (-7.0, -6.6, STACK_Z + 0.06), (-7.0, -3.4, STACK_Z + 0.06), (-18.2, -3.4, LEDGE_Z + 0.06)], "Masonry")
for i in range(10):  # The arch.
    t0, t1 = i / 10, (i + 1) / 10
    drop = lambda t: -6.0 - 4.0 * abs(2 * t - 1) ** 2.4
    x0, x1 = -17.4 + 10.0 * t0, -17.4 + 10.0 * t1
    hexa([(x0, -6.2, drop(t0) - 0.2), (x1, -6.2, drop(t1) - 0.2), (x1, -3.8, drop(t1) - 0.2), (x0, -3.8, drop(t0) - 0.2)],
         [(x0, -6.2, -5.9), (x1, -6.2, -5.9), (x1, -3.8, -5.9), (x0, -3.8, -5.9)], "MasonryDark")
for y in (-6.6, -3.75):
    for x0, x1 in ((-15.6, -13.2), (-10.8, -8.4)):
        box(x0, x1, y, y + 0.35, -5.2, -3.95, "Masonry")

module("Anchor")  # A block that once held the ropes down, with a broken ring.
box(-1.5, 1.5, -1.0, 1.0, -0.6, 1.5, "Masonry")
box(-1.65, 1.65, -1.15, 1.15, 1.5, 1.72, "MasonryDark")
box(-1.7, 1.7, -1.2, 1.2, -0.6, 0.3, "MasonryDark")
for a in np.linspace(0.2, 2.9, 7)[:-1]:
    p, q = (Vector((0.75 * math.cos(b), 0, 1.75 + 0.75 * math.sin(b))) for b in (a, a + 0.45))
    beam(p, q, 0.16, 0.16, "SteelRed")

# ---------------------------------------------------------------- Ropeway
def rope_height(y):
    """The floor of a car: low between the towers, over the bridges, and level into the terminals."""
    y = abs(y)
    if y < TOWER_Y:
        return -0.5 + 9.0 * (y / TOWER_Y) ** 2
    t = min((y - TOWER_Y) / (TERMINAL_Y - TOWER_Y), 1.0)
    return 8.5 + 1.0 * t - 6.0 * t * (1 - t)


HANG = 3.5  # From a car's floor to its rope.
rope = []
for sign in (1, -1):  # North along the east side, round in the terminal, and back.
    rope += [[sign * ROPE_X, sign * y, rope_height(y)] for y in np.linspace(-TERMINAL_Y, TERMINAL_Y, 97)[:-1].tolist()]
    rope += [[sign * ROPE_X * math.cos(a), sign * (TERMINAL_Y + ROPE_X * math.sin(a)), rope_height(TERMINAL_Y)] for a in np.linspace(0, math.pi, 17)[:-1].tolist()]

module("Ropes")
for x in (-ROPE_X, ROPE_X):
    line = [Vector((x, y, rope_height(y) + HANG)) for y in np.linspace(-TERMINAL_Y - 4, TERMINAL_Y + 4, 81).tolist()]
    for p, q in zip(line, line[1:]):
        tube(p, q, 0.035, 0.035, "SteelDark", 6, col=False)

module("Tower")  # Origin on the rope's line, at height 0. It comes up out of the cloud.
top = rope_height(TOWER_Y) + HANG
legs = [(sx, sy) for sx in (1, -1) for sy in (1, -1)]
spread = lambda z: 0.5 + (top + 1.5 - z) * 0.045
heights = [top + 1.5 - 4.0 * i for i in range(18)]
for sx, sy in legs:
    p, q = (Vector((sx * spread(z), 1.6 + sy * spread(z), z)) for z in (heights[0], heights[-1]))
    beam(p, q, 0.2, 0.2, "SteelRed")
for z0, z1 in zip(heights, heights[1:]):
    for (ax, ay), (bx, by) in (((1, 1), (1, -1)), ((1, -1), (-1, -1)), ((-1, -1), (-1, 1)), ((-1, 1), (1, 1))):
        beam((ax * spread(z0), 1.6 + ay * spread(z0), z0), (bx * spread(z1), 1.6 + by * spread(z1), z1), 0.09, 0.09, "SteelRed", col=False)
beam((0, 2.4, top + 0.6), (0, -0.4, top + 0.6), 0.3, 0.4, "SteelRed")
beam((0, 0, top + 0.6), (0, 0, top + 0.05), 0.2, 0.2, "SteelDark")
for y in (-0.5, 0.5):
    tube((-0.12, y, top + 0.2), (0.12, y, top + 0.2), 0.22, 0.22, "SteelDark", 14, col=False)

module("Car")  # Origin in the middle of its floor; it moves along +X.
CX, CY, CH = 1.7, 1.05, 2.35
box(-CX, CX, -CY, CY, 0.0, 0.18, "SteelDark")
box(-CX, CX, -CY, CY, 0.18, 1.0, "CarBlue")
box(-CX - 0.03, CX + 0.03, -CY - 0.03, CY + 0.03, 1.0, 1.1, "CarCream", col=False)
box(-CX, CX, -CY, CY, 1.1, 1.85, "SteelDark")  # Boarded windows, so a car hides what's behind all of it.
for x in (-CX, -0.6, 0.5, CX - 0.1):
    box(x - 0.02, x + 0.12, -CY - 0.03, CY + 0.03, 1.1, 1.85, "CarCream", col=False)
box(-CX, CX, -CY, CY, 1.85, 2.15, "CarCream")
hexa([(-CX - 0.1, -CY - 0.1, 2.15), (CX + 0.1, -CY - 0.1, 2.15), (CX + 0.1, CY + 0.1, 2.15), (-CX - 0.1, CY + 0.1, 2.15)],
     [(-CX + 0.3, -CY + 0.35, CH + 0.1), (CX - 0.3, -CY + 0.35, CH + 0.1), (CX - 0.3, CY - 0.35, CH + 0.1), (-CX + 0.3, CY - 0.35, CH + 0.1)], "CarBlue")
beam((0, 0, CH), (0, 0, HANG + 0.05), 0.14, 0.14, "SteelDark")
beam((-0.6, 0, HANG + 0.05), (0.6, 0, HANG + 0.05), 0.16, 0.2, "SteelRed")

module("Terminal")  # Where the cars turn round, out of reach. Origin at the rope's end, floor level; open to -Y.
box(-17, 17, -1, 18, -1.5, -0.5, "MasonryDark", col=False)
box(-17, 17, 17, 18, -0.5, 7, "Masonry", col=False)
for s in (1, -1):
    box(*sorted((s * 17, s * 16)), -1, 18, -0.5, 7, "Masonry", col=False)
    hexa([(-18, -2, 7), (18, -2, 7), (18, 8.5, 11.5), (-18, 8.5, 11.5)] if s > 0 else [(-18, 8.5, 11.5), (18, 8.5, 11.5), (18, 19, 7), (-18, 19, 7)],
         [(-18, -2, 7.4), (18, -2, 7.4), (18, 8.5, 11.9), (-18, 8.5, 11.9)] if s > 0 else [(-18, 8.5, 11.9), (18, 8.5, 11.9), (18, 19, 7.4), (-18, 19, 7.4)], "Copper", col=False)
box(-3, 3, -1, 0, -0.5, 7, "Masonry", col=False)
tube((0, 0, 4.0), (0, 0, 4.5), 11.8, 11.8, "SteelRed", 48, col=False)

# ---------------------------------------------------------------- Things lying about
module("Drum")  # A drum of rope on its side.
tube((0, -0.75, 0.95), (0, 0.75, 0.95), 0.62, 0.62, "SteelDark", 18)
for y in (-0.85, 0.75):
    tube((0, y, 0.95), (0, y + 0.1, 0.95), 0.98, 0.98, "Timber", 18)

module("Crate")
box(-0.7, 0.7, -0.6, 0.6, -0.2, 1.15, "Timber")
for x in (-0.72, 0.6):
    box(x, x + 0.12, -0.63, 0.63, -0.2, 1.18, "SteelDark", col=False)

module("LowWall")
box(-2.2, 2.2, -0.28, 0.28, -0.4, 1.0, "Masonry")
box(-2.3, 2.3, -0.36, 0.36, 1.0, 1.12, "MasonryDark")

for name, slot in (("BannerRed", "FlagRed"), ("BannerBlue", "FlagBlue")):  # Which side you're on.
    module(name)
    tube((0, 0, -0.3), (0, 0, 7.5), 0.07, 0.05, "SteelDark", 8)
    strip = [(0.08 + 0.3 * i, 0.16 * math.sin(i * 1.1) * min(1, i / 3), 7.3 - 0.05 * i) for i in range(9)]
    verts = [(x, y, z - h) for h in (0.0, 1.5) for x, y, z in strip]
    emit(verts, [(i, 9 + i, 10 + i, i + 1) for i in range(8)], slot, True)

# ---------------------------------------------------------------- Layout
places = []


def put(name, x, y, z=None, yaw=0.0):
    places.append({"module": name, "at": [round(x, 3), round(y, 3), round(mesa_top(x, y) if z is None else z, 3)], "yaw": round(yaw, 2)})


def both(name, x, y, z=None, yaw=0.0):
    """One on the west side and its match, turned 180 degrees, on the east."""
    if z is None:
        z = mesa_top(x, y)
    put(name, x, y, z, yaw)
    put(name, -x, -y, z, yaw + 180)


for name in ("Mesa", "Walls", "Bridge", "Causeway"):
    both(name, 0, 0, 0)
put("Stack", 0, 0, 0)
put("Ropes", 0, 0, 0)
put("CloudSea", 0, 0, -33.0)
both("House", -41.0, -2.0, 0)
both("Shelter", -27.5, 21.0, SHOULDER_Z)
both("Anchor", -3.0, 3.4, STACK_Z, 35)
both("BoulderC", 4.6, 5.6, STACK_Z - 0.1, 50)
both("Tower", -ROPE_X, TOWER_Y, 0)
both("Tower", ROPE_X, TOWER_Y, 0)
both("Terminal", 0, TERMINAL_Y, rope_height(TERMINAL_Y))
both("TerminalRock", 0, TERMINAL_Y + 8, rope_height(TERMINAL_Y) - 1.2, 20)
put("BannerRed", -47.6, 4.6, 3.9, 25)
put("BannerBlue", 47.6, -4.6, 3.9, 205)
for x, y, yaw in ((-31.0, -19.5, 15), (-29.5, 7.6, 80), (-49.5, 18.5, 60), (-22.0, 16.4, 90)):
    both("Crate", x, y, yaw=yaw)
for x, y, yaw in ((-24.5, -20.4, 70), (-51.8, -13.5, 20), (-38.5, 16.8, 100), (-19.2, 2.6, 5)):
    both("Drum", x, y, yaw=yaw)
for x, y, yaw in ((-37.0, -15.0, 90), (-22.5, -25.0, 80), (-46.5, 14.0, 0), (-29.8, -9.0, 90), (-20.5, -11.4, 95)):
    both("LowWall", x, y, yaw=yaw)
for x, y, name, yaw in ((-34.5, -23.0, "BoulderB", 30), (-45.0, -20.5, "BoulderB", 110), (-53.5, 2.0, "BoulderA", 70), (-20.0, -1.8, "BoulderB", 80),
                        (-41.5, 23.5, "BoulderB", 15), (-52.5, 22.5, "BoulderA", 200), (-31.2, 10.0, "BoulderA", 40), (-18.4, -19.2, "BoulderC", 10),
                        (-54.0, -8.0, "BoulderB", 95), (-33.0, 27.0, "BoulderA", 160), (-50.0, 9.0, "BoulderC", 0), (-39.5, -26.0, "BoulderA", 260)):
    both(name, x, y, mesa_top(x, y) - 0.15, yaw)
rng = random.Random(12)
for x, y, name, z in ((-95, 60, "SpireB", -8), (-120, -40, "SpireC", 6), (-78, -92, "SpireA", -14), (-160, 120, "SpireC", 30), (-230, -20, "SpireC", 48),
                      (-60, 150, "SpireB", 12), (-190, -170, "SpireC", 22), (-330, 150, "SpireC", 70), (-100, 260, "SpireC", 40), (-70, -210, "SpireB", 18),
                      (-420, -190, "SpireC", 85), (-88, 5, "SpireA", -20)):
    both(name, x, y, z, rng.uniform(0, 360))

starts = [{"slot": 0, "at": [-53.0, 13.5, 0.1], "yaw": 0}, {"slot": 1, "at": [53.0, -13.5, 0.1], "yaw": 180}]
lights = [[s * x, s * y, z] for s in (1, -1) for x, y, z in ((-41.0, -6.0, 3.0), (-41.0, 2.0, 3.0), (-28.0, 21.0, SHOULDER_Z + 2.4))]


# ---------------------------------------------------------------- Blender scene and export
def make_mesh(name, verts, faces, slots=None, soft=None):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    used = sorted(set(slots)) if slots else []
    for index in used:
        mesh.materials.append(materials[SLOTS[index]])
    if slots:
        mesh.polygons.foreach_set("material_index", [used.index(s) for s in slots])
    mesh.polygons.foreach_set("use_smooth", soft or [False] * len(faces))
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


scene = bpy.context.scene
for obj in list(scene.objects):
    bpy.data.objects.remove(obj)
materials = {}
for slot, (color, metallic, roughness, _) in SURFACES.items():
    material = materials[slot] = bpy.data.materials.new(slot)
    material.use_nodes = True
    material.diffuse_color = (*color, 1)
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
meshes = {n: make_mesh(f"SM_Ropeway_{n}", m.verts, m.faces, m.slots, m.smooth) for n, m in modules.items()}
collision = {n: make_mesh(f"SM_Ropeway_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}


def export(path, items):
    """Each mesh once, at the origin."""
    objects = [bpy.data.objects.new(mesh.name, mesh) for mesh in items]
    for obj in objects:
        scene.collection.objects.link(obj)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_materials="EXPORT", export_image_format="NONE",
                              export_animations=False, export_cameras=False, export_lights=False)
    for obj in objects:
        bpy.data.objects.remove(obj)


export(os.path.join(OUT, "Ropeway.glb"), meshes.values())
export(os.path.join(OUT, "Ropeway_Collision.glb"), collision.values())
with open(os.path.join(OUT, "Ropeway.json"), "w", newline="\n") as f:
    json.dump({"surfaces": SURFACES, "rope": rope, "starts": starts, "lights": lights, "modules": sorted(modules), "collision": sorted(collision),
               "places": places}, f, indent=1)

for i, p in enumerate(places):
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Ropeway.blend"), compress=True)

triangles = {n: sum(len(f) - 2 for f in m.faces) for n, m in modules.items()}
print("ROPEWAY:", len(places), "placed,", sum(triangles[p["module"]] for p in places), "triangles;", triangles)
