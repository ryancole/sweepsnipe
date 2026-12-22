"""Model the Farfield map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_farfield.py

Writes to etc/art/farfield: Farfield.glb (one mesh per module), Farfield_Collision.glb (plain versions for collision),
Farfield.json (surface colours, placements and starts), the textures and Farfield.blend (to look at; edits there are lost
on the next run). Then run scripts/editor/create_farfield_map.py in the Unreal editor.

An original map: an abandoned radio observatory in an autumn highland valley, about 174 m x 94 m, that matches itself
turned 180 degrees. Metres, +Z up. For the west side (x < 0; the east is the same, turned):

- Station: a control room on a 4 m plateau, with a slit window onto the valley and a roof under a white radome. The
  spawn is in the yard beside it, behind a screen wall.
- Bench: a 7 m basalt ledge along the north side. Walk up from the plateau or from the ramp at its far end.
- Gallery: a covered cable run along the south side, with slits onto the valley.
- Middle: a 36 m dish set in the ground, low and open, under a footbridge with the receiver cabin half-way.
"""

import json
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "farfield")
os.makedirs(OUT, exist_ok=True)

NEAR_X, NEAR_Y = 108, 72  # Half size of the detailed ground; the backdrop carries on past it.
PLATEAU_Z, BENCH_Z = 4.0, 7.0
DISH_R, DISH_DEPTH, RIM_Z = 18.0, 4.0, 0.5
DECK_Z = 3.4
SPLAT_HALF = 128.0  # The ground's paint texture covers this square.

# Slot: colour, metallic, roughness, texture set.
SURFACES = {
    "Ground": ((0.20, 0.15, 0.06), 0.0, 0.9, "Turf"),
    "Basalt": ((0.085, 0.085, 0.095), 0.0, 0.75, "Stone"),
    "Concrete": ((0.33, 0.31, 0.28), 0.0, 0.8, "Stone"),
    "ConcreteDark": ((0.15, 0.15, 0.15), 0.0, 0.7, "Stone"),
    "PanelWhite": ((0.60, 0.59, 0.55), 0.1, 0.5, "Steel"),
    "PanelGrey": ((0.30, 0.32, 0.33), 0.2, 0.5, "Steel"),
    "SteelDark": ((0.06, 0.065, 0.07), 0.6, 0.5, "Steel"),
    "SignalOrange": ((0.65, 0.13, 0.02), 0.1, 0.5, "Steel"),
    "Bark": ((0.11, 0.07, 0.045), 0.0, 0.9, "Stone"),
    "Needles": ((0.50, 0.25, 0.04), 0.0, 0.8, None),
    "Blades": ((0.27, 0.20, 0.085), 0.0, 0.8, None),
    "Heather": ((0.15, 0.07, 0.12), 0.0, 0.8, None),
}
SLOTS = list(SURFACES)


# ---------------------------------------------------------------- Shape of the land
def smooth(a, b, x):
    t = np.clip((np.asarray(x, dtype=float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


LATTICE = np.random.default_rng(41).random((256, 256))


def value_noise(x, y, size):
    """Smooth noise, -1..1, with features about size metres across."""
    u, v = np.asarray(x, dtype=float) / size + 91.3, np.asarray(y, dtype=float) / size + 57.7
    iu, iv = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - iu, v - iv
    fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
    at = lambda a, b: LATTICE[a % 256, b % 256]
    low = at(iu, iv) * (1 - fu) + at(iu + 1, iv) * fu
    high = at(iu, iv + 1) * (1 - fu) + at(iu + 1, iv + 1) * fu
    return (low * (1 - fv) + high * fv) * 2 - 1


def even_noise(x, y, size):
    """The same noise, matching itself turned 180 degrees."""
    return (value_noise(x, y, size) + value_noise(-np.asarray(x), -np.asarray(y), size)) * 0.7


def dish_height(r):
    return RIM_Z - DISH_DEPTH + DISH_DEPTH * (r / DISH_R) ** 2


def edge_distance(x, y):
    """Metres past the foot of the valley's cliffs; negative inside."""
    dy = np.abs(y) - 47 - 2.5 * even_noise(x, y, 24)
    dx = np.abs(x) - 88 - 1.5 * even_noise(x, y, 17)
    return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0)


def west(x, y):
    plateau = PLATEAU_Z * smooth(-48, -62, x)
    bench = BENCH_Z * smooth(25.2, 26.8, y) * smooth(-4, -21, x) * smooth(-80, -61, x)
    return np.maximum(plateau, bench)


def height(x, y):
    x, y = np.asarray(x, dtype=float), np.asarray(y, dtype=float)
    r = np.hypot(x, y)
    d = edge_distance(x, y)
    # Flat where something is built.
    flat = np.maximum(1 - smooth(22, 32, r), smooth(58, 64, np.abs(x)) * (1 - smooth(16, 23, np.abs(y))))
    for sign in (1, -1):
        gx, gy = x * sign, y * sign
        flat = np.maximum(flat, smooth(-60, -54, gx) * (1 - smooth(-16, -10, gx)) * smooth(-42, -39.5, gy) * (1 - smooth(-32, -28, gy)))
    h = np.maximum(west(x, y), west(-x, -y))
    h = h + (1 - flat) * (0.75 * even_noise(x, y, 15) + 0.18 * even_noise(x, y, 4))
    # The cliffs: too steep to climb, then hillside, then mountains.
    top = np.where(np.abs(x) > 88, 9.0, 12.5) + 3 * even_noise(x, y, 30)
    h = h + top * np.clip(d / 4.0, 0, 1) + 0.42 * np.clip(d - 4, 0, 60) * (1 + 0.5 * even_noise(x, y, 22))
    ridges = 1 - np.abs(even_noise(x, y, 130)) + 0.35 * (1 - np.abs(even_noise(x, y, 47)))
    h = h + smooth(45, 330, d) * 95 * ridges
    inside = r < DISH_R - 0.4
    return np.where(inside, dish_height(np.minimum(r, DISH_R)) - 0.6, np.where(r < 24, h * smooth(18, 24, r) + 0.35 * (1 - smooth(18, 24, r)), h))


def ground(x, y):
    return float(height(x, y))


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


def railing(a, b, slot="SignalOrange"):
    a, b = Vector(a), Vector(b)
    count = max(1, round((b - a).length / 2.0))
    up = Vector((0, 0, 1))
    for i in range(count + 1):
        p = a + (b - a) * i / count
        beam(p, p + up * 1.05, 0.06, 0.06, slot)
    for h in (0.55, 1.05):
        beam(a + up * h, b + up * h, 0.06, 0.06, slot)


def reflector(matrix, radius, depth, rings=5, sides=28, thickness=0.12):
    """A dish: white inside, grey ribs behind. matrix puts its bottom at the origin, opening along +Z."""
    def point(i, j, drop):
        r = radius * i / rings
        a = 2 * math.pi * j / sides
        return matrix @ Vector((r * math.cos(a), r * math.sin(a), depth * (r / radius) ** 2 - drop))

    for drop, slot, flip in ((0, "PanelWhite", False), (thickness, "PanelGrey", True)):
        verts = [point(i, j, drop) for i in range(rings + 1) for j in range(sides)]
        faces = []
        for i in range(rings):
            for j in range(sides):
                k = (j + 1) % sides
                f = (i * sides + j, (i + 1) * sides + j, (i + 1) * sides + k, i * sides + k)
                f = (f[0], f[1], f[2]) if i == 0 else f
                faces.append(tuple(reversed(f)) if flip else f)
        emit(verts, faces, slot, True)
        collide(verts, faces)
    lip = [point(rings, j, d) for d in (0, thickness) for j in range(sides)]
    emit(lip, [(j, sides + j, sides + (j + 1) % sides, (j + 1) % sides) for j in range(sides)], "PanelGrey")
    for j in range(0, sides, 4):
        a = 2 * math.pi * j / sides
        out = Vector((math.cos(a), math.sin(a), 0))
        for i in range(1, rings):
            p, q = (matrix @ (out * (radius * k / rings) + Vector((0, 0, depth * (k / rings) ** 2 - thickness - 0.1))) for k in (i, i + 1))
            beam(p, q, 0.08, 0.2, "SteelDark", col=False)
    focus = matrix @ Vector((0, 0, radius * 0.75))
    for j in range(4):
        a = math.pi / 4 + math.pi / 2 * j
        beam(matrix @ Vector((radius * 0.7 * math.cos(a), radius * 0.7 * math.sin(a), depth * 0.49)), focus, 0.07, 0.07, "SteelDark", col=False)
    tube(focus, matrix @ Vector((0, 0, radius * 0.62)), 0.12 * radius ** 0.5, 0.2 * radius ** 0.5, "SignalOrange", col=False)


# ---------------------------------------------------------------- Ground
def grid_mesh(xs, ys, keep=None, drop=None):
    gx, gy = np.meshgrid(xs, ys, indexing="ij")
    z = height(gx, gy)
    if drop is not None:
        z = z - drop(gx, gy)
    verts = np.stack([gx, gy, z], -1).reshape(-1, 3).tolist()
    n = len(ys)
    faces = []
    for i in range(len(xs) - 1):
        for j in range(n - 1):
            if keep and not keep(xs[i], xs[i + 1], ys[j], ys[j + 1]):
                continue
            a, b, c, d = i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1
            faces += [(a, b, c), (a, c, d)] if (i + j) % 2 else [(a, b, d), (b, c, d)]
    return verts, faces


module("Ground")
ground_verts, ground_faces = grid_mesh(np.arange(-NEAR_X, NEAR_X + 1), np.arange(-NEAR_Y, NEAR_Y + 1))
emit(ground_verts, ground_faces, "Ground", True)
collide(ground_verts, ground_faces)
# Nobody can climb out: walls along the cliff tops, where they only meet shots already past the edge.
for s in (1, -1):
    box(-104, 104, min(s * 60, s * 61), max(s * 60, s * 61), 0, 45, "Ground", show=False)
    box(min(s * 100, s * 101), max(s * 100, s * 101), -61, 61, 0, 45, "Ground", show=False)

module("Backdrop")
far = np.arange(-560, 561, 5)
emit(*grid_mesh(far, far, keep=lambda x0, x1, y0, y1: max(abs(x0), abs(x1)) > NEAR_X - 9 or max(abs(y0), abs(y1)) > NEAR_Y - 9,
                drop=lambda x, y: np.where((np.abs(x) < NEAR_X - 4) & (np.abs(y) < NEAR_Y - 4), 3.0, 0.0)), "Ground", True)

# ---------------------------------------------------------------- The great dish, its bridge and cabin
module("GreatDish")
RINGS, SECTORS = 6, 40
missing = {(4, 3), (4, 4), (5, 4), (3, 11), (5, 14), (5, 15), (4, 17), (2, 8)}  # Lost panels, matched on the other side.
radii = [DISH_R * i / RINGS for i in range(RINGS + 1)]


def dish_point(r, a, lift=0.0):
    return (r * math.cos(a), r * math.sin(a), dish_height(r) + lift)


for i in range(RINGS):
    for j in range(SECTORS):
        a0, a1 = 2 * math.pi * j / SECTORS, 2 * math.pi * (j + 1) / SECTORS
        r0, r1 = radii[i], radii[i + 1]
        full = [dish_point(r0, a0), dish_point(r1, a0), dish_point(r1, a1), dish_point(r0, a1)]
        full = full if i else full[:3]
        collide(full, [tuple(range(len(full)))])
        emit([(x, y, z - 0.14) for x, y, z in full], [tuple(range(len(full)))], "SteelDark")
        if (i, j) in missing or (i, (j + SECTORS // 2) % SECTORS) in missing:
            continue
        mid = sum((Vector(p) for p in full), Vector()) / len(full)
        top = [Vector(p) + (mid - Vector(p)).normalized() * 0.045 for p in full]
        n = len(top)
        slot = "PanelGrey" if (i * 7 + (j % (SECTORS // 2)) * 5) % 9 == 0 else "PanelWhite"
        emit(top + [p - Vector((0, 0, 0.1)) for p in top],
             [tuple(range(n))] + [(k, n + k, n + (k + 1) % n, (k + 1) % n) for k in range(n)], slot)
profile = [(DISH_R - 0.5, -0.8), (DISH_R - 0.5, RIM_Z + 0.05), (DISH_R + 1.3, RIM_Z + 0.05), (DISH_R + 1.9, -0.8)]
verts = [(r * math.cos(2 * math.pi * j / 80), r * math.sin(2 * math.pi * j / 80), z) for j in range(80) for r, z in profile]
faces = [(4 * j + k, 4 * j + k + 1, 4 * ((j + 1) % 80) + k + 1, 4 * ((j + 1) % 80) + k) for j in range(80) for k in range(3)]
faces = [tuple(reversed(f)) for f in faces]
emit(verts, faces, "Concrete")
collide(verts, faces)

module("Bridge")
for s in (1, -1):
    ramp((0, s * 31.0, -0.75), (0, s * 19.5, DECK_Z), 2.6, "Concrete")  # Its foot runs into the ground.
    for x in (-1.6, 1.6):  # Piers on the rim.
        box(x - 0.35, x + 0.35, s * 19 - 0.5, s * 19 + 0.5, -0.8, DECK_Z - 0.2, "Concrete")
    for x in (-1.35, 1.35):
        railing((x, s * 2.6, DECK_Z), (x, s * 19.4, DECK_Z))
        for i in range(8):  # The truss under the deck.
            y0, y1 = 19 - i * 2.375, 19 - (i + 1) * 2.375
            z0, z1 = (DECK_Z - 0.35, DECK_Z - 1.5) if i % 2 == 0 else (DECK_Z - 1.5, DECK_Z - 0.35)
            beam((x, s * y0, z0), (x, s * y1, z1), 0.1, 0.1, "PanelGrey")
        beam((x, s * 16.6, DECK_Z - 1.5), (x, 0, DECK_Z - 1.5), 0.14, 0.14, "PanelGrey")
        # Waist-high plates on the railings: cover on part of the bridge.
        box(x - 0.03, x + 0.03, *sorted((s * 8.0, s * 12.5)), DECK_Z + 0.02, DECK_Z + 1.05, "PanelWhite")
box(-1.4, 1.4, -19.6, 19.6, DECK_Z - 0.2, DECK_Z, "PanelGrey")
# The cabin: open to the bridge at both ends, with windows east and west.
C, T = 2.3, 0.15
box(-C - 0.1, C + 0.1, -2.7, 2.7, DECK_Z - 0.35, DECK_Z + 0.02, "SteelDark")
box(-C - 0.3, C + 0.3, -2.9, 2.9, DECK_Z + 2.7, DECK_Z + 2.95, "SignalOrange")
for s in (1, -1):
    x = sorted((s * C, s * (C - T)))
    box(*x, -2.6, 2.6, DECK_Z, DECK_Z + 1.05, "PanelWhite")
    box(*x, -2.6, 2.6, DECK_Z + 2.05, DECK_Z + 2.7, "PanelWhite")
    for y0, y1 in ((-2.6, -2.0), (-0.3, 0.3), (2.0, 2.6)):
        box(*x, y0, y1, DECK_Z + 1.05, DECK_Z + 2.05, "PanelWhite")
    for y in (-2.6, 2.45):
        box(*sorted((s * C, s * 0.75)), y, y + T, DECK_Z, DECK_Z + 2.7, "PanelWhite")
tube((0, 0, DECK_Z - 0.35), (0, 0, DECK_Z - 2.1), 1.3, 0.75, "PanelWhite", 20)
tube((0, 0, DECK_Z - 2.1), (0, 0, DECK_Z - 3.3), 0.35, 0.95, "SignalOrange", 20)
tube((0, 0, DECK_Z + 2.95), (0, 0, DECK_Z + 9.5), 0.09, 0.04, "SteelDark", 8)

# ---------------------------------------------------------------- Station (origin at the plateau, facing +X)
module("Station")
W0, W1, D, H, TH = -6.0, 6.0, 7.0, 3.2, 0.4
box(W0 - 1, W1 + 1, -D - 1, D + 1, -1.5, 0.06, "ConcreteDark")
box(W0, W0 + TH, -D, D, 0, H, "Concrete")  # Back wall.
box(W1 - TH, W1, -D, D, 0, 1.05, "Concrete")  # Front, with a long slit cut by posts.
box(W1 - TH, W1, -D, D, 2.05, H, "Concrete")
for y0, y1 in ((-D, -5.2), (-2.0, -1.4), (1.4, 2.0), (5.2, D)):
    box(W1 - TH, W1, y0, y1, 1.05, 2.05, "Concrete")
for s in (1, -1):  # Side walls, each with a door.
    y = sorted((s * D, s * (D - TH)))
    box(W0, -1.0, *y, 0, H, "Concrete")
    box(0.8, W1, *y, 0, H, "Concrete")
    box(-1.0, 0.8, *y, 2.4, H, "Concrete")
    box(-1.15, 0.95, *sorted((s * D, s * (D + 0.12))), 2.4, 2.6, "SignalOrange")
box(W0 - 0.3, W1 + 0.5, -D - 0.3, D + 0.3, H, H + 0.35, "Concrete")
ROOF = H + 0.35
box(W1 + 0.2, W1 + 0.5, -D - 0.3, D + 0.3, ROOF, ROOF + 0.95, "Concrete")  # Parapet.
for s in (1, -1):
    box(-1.0, W1 + 0.5, *sorted((s * (D + 0.3), s * D)), ROOF, ROOF + 0.95, "Concrete")
ramp((W0 - 1.7, -D - 5.4, 0.0), (W0 - 1.7, 3.6, ROOF), 2.4, "Concrete")  # Up the back to the roof.
box(W0 - 2.9, W0 - 0.2, 3.5, 6.2, ROOF - 0.3, ROOF, "Concrete")
box(W0 - 2.9, W0 - 2.5, 5.6, 6.2, 0, ROOF - 0.3, "Concrete")
railing((W0 - 2.8, -4.0, 2.05), (W0 - 2.8, 3.5, ROOF))
box(W1 - TH, W1, D, D + 8.5, -1.5, 2.6, "Concrete")  # Screens the yard, where the spawn is.
box(W1 - TH - 0.1, W1 + 0.1, D + 0.3, D + 8.6, 2.6, 2.75, "ConcreteDark")
box(-1.6, 1.6, -0.9, 0.9, 0.06, 0.95, "PanelGrey")  # Consoles.
box(-1.3, 1.3, -0.25, 0.25, 0.95, 1.7, "SteelDark")
for s in (1, -1):
    box(W0 + TH, W0 + TH + 0.8, *sorted((s * 2.5, s * 5.5)), 0.06, 2.1, "PanelGrey")
RADOME = 2.9
tube((-2.4, 0, ROOF), (-2.4, 0, ROOF + 0.7), 2.3, 2.3, "PanelGrey", 24)
bm_verts, bm_faces = [], []
RAD_CENTER = Vector((-2.4, 0, ROOF + 0.7 + 1.75))
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=RADOME)
ico = bpy.context.object
bm_verts = [ico.matrix_world @ v.co for v in ico.data.vertices]
bm_faces = [tuple(p.vertices) for p in ico.data.polygons]
bpy.data.objects.remove(ico)
seated = [Vector((v.x, v.y, max(v.z, -1.75))) + RAD_CENTER for v in bm_verts]
collide(seated, bm_faces)
emit(seated, bm_faces, "PanelWhite")  # Faceted, as a radome's panels are.
tube((4.6, -5.8, ROOF), (4.6, -5.8, ROOF + 6), 0.07, 0.03, "SteelDark", 8)

# ---------------------------------------------------------------- Gallery (along +X, valley side +Y)
module("Gallery")
GL, GW, GH = 16.0, 2.4, 2.7  # Half length, half width, height.
box(-GL, GL, -GW, GW, -1.0, 0.06, "ConcreteDark")
box(-GL, GL, -GW, -GW + 0.4, 0, GH, "Concrete")
box(-GL - 0.4, GL + 0.4, -GW - 0.2, GW + 0.7, GH, GH + 0.35, "Concrete")
edges = [-GL]
for c in (-13, -9.5, -6, 6, 9.5, 13):
    edges += [c - 1.2, c + 1.2]
    box(c - 1.2, c + 1.2, GW - 0.35, GW, 0, 1.0, "Concrete")
    box(c - 1.2, c + 1.2, GW - 0.35, GW, 2.0, GH, "Concrete")
edges.append(GL)
for a, b in zip(edges[::2], edges[1::2]):
    if a < 0 < b:  # The door half-way.
        box(a, -1.3, GW - 0.35, GW, 0, GH, "Concrete")
        box(1.3, b, GW - 0.35, GW, 0, GH, "Concrete")
    else:
        box(a, b, GW - 0.35, GW, 0, GH, "Concrete")
for x in range(-14, 15, 4):
    if abs(x) > 1.5:
        beam((x, GW + 0.55, 0), (x, GW + 0.15, GH), 0.35, 0.3, "Concrete")
for i, z in enumerate((1.5, 1.85, 2.2)):  # The cables it was built for.
    tube((-GL, -GW + 0.52, z), (GL, -GW + 0.52, z), 0.07, 0.07, ("SteelDark", "SignalOrange", "SteelDark")[i], 8, col=False)

# ---------------------------------------------------------------- Antennas, debris
module("Antenna")
tube((0, 0, -1.2), (0, 0, 1.5), 0.95, 0.8, "Concrete", 12)
tube((0, 0, 1.5), (0, 0, 2.5), 0.35, 0.3, "PanelGrey", 12)
reflector(Matrix.Translation((0.25, 0, 2.7)) @ Matrix.Rotation(math.radians(52), 4, "Y"), 2.7, 0.75)

module("BigAntenna")
tube((0, 0, -2), (0, 0, 4.2), 2.3, 1.7, "Concrete", 20)
tube((0, 0, 4.2), (0, 0, 5.4), 1.2, 1.2, "PanelGrey", 20)
for s in (1, -1):
    beam((-0.6, s * 1.1, 5.2), (0.4, s * 1.1, 7.6), 0.35, 0.6, "PanelGrey")
reflector(Matrix.Translation((0.4, 0, 7.4)) @ Matrix.Rotation(math.radians(38), 4, "Y"), 6.5, 1.7, 7, 40, 0.18)

module("Panel")  # A panel off the great dish, propped on its edge.
solid(Matrix.Translation((0, 0, 0.75)) @ Matrix.Rotation(math.radians(24), 4, "Y"), (0.12, 3.0, 1.9), "PanelWhite")
for y in (-1.0, 1.0):
    beam((0.75, y, 0.0), (0.1, y, 0.95), 0.1, 0.1, "SteelDark")

module("Crate")
box(-0.8, 0.8, -0.6, 0.6, -0.3, 1.15, "PanelGrey")
for x in (-0.72, 0.62):
    box(x, x + 0.1, -0.63, 0.63, -0.3, 1.18, "SignalOrange", col=False)


# ---------------------------------------------------------------- Rock and plants
def basalt(name, seed, length, depth, low, high, size):
    """A bank of six-sided columns. Its face looks along -Y; the tops step at random."""
    module(name)
    rng = random.Random(seed)
    rows = max(1, round(depth / (size * 1.5)))
    count = round(length / (size * math.sqrt(3)))
    for row in range(rows):
        for i in range(count + row % 2):
            x = (i - (count - 1) / 2 - 0.5 * (row % 2)) * size * math.sqrt(3)
            y = row * size * 1.5
            top = rng.uniform(low, high) - (0.12 * high if row == 0 and rng.random() < 0.5 else 0)
            lean = Vector((rng.uniform(-0.02, 0.02) * top, rng.uniform(-0.01, 0.02) * top, 0))
            ring = [Vector((math.sin(math.pi / 3 * k) * size, math.cos(math.pi / 3 * k) * size, 0)) for k in range(6)]
            at = Vector((x, y, 0))
            tilt = [rng.uniform(-0.12, 0.12) for _ in range(6)]
            verts = [at + p + Vector((0, 0, -2.5)) for p in ring]
            verts += [at + lean + p * 0.99 + Vector((0, 0, top - 0.08 + t)) for p, t in zip(ring, tilt)]
            verts += [at + lean + p * 0.88 + Vector((0, 0, top + t)) for p, t in zip(ring, tilt)]
            verts.append(at + lean + Vector((0, 0, top + 0.02)))
            # The ring runs clockwise seen from above.
            faces = [((k + 1) % 6, k, 6 + k, 6 + (k + 1) % 6) for k in range(6)]
            faces += [(6 + (k + 1) % 6, 6 + k, 12 + k, 12 + (k + 1) % 6) for k in range(6)]
            faces += [(12 + (k + 1) % 6, 12 + k, 18) for k in range(6)]
            emit(verts, faces, "Basalt")
            collide(verts, faces)


basalt("ColumnsA", 3, 6.2, 1.6, 6.5, 7.7, 0.52)
basalt("ColumnsB", 8, 6.2, 1.6, 6.3, 8.1, 0.52)
basalt("CliffA", 5, 10.5, 3.6, 9.0, 14.5, 0.85)
basalt("CliffB", 12, 10.5, 3.6, 7.5, 13.0, 0.85)
basalt("Outcrop", 21, 3.0, 2.3, 1.1, 2.5, 0.5)

for name, seed, size in (("BoulderA", 1, (1.5, 1.2, 1.15)), ("BoulderB", 2, (2.3, 1.7, 1.7)), ("BoulderC", 3, (0.9, 1.0, 0.75))):
    module(name)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1)
    ico = bpy.context.object
    verts = []
    for v in ico.data.vertices:
        p = v.co.copy()
        cell = mnoise.voronoi(p * 1.1 + Vector((seed * 7, 0, 0)))[0]
        k = 0.78 + 0.32 * (cell[1] - cell[0]) + 0.12 * mnoise.noise(p * 2.3 + Vector((0, seed * 5, 0)))
        verts.append((p.x * size[0] * k, p.y * size[1] * k, p.z * size[2] * k + size[2] * 0.35))
    faces = [tuple(f.vertices) for f in ico.data.polygons]
    bpy.data.objects.remove(ico)
    emit(verts, faces, "Basalt", True)
    collide(verts, faces)


def larch(name, seed, tall):
    """A golden larch. Bare below 3 m, so it hides nobody; only its trunk stops shots."""
    module(name)
    rng = random.Random(seed)
    tube((0, 0, -1), (0, 0, tall), 0.2 * tall / 10, 0.02, "Bark", 9)
    verts, faces = [], []
    z = 3.0
    while z < tall - 0.2:
        t = (z - 3.0) / (tall - 3.0)
        reach = (1 - t) ** 0.8 * tall * 0.21 + 0.25
        for _ in range(4 if t > 0.75 else 6):
            a = rng.uniform(0, 2 * math.pi)
            out = Vector((math.cos(a), math.sin(a), 0))
            side = Vector((-out.y, out.x, 0))
            size = reach * rng.uniform(0.7, 1.1)
            base = Vector((0, 0, z + rng.uniform(-0.15, 0.15)))

            def along(s):  # Sags, then lifts at the tip.
                return base + out * size * s + Vector((0, 0, size * (-0.42 * s + 0.24 * s * s)))

            if size > 0.7:
                beam(along(0), along(0.75), 0.035, 0.035, "Bark", col=False)
            tufts = max(5, int(size * 13))
            for i in range(tufts):
                s = 0.12 + 0.88 * (i + rng.random()) / tufts
                spread = 0.34 * size * (1 - 0.75 * s) + 0.08
                c = along(s) + side * rng.uniform(-spread, spread) + Vector((0, 0, rng.uniform(-0.12, 0.05)))
                d1 = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.5, 0.3))).normalized() * rng.uniform(0.16, 0.30)
                d2 = d1.cross(Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))).normalized() * rng.uniform(0.06, 0.12)
                k = len(verts)
                verts += [c - d1, c + d2, c + d1, c - d2]
                faces.append((k, k + 1, k + 2, k + 3))
        z += 0.24 + 0.16 * (1 - t)
    emit(verts, faces, "Needles")


larch("LarchA", 4, 11.0)
larch("LarchB", 9, 14.5)
larch("LarchC", 15, 8.0)

# ---------------------------------------------------------------- Layout
places = []


def put(name, x, y, z=None, yaw=0.0):
    places.append({"module": name, "at": [round(x, 3), round(y, 3), round(ground(x, y) if z is None else z, 3)], "yaw": round(yaw, 2)})


def both(name, x, y, z=None, yaw=0.0):
    """One on the west side and its match, turned 180 degrees, on the east."""
    put(name, x, y, z, yaw)
    put(name, -x, -y, z, yaw + 180)


for name in ("Ground", "Backdrop", "GreatDish", "Bridge"):
    put(name, 0, 0, 0)
both("Station", -72, 0, PLATEAU_Z)
both("Gallery", -32.5, -36, 0)
both("BigAntenna", -67, -23, yaw=-35)
for x, y, yaw in ((-44, -13, 25), (-38, 9, -40), (-23.5, -19, 80), (-27, 19.5, 10)):
    both("Antenna", x, y, yaw=yaw)
for x, y, yaw in ((-9.5, 4.0, 150), (-6.5, -9.0, 35), (-13.2, -3.5, 5)):
    both("Panel", x, y, dish_height(math.hypot(x, y)), yaw)
for x, y, yaw in ((-55.5, 5.2, 12), (-54.0, 6.6, 70), (-59.8, -10.5, 95), (-20.6, 8.5, 60), (-61, 31, 20)):
    both("Crate", x, y, yaw=yaw)
for x, y, name, yaw in ((-31, -5, "BoulderB", 20), (-49.5, -22, "BoulderB", 130), (-33, -25.5, "BoulderA", 70), (-14, 23.2, "BoulderA", 10),
                        (-46, 17, "BoulderB", 75), (-24.5, 2.8, "BoulderC", 40), (-52, 34, "BoulderA", 200), (-38, 36.5, "BoulderB", 15),
                        (-23, 31.5, "BoulderA", 80), (-29.5, 41, "BoulderC", 0), (-6, 38, "BoulderB", 100), (-10, -34, "BoulderB", 50),
                        (-70, 33, "BoulderB", 5), (-57, -42, "BoulderB", 60), (-13.2, 25.8, "BoulderB", 30), (-9.0, 26.0, "BoulderA", 120)):
    both(name, x, y, ground(x, y) - 0.15, yaw)
for x, y, yaw in ((-45.5, 30.5, 10), (-32, 30.2, -8), (-17.5, 36, 160), (-37.5, -20, 25), (-14.5, -26.5, 100), (-50, -3.5, 90)):
    both("Outcrop", x, y, ground(x, y), yaw)
# Columns face the bench, whole banks end to end, then the valley's cliffs with gaps between.
for i in range(8):
    both("ColumnsA" if i % 2 else "ColumnsB", -57.5 + i * 5.6, 25.3, 0 if i else 0.4, (-2, 1.5, 0, 2, -1)[i % 5])
rng = random.Random(6)
for side in (1, -1):
    x = -84.0
    while x < 0:
        y = side * 44.0
        while edge_distance(x, y) < 0.3:
            y += side * 0.25
        base = ground(x, y - side * 1.0)
        both(rng.choice(("CliffA", "CliffB")), x, y, base - 0.5, (0 if side > 0 else 180) + rng.uniform(-7, 7))
        x += rng.uniform(9.0, 14.5)
for y in (-36, -24, -12, 1, 13, 26, 38):
    x = -86.0
    while edge_distance(x, y) < 0.3:
        x -= 0.25
    both("CliffB", x, y, ground(x + 1.0, y) - 3.0, 90 + rng.uniform(-7, 7))

for x, y, name in ((-41, -28, "LarchA"), (-56, 16.5, "LarchB"), (-19, 21.5, "LarchC"), (-48, 40.5, "LarchA"), (-12.5, 42, "LarchB"), (-24, -42.5, "LarchA"),
                   (-61.5, -32, "LarchB"), (-76, 38, "LarchC"), (-79, -34, "LarchA"), (-29, -14, "LarchC")):
    both(name, x, y, yaw=(x * 37) % 360)
spots = []
while len(spots) < 85:  # The woods above the cliffs.
    x, y = rng.uniform(-125, 0), rng.uniform(-95, 95)
    d = float(edge_distance(x, y))
    if 7 < d < 45 and rng.random() < 1.15 - d / 45 and all(math.hypot(x - a, y - b) > 3.2 for a, b in spots):
        spots.append((x, y))
        z = ground(x, y) - (0.3 if abs(x) < NEAR_X and abs(y) < NEAR_Y else 1.5)
        both(rng.choice(("LarchA", "LarchB", "LarchB", "LarchC")), x, y, z, rng.uniform(0, 360))


# ---------------------------------------------------------------- What grows where
def track(x, y):
    """The worn track: from each station down to the dish's rim, round it, and along to the gallery. 1 on it, 0 off it."""
    def one(x, y):
        centre = 4.5 * np.sin((x + 62) / 41 * math.pi) * (x > -62) * (x < -21)
        road = (1 - smooth(1.3, 2.4, np.abs(y - centre))) * smooth(-68, -64, x) * (1 - smooth(-20, -18, x))
        u = np.clip((x + 53) / 12, 0, 1)
        spur = (1 - smooth(0.8, 1.7, np.abs(y - (3 - 38 * u * u * (3 - 2 * u) - 1)))) * (x > -53.5) * (x < -41) * 0.8
        return np.maximum(road, spur)
    ring = 1 - smooth(1.0, 2.4, np.abs(np.hypot(x, y) - 21))
    return np.maximum(np.maximum(one(x, y), one(-x, -y)), ring)


def heather(x, y):
    return smooth(0.12, 0.42, even_noise(x, y, 9) + 0.35 * even_noise(x, y, 2.5)) * (1 - track(x, y))


def slope(x, y):
    return np.hypot(height(x + 0.4, y) - height(x - 0.4, y), height(x, y + 0.4) - height(x, y - 0.4)) / 0.8


module("Grass")  # Half the valley, placed twice. Below knee height.
gen = np.random.default_rng(8)
tuft = gen.uniform((-90, -52), (0, 52), (95000, 2))
gx, gy = tuft[:, 0], tuft[:, 1]
built = (np.hypot(gx, gy) < 20.2) | ((np.abs(gx + 72.7) < 8.4) & (np.abs(gy - 1.5) < 14.5)) | ((np.abs(gx + 32.5) < 16.4) & (np.abs(gy + 36) < 3.1)) \
    | ((np.abs(gx) < 1.6) & (np.abs(gy) < 29))
ok = ~built & (slope(gx, gy) < 0.75) & (edge_distance(gx, gy) < 0) & (gen.random(len(gx)) > track(gx, gy) * 1.3)
ok &= gen.random(len(gx)) < 0.55 + 0.45 * even_noise(gx, gy, 6)
tuft, tz, hea = tuft[ok], height(gx[ok], gy[ok]), heather(gx[ok], gy[ok])
print("FARFIELD: grass tufts", len(tuft))
for slot in ("Blades", "Heather"):
    verts, faces = [], []
    for (x, y), z, m in zip(tuft, tz, hea):
        if (m > 0.5) != (slot == "Heather"):
            continue
        for _ in range(4):
            a, w = gen.uniform(0, 6.283), gen.uniform(0.010, 0.019) * (1.8 if slot == "Heather" else 1)
            tall = gen.uniform(0.14, 0.34) * (0.8 if slot == "Heather" else 1)
            px, py = x + gen.uniform(-0.13, 0.13), y + gen.uniform(-0.13, 0.13)
            lx, ly = gen.uniform(-0.14, 0.14, 2)
            k = len(verts)
            verts += [(px - w * math.cos(a), py - w * math.sin(a), z - 0.05), (px + w * math.cos(a), py + w * math.sin(a), z - 0.05), (px + lx, py + ly, z + tall)]
            faces.append((k, k + 1, k + 2))
    emit(verts, faces, slot)
both("Grass", 0, 0, 0)

starts = [{"slot": 0, "at": [-75.5, 10.8, PLATEAU_Z], "yaw": 0}, {"slot": 1, "at": [75.5, -10.8, PLATEAU_Z], "yaw": 180}]
lights = [[s * x, s * y, z] for s in (1, -1) for x, y, z in ((-44.5, -36, 2.45), (-32.5, -36, 2.45), (-20.5, -36, 2.45), (-71, 4, 6.9), (-71, -4, 6.9))]


# ---------------------------------------------------------------- Textures
def tile_noise(rng, size, power, low=1):
    """Tileable noise, 0..1: random phases shaped by 1 / f^power, without the lowest frequencies."""
    fx = np.fft.fftfreq(size)[:, None] * size
    fy = np.fft.rfftfreq(size)[None, :] * size
    f = np.hypot(fx, fy)
    amp = np.where(f >= low, np.maximum(f, 1) ** -power, 0)
    field = np.fft.irfft2(amp * np.exp(2j * np.pi * rng.random(f.shape)), s=(size, size))
    field = (field - field.mean()) / field.std()
    return np.clip(field * 0.18 + 0.5, 0, 1)


def save(name, rgb):
    size = rgb.shape[0]
    image = bpy.data.images.new(name, size, size)
    image.colorspace_settings.name = "Non-Color"
    pixels = np.ones((size, size, 4), dtype=np.float32)
    pixels[..., :3] = np.clip(rgb, 0, 1)
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = os.path.join(OUT, f"{name}.png")
    image.file_format = "PNG"
    image.save()


def normal_map(field, strength):
    dy = (np.roll(field, -1, 0) - np.roll(field, 1, 0)) * strength
    dx = (np.roll(field, -1, 1) - np.roll(field, 1, 1)) * strength
    n = np.stack([-dx, -dy, np.ones_like(field)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5


def make_textures(size=1024):
    """Mask: R tone, G wear (cracks, lichen or rust), B roughness. Normal: OpenGL (+Y up)."""
    rng = np.random.default_rng(29)
    broad, fine, grain = tile_noise(rng, size, 1.7, 2), tile_noise(rng, size, 1.2, 8), tile_noise(rng, size, 0.4, 40)
    lichen = smooth(0.62, 0.72, 0.6 * tile_noise(rng, size, 1.5, 4) + 0.4 * tile_noise(rng, size, 0.8, 20))
    crack = smooth(0.985, 0.999, 1 - np.abs(2 * tile_noise(rng, size, 1.8, 3) - 1))
    save("T_Farfield_Stone_Mask", np.stack([0.25 + 0.45 * broad + 0.2 * fine + 0.12 * grain - 0.3 * crack, lichen, 0.4 + 0.4 * fine + 0.2 * grain], -1))
    save("T_Farfield_Stone_Normal", normal_map(0.7 * fine + 0.25 * grain - 0.8 * crack, 2.4))
    broad, fine, grain = tile_noise(rng, size, 1.6, 2), tile_noise(rng, size, 0.9, 16), tile_noise(rng, size, 0.3, 60)
    save("T_Farfield_Turf_Mask", np.stack([0.2 + 0.35 * broad + 0.35 * fine + 0.2 * grain, smooth(0.55, 0.7, broad), 0.5 + 0.4 * grain], -1))
    save("T_Farfield_Turf_Normal", normal_map(0.8 * fine + 0.4 * grain, 2.2))
    broad, fine, grain = tile_noise(rng, size, 1.8, 2), tile_noise(rng, size, 1.2, 6), tile_noise(rng, size, 0.4, 50)
    rust = smooth(0.66, 0.70, 0.55 * tile_noise(rng, size, 1.35, 5) + 0.45 * tile_noise(rng, size, 0.9, 14))
    streak = np.repeat(tile_noise(rng, size, 1.2, 4)[:1], size, 0)
    save("T_Farfield_Steel_Mask", np.stack([0.32 + 0.3 * broad + 0.15 * fine + 0.3 * streak, rust, 0.3 + 0.35 * fine + 0.3 * broad], -1))
    save("T_Farfield_Steel_Normal", normal_map(0.25 * fine + 0.05 * grain - 0.3 * rust, 2.0))
    # The ground's paint: R track, G heather, B how much light reaches it (dark at the foot of cliffs).
    axis = (np.arange(size) + 0.5) / size * 2 * SPLAT_HALF - SPLAT_HALF
    px, py = np.meshgrid(axis, axis)  # Row 0 is the bottom of the image: y = -SPLAT_HALF.
    here = height(px, py)
    around = sum(height(px + 3 * math.cos(a), py + 3 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)) / 8
    save("T_Farfield_Paint", np.stack([track(px, py) * (0.75 + 0.25 * value_noise(px, py, 1.5)), heather(px, py), 1 - 0.5 * smooth(0.3, 2.5, around - here)], -1))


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
make_textures()
meshes = {n: make_mesh(f"SM_Farfield_{n}", m.verts, m.faces, m.slots, m.smooth) for n, m in modules.items()}
collision = {n: make_mesh(f"SM_Farfield_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}


def export(path, items):
    """Each mesh once, at the origin."""
    objects = [bpy.data.objects.new(mesh.name, mesh) for mesh in items]
    for obj in objects:
        scene.collection.objects.link(obj)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_materials="EXPORT", export_image_format="NONE",
                              export_animations=False, export_cameras=False, export_lights=False)
    for obj in objects:
        bpy.data.objects.remove(obj)


export(os.path.join(OUT, "Farfield.glb"), meshes.values())
export(os.path.join(OUT, "Farfield_Collision.glb"), collision.values())
with open(os.path.join(OUT, "Farfield.json"), "w", newline="\n") as f:
    json.dump({"surfaces": SURFACES, "splat_half": SPLAT_HALF, "starts": starts, "lights": lights, "modules": sorted(modules), "collision": sorted(collision),
               "places": places}, f, indent=1)

for i, p in enumerate(places):
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Farfield.blend"), compress=True)

triangles = {n: sum(len(f) - 2 for f in m.faces) for n, m in modules.items()}
print("FARFIELD:", len(places), "placed,", sum(triangles[p["module"]] for p in places), "triangles;", triangles)
for x, y in ((-46.5, 0), (-60.5, -28), (-22, 24), (-6, 38), (0, 24)):
    print("FARFIELD: ground", (x, y), round(ground(x, y), 2))
