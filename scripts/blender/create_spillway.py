"""Model the Spillway map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_spillway.py

Writes to etc/art/spillway: Spillway.glb (one mesh per module), Spillway_Collision.glb (plain versions for collision),
Spillway.json (surface colours, placements, starts, lights and vents) and Spillway.blend (to look at; edits there are lost
on the next run). Then run scripts/editor/create_spillway_map.py in the Unreal editor.

An original map: the overflow works of a mountain reservoir, about 124 m x 52 m, that matches itself turned 180 degrees.
Falling in is death. Metres, +Z up. For the west side (x < 0; the east is the same, turned):

- Shore: a concrete terrace under the cliff, with a gatehouse whose roof one can walk on. The start is beside it.
- Drain: a round shaft 18 m wide that the reservoir pours into. A walkway runs round its rim, 4 m below the shore.
- Vents: two gratings in that walkway that throw people, one onto the tower's roof, one onto the far valve platform.
- Valve platform: 3 m up on the other side of the road, by a footbridge from the shore and a ramp from the middle.
- Middle: the crest road bends past one drain, round the intake tower and past the other drain. Under the tower's
  deck is an open gallery between the two walkways.
"""

import json
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "spillway")
os.makedirs(OUT, exist_ok=True)

LOW_Z, PLATFORM_Z, ROOF_Z, WATER_Z, DEEP_Z = -4.0, 3.0, 5.0, -8.2, -16.0
DRAIN = (-19.0, -13.0)
DRAIN_R, WALK_R, DECK_R = 9.0, 12.0, 11.0

# Slot: colour, metallic, roughness, texture set.
SURFACES = {
    "Rock": ((0.17, 0.19, 0.19), 0.0, 0.9, "Ground"),
    "Water": ((0.02, 0.06, 0.06), 0.0, 0.1, "Water"),
    "Falls": ((0.6, 0.7, 0.7), 0.0, 0.5, "Water"),
    "Jet": ((0.8, 0.9, 0.9), 0.0, 1.0, "Jet"),
    "Concrete": ((0.35, 0.385, 0.40), 0.0, 0.85, "Stone"),
    "ConcreteDark": ((0.18, 0.205, 0.22), 0.0, 0.8, "Stone"),
    "Brick": ((0.30, 0.13, 0.08), 0.0, 0.85, "Stone"),
    "Slate": ((0.09, 0.11, 0.13), 0.1, 0.6, "Stone"),
    "Iron": ((0.05, 0.10, 0.085), 0.4, 0.5, "Steel"),
    "Brass": ((0.45, 0.28, 0.08), 0.8, 0.4, "Steel"),
    "PaintWhite": ((0.62, 0.62, 0.57), 0.0, 0.6, "Steel"),
    "PaintPlum": ((0.30, 0.04, 0.16), 0.1, 0.5, "Steel"),
    "PaintLime": ((0.33, 0.48, 0.05), 0.1, 0.5, "Steel"),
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


def polar(r, a, centre=(0.0, 0.0), z=0.0):
    return Vector((centre[0] + r * math.cos(math.radians(a)), centre[1] + r * math.sin(math.radians(a)), z))


def arc(centre, r0, r1, a0, a1, z0, z1, slot, step=6.0, col=True):
    """A curved wall or slab between two radii and two angles (degrees)."""
    n = max(1, round((a1 - a0) / step))
    for i in range(n):
        a, b = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        if r0 <= 0.01:
            c = Vector((*centre, 0.0))
            tri = [c, polar(r1, a, centre), polar(r1, b, centre)]
            verts = [p + Vector((0, 0, z)) for z in (z0, z1) for p in tri]
            faces = [(0, 2, 1), (3, 4, 5), (1, 2, 5, 4)]
            emit(verts, faces, slot)
            if col:
                collide(verts, faces)
            continue
        ring = [polar(r0, a, centre), polar(r1, a, centre), polar(r1, b, centre), polar(r0, b, centre)]
        hexa([p + Vector((0, 0, z0)) for p in ring], [p + Vector((0, 0, z1)) for p in ring], slot, col)


def sweep(points, half, z0, z1, slot, offset=0.0):
    """A slab along a line of points in the plane, offset to its left."""
    sides = []
    for i, p in enumerate(points):
        d = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        n = Vector((-d.y, d.x, 0))
        sides.append((p + n * (offset - half), p + n * (offset + half)))
    up = Vector((0, 0, 1))
    for (a, b), (c, d) in zip(sides, sides[1:]):
        hexa([a + up * z0, c + up * z0, d + up * z0, b + up * z0], [a + up * z1, c + up * z1, d + up * z1, b + up * z1], slot)


# ---------------------------------------------------------------- Shore (in place, west)
module("Shore")
for x0, x1, y0, y1 in ((-64, -41, -24, 26), (-41, -36, -10, 26), (-41, -36, -24, -16)):
    box(x0, x1, y0, y1, DEEP_Z, 0.0, "Concrete")
ramp((-30.6, -13, LOW_Z), (-41, -13, 0.0), 4.0, "ConcreteDark", 0.5)
box(-37, -35.8, -15, -11, DEEP_Z, -2.7, "Concrete")
for y0, y1 in ((-23.5, -17.5), (-9.0, -4.5), (-1.5, 3.5), (13.0, 19.5)):  # Parapets over the water.
    box(-36.5, -36.0, y0, y1, 0.0, 1.05, "Concrete")
    box(-36.6, -35.9, y0 - 0.1, y1 + 0.1, 1.05, 1.17, "ConcreteDark")
for y in (-23.8, 25.6):
    box(-60, -36, y - 0.2, y + 0.2, 0.0, 1.05, "Concrete")
for s in (-15.9, -10.1):  # Beside the ramp.
    railing((-40.8, s, 0.0), (-36.2, s, 0.0), "Iron")
for y in (-20, -4, 10, 22):  # Buttresses down into the water.
    hexa([(-36, y - 0.8, DEEP_Z), (-33, y - 0.8, DEEP_Z), (-33, y + 0.8, DEEP_Z), (-36, y + 0.8, DEEP_Z)],
         [(-36, y - 0.8, -1.2), (-35.7, y - 0.8, -1.2), (-35.7, y + 0.8, -1.2), (-36, y + 0.8, -1.2)], "ConcreteDark")

# The gorge's side, in folds.
rows, columns = 84, 420
verts, faces = [], []
for i in range(columns + 1):
    y = -330.0 + 660.0 * i / columns
    away = max(0.0, abs(y) - 30.0)
    foot = -61.5 - 0.10 * away - 9.0 * smooth(0, 40, away) * (0.6 + rough(y, 3.0, 37.0, 4.0))
    for j in range(rows + 1):
        h = -17.0 + 92.0 * (j / rows) ** 1.25
        lean = y + 0.35 * h  # The beds of the rock dip to one side.
        crack = 1.0 - min(1.0, abs(rough(lean, h * 0.25, 9.0, 8.0)) * 5.0)
        fold = 3.0 * rough(y, h * 0.5, 17.0, 1.0) + 1.3 * rough(lean, h * 0.3, 5.5, 2.0) + 0.4 * rough(lean, h * 0.4, 2.2, 3.0) - 1.5 * crack ** 2 + 0.5 * rough(y * 0.2, h, 3.0, 9.0)
        calm = 0.35 + 0.65 * smooth(0, 14, away + max(0.0, h - 5.0))
        verts.append((foot - 0.42 * max(0.0, h) - 0.0022 * max(0.0, h) ** 2 + (fold - 2.0) * calm, y, h + 0.5 * rough(y, h, 7.0, 5.0)))
for i in range(columns):
    for j in range(rows):
        a = i * (rows + 1) + j
        faces += [(a, a + rows + 1, a + rows + 2), (a, a + rows + 2, a + 1)]
within = lambda f: all(abs(verts[k][1]) < 40.0 and verts[k][2] < 30.0 for k in f)
for name, part in (("Cliff", [f for f in faces if within(f)]), ("CliffFar", [f for f in faces if not within(f)])):
    module(name)
    used = {k: i for i, k in enumerate(sorted({k for f in part for k in f}))}
    points, part = [verts[k] for k in used], [tuple(used[k] for k in f) for f in part]
    emit(points, part, "Rock", True)
    if name == "Cliff":  # Only what one can reach: bots map all of whatever collides.
        collide(points, part)

module("Hills")  # What closes the view along the reservoir. North; turned for the south.
verts, faces = [], []
for i in range(281):
    a = math.radians(20 + 140 * i / 280)
    for j in range(71):
        r = 330.0 + 12.0 * j
        at = (r * math.cos(a), r * math.sin(a))
        ridge = 0.6 + 0.7 * rough(*at, 260.0, 6.0) + 0.22 * rough(*at, 95.0, 7.0) + 0.09 * rough(*at, 34.0, 8.0)
        z = -17.0 + (j / 70) ** 0.8 * 250.0 * max(0.05, ridge)
        verts.append((r * math.cos(a), r * math.sin(a), z))
for i in range(280):
    for j in range(70):
        a = i * 71 + j
        faces += [(a, a + 1, a + 72), (a, a + 72, a + 71)]
emit(verts, faces, "Rock", True)

# ---------------------------------------------------------------- Water
module("Water")
steps = np.sinh(np.linspace(-4.0, 4.0, 161)) / math.sinh(4.0) * 1100.0
xs = ys = steps.tolist()
n = len(xs)
in_drain = lambda x, y, r: min(math.hypot(x - DRAIN[0], y - DRAIN[1]), math.hypot(x + DRAIN[0], y + DRAIN[1])) < r
emit([(x, y, WATER_Z) for x in xs for y in ys], [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)
     if not in_drain((xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2, 12.0)], "Water", True)
near = np.arange(-120.0, 120.1, 2.0).tolist()  # Bodies float in it, a little under.
n = len(near)
collide([(x, y, WATER_Z - 0.3) for x in near for y in near], [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)
        if not in_drain(near[i] + 1, near[j] + 1, 9.5)])

module("Falls")  # The water bending over the rim and down the shaft. Origin at the drain's middle.
profile = [(13.2, WATER_Z - 0.02), (12.2, WATER_Z + 0.03), (10.6, WATER_Z), (9.6, WATER_Z - 0.25), (8.8, WATER_Z - 0.9), (8.1, WATER_Z - 2.1), (7.4, WATER_Z - 4.2),
           (6.8, WATER_Z - 7.5), (6.4, WATER_Z - 12.0), (6.2, WATER_Z - 20.0), (6.2, WATER_Z - 34.0), (0.02, WATER_Z - 34.5)]
sides = 72
emit([polar(r, 360 * k / sides, z=z) for r, z in profile for k in range(sides)],
     [(i * sides + k, i * sides + (k + 1) % sides, (i + 1) * sides + (k + 1) % sides, (i + 1) * sides + k) for i in range(len(profile) - 1) for k in range(sides)], "Falls", True)

# ---------------------------------------------------------------- The walkway round the drain (in place, west)
module("Walkway")
arc(DRAIN, DRAIN_R, WALK_R, 0, 360, LOW_Z - 0.5, LOW_Z, "Concrete", 5.0)
arc(DRAIN, DRAIN_R - 0.12, DRAIN_R + 0.12, 0, 360, LOW_Z - 0.7, LOW_Z + 0.12, "Iron", 5.0)
for a in range(0, 360, 30):
    p = polar(10.9, a + 15, DRAIN)
    tube((p.x, p.y, DEEP_Z), (p.x, p.y, LOW_Z - 0.45), 0.55, 0.45, "ConcreteDark", 12)
    q = polar(9.1, a + 15, DRAIN)
    beam((p.x, p.y, LOW_Z - 1.6), (q.x, q.y, LOW_Z - 0.6), 0.25, 0.3, "Iron", col=False)
TOWARD = math.degrees(math.atan2(-DRAIN[1], -DRAIN[0]))
for a0, a1 in ((66, 98), (112, 150), (196, 226), (240, 282), (296, 318)):  # Cover on the outer edge, open between.
    arc(DRAIN, WALK_R - 0.35, WALK_R, a0, a1, LOW_Z, LOW_Z + 1.05, "Concrete")
for a0, a1 in ((60, 120), (150, 210), (240, 300)):  # A rail over the drain, broken where the pump stands are.
    ring = [polar(DRAIN_R + 0.1, a0 + (a1 - a0) * i / 10, DRAIN, LOW_Z) for i in range(11)]
    for p, q in zip(ring, ring[1:]):
        beam(p, p + Vector((0, 0, 1.0)), 0.06, 0.06, "Iron")
        beam(p + Vector((0, 0, 1.0)), q + Vector((0, 0, 1.0)), 0.06, 0.06, "Iron")
        beam(p + Vector((0, 0, 0.5)), q + Vector((0, 0, 0.5)), 0.05, 0.05, "Iron")
c, d = polar(WALK_R - 1.0, TOWARD, DRAIN), polar(DECK_R - 2.0, TOWARD + 180)
beam((c.x, c.y, LOW_Z - 0.27), (d.x, d.y, LOW_Z - 0.27), 4.0, 0.5, "Concrete")  # To the gallery under the tower.

# ---------------------------------------------------------------- Crest road (in place, west)
module("Road")
knots = [Vector(p) for p in ((-37.5, 7.8, 0), (-36, 8, 0), (-29, 9.6, 0), (-21, 9.2, 0), (-14, 6.2, 0), (-8.5, 3.2, 0), (-6, 2.2, 0))]


def curve(t):
    t = min(max(t, 0.0), 0.9999) * (len(knots) - 3)
    i, t = int(t), t - int(t)
    a, b, c, d = knots[i:i + 4]
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)


line = [curve(i / 28) for i in range(29)]
sweep(line, 3.5, -0.7, -0.01, "ConcreteDark")
sweep(line, 0.9, -1.9, -0.7, "Concrete", 2.4)
sweep(line, 0.9, -1.9, -0.7, "Concrete", -2.4)
for side, i0, i1 in ((1, 2, 8), (1, 12, 17), (-1, 5, 11), (-1, 15, 20)):  # Parapets on one side and then the other.
    sweep(line[i0:i1 + 1], 0.2, -0.05, 1.05, "Concrete", side * 3.3)
    sweep(line[i0:i1 + 1], 0.28, 1.05, 1.17, "PaintWhite", side * 3.3)
for side, i0, i1 in ((1, 0, 28), (-1, 0, 28)):
    sweep(line[i0:i1 + 1], 0.2, -0.05, 0.16, "Concrete", side * 3.3)
for t in (0.2, 0.52, 0.8):
    p = curve(t)
    box(p.x - 0.9, p.x + 0.9, p.y - 2.9, p.y + 2.9, DEEP_Z, -1.8, "Concrete")
    box(p.x - 1.1, p.x + 1.1, p.y - 3.1, p.y + 3.1, -2.4, -1.85, "ConcreteDark")

# ---------------------------------------------------------------- Intake tower (whole, in place)
module("Tower")
arc((0, 0), 0, DECK_R, 0, 360, -0.5, 0.0, "Concrete", 7.5)
arc((0, 0), DECK_R - 0.1, DECK_R + 0.15, 0, 360, -0.75, -0.02, "ConcreteDark", 7.5)
arc((0, 0), 0, DECK_R - 1.0, 0, 360, LOW_Z - 0.6, LOW_Z, "ConcreteDark", 7.5)
tube((0, 0, DEEP_Z), (0, 0, LOW_Z - 0.55), 7.6, 6.6, "Concrete", 32)
tube((0, 0, LOW_Z), (0, 0, -0.5), 2.9, 2.9, "Brick", 24)
arc((0, 0), 2.85, 3.05, 0, 360, LOW_Z + 1.1, LOW_Z + 1.35, "Brass", 15, col=False)
for a in range(0, 360, 45):
    p = polar(8.9, a + 12)
    tube((p.x, p.y, LOW_Z), (p.x, p.y, -0.5), 0.36, 0.36, "Concrete", 12)
    box(p.x - 0.5, p.x + 0.5, p.y - 0.5, p.y + 0.5, -0.95, -0.5, "Concrete")
APOTHEM, WALL = 5.0, 0.4
HALF = APOTHEM * math.tan(math.radians(22.5))


def panel(side, u0, u1, z0, z1, slot, out=0.0, thick=WALL, apothem=APOTHEM):
    """A piece of one of the eight walls: u along it, z up it."""
    turn = Matrix.Rotation(math.radians(45 * side), 4, "Z")
    solid(turn @ Matrix.Translation((apothem - thick / 2 + out, (u0 + u1) / 2, (z0 + z1) / 2)), (thick, u1 - u0, z1 - z0), slot)


for side in range(8):
    if side % 2:  # A doorway.
        panel(side, -HALF, -1.0, 0, 4.5, "Brick")
        panel(side, 1.0, HALF, 0, 4.5, "Brick")
        panel(side, -1.0, 1.0, 2.6, 4.5, "Brick")
        panel(side, -1.25, 1.25, 2.6, 2.85, "Concrete", 0.08)
    else:  # A window.
        panel(side, -HALF, HALF, 0, 1.1, "Brick")
        panel(side, -HALF, HALF, 2.3, 4.5, "Brick")
        panel(side, -HALF, -1.3, 1.1, 2.3, "Brick")
        panel(side, 1.3, HALF, 1.1, 2.3, "Brick")
        panel(side, -1.45, 1.45, 0.98, 1.1, "Concrete", 0.1)
        panel(side, -HALF, HALF, ROOF_Z, ROOF_Z + 1.0, "Brick", 0.55, 0.35)  # The roof's parapet, open over the doors.
        panel(side, -HALF, HALF, ROOF_Z + 1.0, ROOF_Z + 1.12, "Concrete", 0.6, 0.45)
    a, b = polar(5.65 / math.cos(math.radians(22.5)), 45 * side - 22.5), polar(5.65 / math.cos(math.radians(22.5)), 45 * side + 22.5)
    verts = [Vector((0, 0, 4.5)), a + Vector((0, 0, 4.5)), b + Vector((0, 0, 4.5)), Vector((0, 0, ROOF_Z)), a + Vector((0, 0, ROOF_Z)), b + Vector((0, 0, ROOF_Z))]
    roof = [(0, 2, 1), (3, 4, 5), (1, 2, 5, 4)]
    emit(verts, roof, "Slate")
    collide(verts, roof)
tube((0, 0, 0), (0, 0, 1.0), 1.0, 1.0, "Iron", 20)  # The intake valve, and its wheel.
tube((0, 0, 1.0), (0, 0, 1.35), 0.14, 0.14, "Brass", 10)
wheel = [polar(0.85, a, z=1.35) for a in range(0, 361, 20)]
for p, q in zip(wheel, wheel[1:]):
    beam(p, q, 0.1, 0.1, "Brass", col=False)
for p in wheel[:-1:3]:
    beam((0, 0, 1.35), p, 0.07, 0.07, "Brass", col=False)

# ---------------------------------------------------------------- Between gallery, deck and valve platform (in place, west)
module("Links")
box(-7.0, -3.9, 8.0, 13.5, -0.5, -0.01, "Concrete")
box(3.7, 8.0, 8.0, 13.5, LOW_Z - 0.5, LOW_Z - 0.01, "Concrete")
ramp((5.0, 12.2, LOW_Z), (-4.0, 12.2, 0.0), 2.6, "ConcreteDark", 0.35)
railing((4.4, 13.45, LOW_Z + 0.27), (-3.9, 13.45, 0.0), "Iron")
box(-6.6, -4.4, 11.5, 13.2, DEEP_Z, -0.5, "Concrete")
box(5.5, 7.6, 11.5, 13.2, DEEP_Z, LOW_Z - 0.5, "Concrete")
ramp((-5.9, 12.9, 0.0), (-10.4, 18.6, PLATFORM_Z), 2.4, "Iron", 0.2)

module("Platform")
box(-20, -9, 18, 26, PLATFORM_Z - 0.5, PLATFORM_Z, "Concrete")
box(-20.15, -8.85, 17.85, 26.15, PLATFORM_Z - 0.75, PLATFORM_Z - 0.45, "ConcreteDark")
for x in (-18.4, -10.6):
    for y in (19.6, 24.4):
        tube((x, y, DEEP_Z), (x, y, PLATFORM_Z - 0.6), 0.7, 0.6, "Concrete", 14)
box(-18.2, -15.4, 17.95, 18.35, PLATFORM_Z, PLATFORM_Z + 1.05, "Concrete")
box(-20, -9, 25.6, 26.0, PLATFORM_Z, PLATFORM_Z + 1.05, "Concrete")
box(-9.4, -9.0, 20.6, 25.6, PLATFORM_Z, PLATFORM_Z + 1.05, "Concrete")
railing((-20, 18.1, PLATFORM_Z), (-20, 20.5, PLATFORM_Z), "Iron")
railing((-20, 23.5, PLATFORM_Z), (-20, 25.6, PLATFORM_Z), "Iron")
box(-18.6, -16.8, 23.2, 25.2, PLATFORM_Z, PLATFORM_Z + 1.5, "Iron")  # The valve and its pipe.
tube((-16.8, 24.4, PLATFORM_Z + 0.75), (-11.8, 24.4, PLATFORM_Z + 0.75), 0.5, 0.5, "Iron", 16)
tube((-11.8, 24.4, PLATFORM_Z), (-11.8, 24.4, PLATFORM_Z + 1.6), 0.62, 0.62, "Brass", 16)
A, B = Vector((-36.4, 22, 0.0)), Vector((-19.9, 22, PLATFORM_Z))
ramp(A, B, 2.6, "Iron", 0.2)
for s in (1, -1):
    off = Vector((0, s * 1.3, 0))
    railing(A + off, B + off, "Iron")
    beam(A + off - Vector((0, 0, 0.3)), B + off - Vector((0, 0, 0.3)), 0.18, 0.5, "PaintWhite")
middle = (A + B) / 2
box(middle.x - 0.4, middle.x + 0.4, 20.9, 23.1, DEEP_Z, middle.z - 0.45, "Concrete")
box(middle.x - 1.6, middle.x + 1.6, 20.66, 20.74, middle.z - 0.4, middle.z + 1.45, "Slate")
box(middle.x - 1.6, middle.x + 1.6, 23.26, 23.34, middle.z - 0.4, middle.z + 1.45, "Slate")

# ---------------------------------------------------------------- Gatehouse (in place, west)
module("Gatehouse")
X0, X1, Y0, Y1, H = -54.5, -45.5, -10.0, 2.0, 4.0
T = 0.45
box(X0 - 0.2, X1 + 0.2, Y0 - 0.2, Y1 + 0.2, -0.5, 0.06, "ConcreteDark")
box(X0, X0 + T, Y0, Y1, 0, H, "Brick")
for y0, y1 in ((Y0, -8.2), (-6.0, -2.0), (0.2, Y1)):
    box(X1 - T, X1, y0, y1, 0, H, "Brick")
for y0, y1 in ((-8.2, -6.0), (-2.0, 0.2)):
    box(X1 - T, X1, y0, y1, 2.7, H, "Brick")
    box(X1 - T - 0.05, X1 + 0.12, y0 - 0.2, y1 + 0.2, 2.7, 2.95, "Concrete")
for y in (Y0, Y1 - T):
    box(X0, -52.0, y, y + T, 0, H, "Brick")
    box(-49.8, X1, y, y + T, 0, 1.1, "Brick")
    box(-49.8, X1, y, y + T, 2.3, H, "Brick")
    box(-49.8, -48.8, y, y + T, 1.1, 2.3, "Brick")
    box(-46.6, X1, y, y + T, 1.1, 2.3, "Brick")
    box(-52.0, -49.8, y, y + T, 2.6, H, "Brick")
TOP = H + 0.3
box(X0 - 0.3, X1 + 0.5, Y0 - 0.3, Y1 + 0.3, H, TOP, "Slate")
for y0, y1 in ((Y0 - 0.3, -6.4), (-4.6, -1.4), (0.2, Y1 + 0.3)):
    box(X1 + 0.1, X1 + 0.5, y0, y1, TOP, TOP + 1.05, "Brick")
for y0, y1 in ((Y0 - 0.3, Y0 + 0.1), (Y1 - 0.1, Y1 + 0.3)):
    box(-50.5, X1 + 0.1, y0, y1, TOP, TOP + 1.05, "Brick")
box(-52.4, -50.6, -5.6, -3.4, TOP, TOP + 1.2, "Iron")
wedge(-57.4, -54.8, 13.0, 2.0, 0.0, TOP, -0.5, "Concrete")
box(-57.4, -54.8, -1.0, 2.0, -0.5, TOP, "Concrete")
railing((-57.3, 13.0, 0.0), (-57.3, 2.0, TOP), "Iron")
railing((-57.3, 2.0, TOP), (-57.3, -1.0, TOP), "Iron")
railing((-57.3, -1.0, TOP), (-54.8, -1.0, TOP), "Iron")
box(-51.6, -48.4, -5.0, -3.0, 0.06, 1.0, "Iron")  # The gate engines inside.
tube((-50.0, -4.6, 1.0), (-50.0, -4.6, 2.0), 0.5, 0.35, "Brass", 14)
box(-54.0, -53.2, -9.0, -5.0, 0.06, 1.9, "PaintWhite")

for name, slot in (("MarkPlum", "PaintPlum"), ("MarkLime", "PaintLime")):  # Which side you're on. In place, west.
    module(name)
    box(X1 - 0.02, X1 + 0.06, Y0, Y1, 3.1, 3.7, slot, col=False)
    box(X1 + 0.48, X1 + 0.56, -4.6, -1.4, TOP + 0.2, TOP + 0.85, slot, col=False)
    box(-9.02, -8.94, 20.7, 25.5, PLATFORM_Z + 0.3, PLATFORM_Z + 0.8, slot, col=False)
    box(-36.02, -35.94, -8.8, -4.7, 0.3, 0.8, slot, col=False)
    box(-36.02, -35.94, 13.2, 19.3, 0.3, 0.8, slot, col=False)

# ---------------------------------------------------------------- Things standing about
module("Grate")  # A vent. Origin in its middle, on the walkway.
arc((0, 0), 1.05, 1.35, 0, 360, -0.05, 0.05, "Brass", 15)
arc((0, 0), 0, 1.06, 0, 360, -0.05, 0.015, "Slate", 30)
for i in range(-4, 5):
    w = math.sqrt(1.0 - (i * 0.22) ** 2)
    box(-w, w, i * 0.22 - 0.03, i * 0.22 + 0.03, 0.0, 0.045, "Iron", col=False)

module("Jet")
emit([polar(r, 360 * k / 24, z=z) for r, z in ((0.75, 0.05), (0.85, 1.0), (1.05, 2.4), (1.3, 4.0)) for k in range(24)],
     [(i * 24 + k, i * 24 + (k + 1) % 24, (i + 1) * 24 + (k + 1) % 24, (i + 1) * 24 + k) for i in range(3) for k in range(24)], "Jet", True)

module("Hoist")  # The gear that lifts a sluice gate. Origin on the ground.
box(-0.7, 0.7, -0.9, 0.9, -0.3, 1.2, "Concrete")
for y in (-0.6, 0.6):
    box(-0.12, 0.12, y - 0.12, y + 0.12, 1.2, 2.5, "Iron")
box(-0.35, 0.35, -0.95, 0.95, 2.5, 2.8, "Iron")
tube((0, 0, 0.9), (0, 0, 3.7), 0.09, 0.09, "Brass", 10)
tube((-0.45, 0, 1.75), (0.45, 0, 1.75), 0.42, 0.42, "PaintWhite", 18)

module("Pipes")  # A stack of spare pipe.
for y, z in ((-0.62, 0.3), (0.0, 0.3), (0.62, 0.3), (-0.31, 0.84), (0.31, 0.84)):
    tube((-1.7, y, z), (1.7, y, z), 0.31, 0.31, "Iron", 14)
for x in (-1.2, 1.2):
    box(x - 0.08, x + 0.08, -1.0, 1.0, -0.2, 0.06, "Brass")

module("Chest")
box(-0.75, 0.75, -0.5, 0.5, -0.1, 1.05, "PaintWhite")
box(-0.8, 0.8, -0.55, 0.55, 1.05, 1.15, "Slate")

module("Block")
hexa([(-1.5, -0.55, -0.2), (1.5, -0.55, -0.2), (1.5, 0.55, -0.2), (-1.5, 0.55, -0.2)], [(-1.4, -0.35, 1.1), (1.4, -0.35, 1.1), (1.4, 0.35, 1.1), (-1.4, 0.35, 1.1)], "Concrete")

module("Lamp")
tube((0, 0, -0.1), (0, 0, 3.6), 0.09, 0.06, "Iron", 8)
beam((0, 0, 3.55), (0.8, 0, 3.7), 0.07, 0.07, "Iron", col=False)
box(0.55, 1.05, -0.14, 0.14, 3.58, 3.7, "Brass", col=False)

module("Boulder")
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1)
ico = bpy.context.object
verts = []
for v in ico.data.vertices:
    p = v.co.copy()
    k = 0.85 + 0.25 * mnoise.noise(p * 1.3 + Vector((4, 1, 8))) + 0.1 * mnoise.noise(p * 3.1)
    verts.append((p.x * 1.9 * k, p.y * 1.4 * k, p.z * 1.4 * k + 0.4))
faces = [tuple(f.vertices) for f in ico.data.polygons]
bpy.data.objects.remove(ico)
emit(verts, faces, "Rock", True)
collide(verts, faces)

# ---------------------------------------------------------------- Layout
places = []


def put(name, x, y, z=0.0, yaw=0.0):
    places.append({"module": name, "at": [round(x, 3), round(y, 3), round(z, 3)], "yaw": round(yaw, 2)})


def both(name, x, y, z=0.0, yaw=0.0):
    """One on the west side and its match, turned 180 degrees, on the east."""
    put(name, x, y, z, yaw)
    put(name, -x, -y, z, yaw + 180)


for name in ("Shore", "Cliff", "CliffFar", "Walkway", "Road", "Links", "Platform", "Gatehouse", "Hills"):
    both(name, 0, 0)
put("Tower", 0, 0)
put("Water", 0, 0)
both("Falls", *DRAIN)
put("MarkPlum", 0, 0)
put("MarkLime", 0, 0, 0, 180)

vents = []
# From the roof bots step off through a gap in the parapet, down to the deck.
for angle, target, rise, drop in ((55.0, (-3.0, -1.0, ROOF_Z), 4.0, ((-3.5, -3.5, ROOF_Z), (-5.6, -5.6, 0.0))), (-30.0, (14.0, -21.6, PLATFORM_Z), 5.0, ())):
    p = polar(10.5, angle, DRAIN, LOW_Z)
    both("Grate", p.x, p.y, LOW_Z)
    for s in (1, -1):
        vents.append({"at": [round(s * p.x, 3), round(s * p.y, 3), LOW_Z], "target": [s * target[0], s * target[1], target[2]], "rise": rise,
                      "drop": [[s * q[0], s * q[1], q[2]] for q in drop]})

for a in (130, 218, 262, 0):  # On the walkway, against its outer edge.
    p = polar(11.0, a, DRAIN)
    both("Hoist" if a in (130, 262) else "Chest", p.x, p.y, LOW_Z, a + 90 if a not in (130, 262) else a)
for t, off, name in ((0.17, -1.9, "Pipes"), (0.36, 1.8, "Hoist"), (0.60, -1.6, "Block"), (0.80, 1.7, "Chest")):  # On the road.
    p, d = curve(t), (curve(t + 0.02) - curve(t)).normalized()
    yaw = math.degrees(math.atan2(d.y, d.x))
    both(name, p.x - d.y * off, p.y + d.x * off, 0.0, yaw + (90 if name == "Block" else 0))
for x, y, yaw in ((-42.5, 14.5, 80), (-46.0, 20.5, 10), (-41.5, 1.0, 95), (-43.0, -20.0, 60), (-55.0, 18.5, 40), (-51.5, -17.0, 0)):
    both("Block", x, y, 0.0, yaw)
for x, y, yaw in ((-49.0, 12.0, 25), (-57.5, -14.5, 80), (-38.8, 5.0, 90)):
    both("Pipes", x, y, 0.0, yaw)
for x, y, yaw in ((-44.0, 7.0, 15), (-38.0, 24.2, 0), (-47.0, -21.5, 100), (-12.4, 20.0, 0)):
    both("Chest", x, y, PLATFORM_Z if x > -30 else 0.0, yaw)
for x, y, z, yaw in ((7.6, -5.2, 0.0, 125), (-1.5, -8.8, 0.0, 10), (6.2, 3.4, LOW_Z, 60)):  # On the deck, and under it.
    both("Block", x, y, z, yaw)
for x, y, yaw in ((-59.2, 23.0, 30), (-59.5, -20.5, 100), (-60.0, 4.5, 70)):
    both("Boulder", x, y, 0.0, yaw)
lamps = [(-37.2, 12.2, 0.0, 200), (-37.2, -16.6, 0.0, 180), (-10.0, 25.0, PLATFORM_Z, 230), (-50.0, 8.5, 0.0, 300)]
for x, y, z, yaw in lamps:
    both("Lamp", x, y, z, yaw)

starts = [{"slot": 0, "at": [-58.6, 9.5, 0.1], "yaw": 0}, {"slot": 1, "at": [58.6, -9.5, 0.1], "yaw": 180}]
lights = [[s * x, s * y, z] for s in (1, -1) for x, y, z in ((-50.0, -7.5, 3.3), (-50.0, -0.5, 3.3), (-6.0, -3.0, -1.1), (3.0, -6.0, -1.1), (-2.6, 0.0, 3.6))]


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
meshes = {n: make_mesh(f"SM_Spillway_{n}", m.verts, m.faces, m.slots, m.smooth) for n, m in modules.items()}
collision = {n: make_mesh(f"SM_Spillway_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}


def export(path, items):
    """Each mesh once, at the origin."""
    objects = [bpy.data.objects.new(mesh.name, mesh) for mesh in items]
    for obj in objects:
        scene.collection.objects.link(obj)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_materials="EXPORT", export_image_format="NONE",
                              export_animations=False, export_cameras=False, export_lights=False)
    for obj in objects:
        bpy.data.objects.remove(obj)


export(os.path.join(OUT, "Spillway.glb"), meshes.values())
export(os.path.join(OUT, "Spillway_Collision.glb"), collision.values())
with open(os.path.join(OUT, "Spillway.json"), "w", newline="\n") as f:
    json.dump({"surfaces": SURFACES, "vents": vents, "drain": DRAIN, "starts": starts, "lights": lights, "modules": sorted(modules), "collision": sorted(collision),
               "places": places}, f, indent=1)

for i, p in enumerate(places):
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Spillway.blend"), compress=True)

triangles = {n: sum(len(f) - 2 for f in m.faces) for n, m in modules.items()}
print("SPILLWAY:", len(places), "placed,", sum(triangles[p["module"]] for p in places), "triangles;", triangles)
