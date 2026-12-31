"""Model the Farfield map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_farfield.py [-- --no-textures]

Writes to etc/art/farfield: Farfield.glb (one mesh per module), Farfield_Collision.glb (plain versions for collision),
Farfield.json (surface colours, placements and starts), Farfield_Plants.json (where each clump of grass goes), the textures and
Farfield.blend (to look at; edits there are lost on the next run). Then run scripts/editor/create_farfield_map.py in the Unreal
editor. The shapes are in map_parts.py and rock_parts.py. PROPS are only placed here: the scripts in props/ model them, and have to
run first.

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
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_parts import *
from rock_parts import basalt_column, blur, stone

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "farfield")
os.makedirs(OUT, exist_ok=True)

NEAR_X, NEAR_Y = 108, 72  # Half size of the detailed ground; the backdrop carries on past it.
PLATEAU_Z, BENCH_Z = 4.0, 7.0
DISH_R, DISH_DEPTH, RIM_Z = 18.0, 4.0, 0.5
DECK_Z = 3.4
SPLAT_HALF = 128.0  # The ground's paint texture covers this square.

# Slot: colour, metallic, roughness, texture set, glow. Concrete is cast flat, Board against planks. No texture: leaves.
SURFACES = {
    "Ground": ((0.20, 0.15, 0.06), 0.0, 0.9, "Turf", 0),
    "Basalt": ((0.085, 0.085, 0.095), 0.0, 0.75, "Basalt", 0),
    "Concrete": ((0.30, 0.285, 0.255), 0.0, 0.8, "Concrete", 0),
    "ConcreteDark": ((0.15, 0.148, 0.14), 0.0, 0.72, "Concrete", 0),
    "Board": ((0.30, 0.285, 0.255), 0.0, 0.85, "Board", 0),
    "PanelWhite": ((0.56, 0.555, 0.52), 0.1, 0.5, "Steel", 0),
    "PanelGrey": ((0.25, 0.27, 0.28), 0.2, 0.5, "Steel", 0),
    "SteelDark": ((0.07, 0.075, 0.08), 0.6, 0.5, "Steel", 0),
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel", 0),
    "SignalOrange": ((0.62, 0.13, 0.02), 0.1, 0.5, "Steel", 0),
    "Black": ((0.012, 0.013, 0.014), 0.0, 0.7, "Concrete", 0),
    "Marking": ((0.58, 0.57, 0.51), 0.0, 0.7, "Concrete", 0),
    "LampWarm": ((1.0, 0.72, 0.42), 0.0, 0.5, None, 10),
    "Pebble": ((0.16, 0.15, 0.14), 0.0, 0.8, "Basalt", 0),
    "Bark": ((0.10, 0.068, 0.045), 0.0, 0.9, "Wood", 0),
    "Needles": ((0.50, 0.25, 0.04), 0.0, 0.8, "Leaf", 0),
    "Blades": ((0.30, 0.215, 0.085), 0.0, 0.8, "Leaf", 0),
    "Stems": ((0.10, 0.085, 0.04), 0.0, 0.8, "Leaf", 0),
    "Heather": ((0.23, 0.085, 0.17), 0.0, 0.8, "Leaf", 0),
}
SLOTS[:] = list(SURFACES)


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


# ---------------------------------------------------------------- Ground
def cells(gx, gy):
    """Two triangles per cell of a grid, whose diagonals run one way and then the other."""
    n = gx.shape[1]
    i, j = np.meshgrid(np.arange(gx.shape[0] - 1), np.arange(n - 1), indexing="ij")
    a, b, c, d = i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1
    even = ((i + j) % 2 == 1)[..., None, None]
    return np.where(even, np.stack([np.stack([a, b, c], -1), np.stack([a, c, d], -1)], 2), np.stack([np.stack([a, b, d], -1), np.stack([b, c, d], -1)], 2))


module("Solid")  # What the ground collides with: a point every metre. Its mesh is there for the engine, but never drawn.
gx, gy = np.meshgrid(np.arange(-NEAR_X, NEAR_X + 1), np.arange(-NEAR_Y, NEAR_Y + 1), indexing="ij")
COARSE = height(gx, gy)
collide(np.stack([gx, gy, COARSE], -1).reshape(-1, 3).tolist(), cells(gx, gy).reshape(-1, 3).tolist())
# Nobody can climb out: walls along the cliff tops, where they only meet shots already past the edge.
for s in (1, -1):
    box(-104, 104, min(s * 60, s * 61), max(s * 60, s * 61), 0, 45, "Ground", show=False)
    box(min(s * 100, s * 101), max(s * 100, s * 101), -61, 61, 0, 45, "Ground", show=False)


def floor_z(x, y):
    """How high the ground one walks on is: on the triangles above, not the curve they follow."""
    x, y = np.asarray(x, dtype=float) + NEAR_X, np.asarray(y, dtype=float) + NEAR_Y
    i, j = np.clip(np.floor(x).astype(int), 0, 2 * NEAR_X - 1), np.clip(np.floor(y).astype(int), 0, 2 * NEAR_Y - 1)
    u, v = x - i, y - j
    a, b, c, d = COARSE[i, j], COARSE[i + 1, j], COARSE[i + 1, j + 1], COARSE[i, j + 1]
    one_way = np.where(u > v, a + (b - a) * u + (c - b) * v, a + (d - a) * v + (c - d) * u)
    other = np.where(u + v < 1, a + (b - a) * u + (d - a) * v, c + (d - c) * (1 - u) + (b - c) * (1 - v))
    return np.where((i + j) % 2 == 1, one_way, other)


def mountain(x, y, step):
    """The land past the valley, on a grid with this step: layers of noise, each held back where the ones before it are steep. That
    leaves sharp, broken ridges over smoother slopes, as water does. The same as height near the valley, where trees stand on it."""
    d = edge_distance(x, y)
    total, slope_x, slope_y = np.zeros(x.shape), np.zeros(x.shape), np.zeros(x.shape)
    size, tall, turn = 210.0, 1.0, 0.0
    for layer in range(8):
        u, v = x * math.cos(turn) - y * math.sin(turn) + 37 * layer, x * math.sin(turn) + y * math.cos(turn) - 53 * layer
        n = value_noise(u, v, size)
        if layer in (1, 2, 3, 4):  # Creased along the ridges.
            n = 0.5 * n + 0.5 * (0.7 - 1.7 * np.abs(n))
        dx, dy = np.gradient(n * tall, step)
        slope_x, slope_y = slope_x + dx * 105, slope_y + dy * 105
        total = total + tall * n / (1 + 0.75 * (slope_x ** 2 + slope_y ** 2))
        size, tall, turn = size * 0.49, tall * 0.53, turn + 0.65
    hill = np.where(np.abs(x) > 88, 9.0, 12.5) + 0.42 * np.clip(d - 4, 0, 60) * (1 + 0.5 * even_noise(x, y, 22))
    peaks = hill + smooth(45, 300, d) * (112 + 145 * total) + smooth(50, 110, d) * 14 * total
    return height(x, y) * (1 - smooth(50, 120, d)) + peaks * smooth(50, 120, d)


def slope_normals(x, y, step=0.35):
    n = np.stack([height(x - step, y) - height(x + step, y), height(x, y - step) - height(x, y + step), np.full(np.shape(x), 2 * step)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


SOLID = (np.stack([gx, gy, COARSE], -1).reshape(-1, 3), cells(gx, gy).reshape(-1, 3))
TERRAIN = {}  # Drawn at the end, in pieces no bigger than the engine lights well.
fine_x, fine_y = np.meshgrid(np.arange(-NEAR_X, NEAR_X + 0.01, 0.5), np.arange(-NEAR_Y, NEAR_Y + 0.01, 0.5), indexing="ij")
fine_z = floor_z(np.minimum(fine_x, NEAR_X - 1e-6), np.minimum(fine_y, NEAR_Y - 1e-6))
fine_n = slope_normals(fine_x, fine_y)
half_i, half_j = np.meshgrid(np.arange(fine_x.shape[0] - 1) // 2, np.arange(fine_x.shape[1] - 1) // 2, indexing="ij")


def terrain(name, x, y, z, normal, way, bulge=0.0):
    """A piece of ground. bulge: how far each point juts out (1) or lies in a gully (-1). way: which cells have the diagonal from their first corner."""
    n = x.shape[1]
    i, j = np.meshgrid(np.arange(x.shape[0] - 1), np.arange(n - 1), indexing="ij")
    a, b, c, d = i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1
    faces = np.where(way[..., None, None], np.stack([np.stack([a, b, c], -1), np.stack([a, c, d], -1)], 2), np.stack([np.stack([a, b, d], -1), np.stack([b, c, d], -1)], 2))
    TERRAIN[name] = (np.stack([x, y, z], -1).reshape(-1, 3), faces.reshape(-1, 3), normal.reshape(-1, 3), np.broadcast_to(bulge, x.shape).ravel())


GROUND, FAR = [], []
for p in range(6):
    for q in range(4):
        part = (slice(p * 72, p * 72 + 73), slice(q * 72, q * 72 + 73))
        inner = (slice(p * 72, p * 72 + 72), slice(q * 72, q * 72 + 72))
        name = f"Ground{p}{q}"
        terrain(name, fine_x[part], fine_y[part], fine_z[part], fine_n[part], ((half_i + half_j) % 2 == 1)[inner])
        GROUND.append(name)
FINE = 2.8
far_x, far_y = np.meshgrid(np.arange(-560, 560.1, FINE), np.arange(-560, 560.1, FINE), indexing="ij")
far_z = mountain(far_x, far_y, FINE)
far_dx, far_dy = np.gradient(far_z, FINE)
far_n = np.stack([-far_dx, -far_dy, np.ones_like(far_z)], -1)
far_n /= np.linalg.norm(far_n, axis=-1, keepdims=True)
far_bulge = np.clip((far_z - blur(far_z, 3)) / 3.5 + (far_z - blur(far_z, 9)) / 12, -1, 1)
far_z = far_z - np.where((np.abs(far_x) < NEAR_X - 3) & (np.abs(far_y) < NEAR_Y - 3), 3.0, 0.0)
for p in range(8):
    for q in range(8):
        part = (slice(p * 50, p * 50 + 51), slice(q * 50, q * 50 + 51))
        x, y, z = far_x[part], far_y[part], far_z[part]
        if np.abs(x).max() < NEAR_X and np.abs(y).max() < NEAR_Y:
            continue
        down = np.abs(z[:-1, :-1] - z[1:, 1:]) < np.abs(z[1:, :-1] - z[:-1, 1:])  # Along the ridges rather than across them.
        terrain(f"Far{p}{q}", x, y, z, far_n[part], down, far_bulge[part])
        FAR.append(f"Far{p}{q}")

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
        full = [Vector(p) for p in (full if i else full[:3])]
        collide(full, [tuple(range(len(full)))])
        emit([p - UP * 0.2 for p in full], [tuple(range(len(full)))], "Black")
        gone = (i, j) in missing or (i, (j + SECTORS // 2) % SECTORS) in missing
        if i and gone:  # The frame the panel lay on.
            for k in range(1, 4):
                t = k / 4
                beam(full[0].lerp(full[1], t) - UP * 0.05, full[3].lerp(full[2], t) - UP * 0.05, 0.09, 0.07, "SteelDark", 0.01, col=False)
            for t in (0.03, 0.5, 0.97):
                beam(full[0].lerp(full[3], t) - UP * 0.1, full[1].lerp(full[2], t) - UP * 0.1, 0.07, 0.14, "PanelGrey", 0.01, col=False)
        if gone:
            continue
        slot = "PanelGrey" if (i * 7 + (j % (SECTORS // 2)) * 5) % 9 == 0 else "PanelWhite"
        mid = sum(full, Vector()) / len(full)
        top = [p + (mid - p).normalized() * 0.03 for p in full]
        lip = [p + (mid - p).normalized() * 0.045 for p in full]
        n = len(top)
        emit(lip + [p - UP * 0.012 for p in top] + [p - UP * 0.09 for p in top],
             [tuple(range(n))] + [(k, n + k, n + (k + 1) % n, (k + 1) % n) for k in range(n)] + [(n + k, 2 * n + k, 2 * n + (k + 1) % n, n + (k + 1) % n) for k in range(n)],
             slot, None, [0] + [1] * n + [0] * n)
        if i:  # Rivets along its edges.
            normal = (full[1] - full[0]).cross(full[2] - full[0]).normalized()
            for a, b, count in ((0, 1, 5), (3, 2, 5), (0, 3, i + 1), (1, 2, i + 2)):
                for k in range(count):
                    p = full[a].lerp(full[b], (k + 0.5) / count)
                    lathe(p + (mid - p).normalized() * 0.12, normal, [(0, 0.016), (0.004, 0.013), (0.006, 0.004)], "SteelBare", 6, caps=(False, True))
profile = [(DISH_R - 0.5, -0.8), (DISH_R - 0.5, RIM_Z + 0.05), (DISH_R + 1.3, RIM_Z + 0.05), (DISH_R + 1.9, -0.8)]
verts = [(r * math.cos(2 * math.pi * j / 80), r * math.sin(2 * math.pi * j / 80), z) for j in range(80) for r, z in profile]
faces = [(4 * j + k, 4 * j + k + 1, 4 * ((j + 1) % 80) + k + 1, 4 * ((j + 1) % 80) + k) for j in range(80) for k in range(3)]
collide(verts, [tuple(reversed(f)) for f in faces])  # Inside out, so it has never stopped anything: the ground under it does.
FLUSH = 0.365  # So the rim is drawn just over that ground, where people walk.
pours((0, 0), DISH_R + 0.1, DISH_R + 1.25, 0, 360, -0.3, FLUSH, "Concrete", 20, 0.03)
pours((0, 0), DISH_R - 0.03, DISH_R + 0.11, 4.5, 364.5, -0.2, RIM_Z + 0.02, "SteelDark", 40, 0.015)
for k in range(40):  # Anchors, and a peg that numbers every fifth panel.
    a = 9 * k + 4.5
    turn = rot(a)
    solid(turn @ Matrix.Translation((DISH_R + 0.26, 0, FLUSH + 0.01)), (0.3, 0.34, 0.02), "SteelDark", 0.005, col=False)
    solid(turn @ Matrix.Translation((DISH_R + 0.13, 0, FLUSH + 0.06)), (0.05, 0.05, 0.12), "SteelDark", 0.005, col=False)
    for u in (-0.11, 0.11):
        bolt(turn @ Vector((DISH_R + 0.32, u, FLUSH + 0.02)), UP, 0.02)
    if k % 5 == 0:
        text(str(k // 5 * 45).zfill(3), 0.3, rot(a) @ Matrix.Translation((DISH_R + 0.85, 0, FLUSH + 0.001)) @ Matrix.Rotation(math.radians(90), 4, "Z"), "Marking", 0.002)
curved((0, 0), DISH_R + 0.52, DISH_R + 0.62, 0, 360, FLUSH - 0.05, FLUSH + 0.004, "SteelDark", 0.003)  # A cable duct's lid.

module("Bridge")
for s in (1, -1):
    tread((0, s * 31.0, -0.75), (0, s * 19.5, DECK_Z), 2.6, "Concrete", 0.3)  # Its foot runs into the ground.
    for x in (-1.6, 1.6):  # Piers on the rim.
        box(x - 0.35, x + 0.35, s * 19 - 0.5, s * 19 + 0.5, -0.8, DECK_Z - 0.2, "Concrete", show=False)
        box(x - 0.35, x + 0.35, s * 19 - 0.5, s * 19 + 0.5, -0.8, DECK_Z - 0.55, "Board", 0.04, col=False)
        box(x - 0.42, x + 0.42, s * 19 - 0.57, s * 19 + 0.57, DECK_Z - 0.55, DECK_Z - 0.24, "Concrete", 0.04, col=False)
        box(x - 0.46, x + 0.46, s * 19 - 0.62, s * 19 + 0.62, -0.5, 0.45, "Concrete", 0.05, col=False)
        box(x - 0.2, x + 0.2, s * 19 - 0.25, s * 19 + 0.25, DECK_Z - 0.25, DECK_Z - 0.17, "Black", 0.01, col=False)
    for x in (-1.35, 1.35):
        railing((x, s * 2.6, DECK_Z), (x, s * 19.4, DECK_Z), "SignalOrange")
        out = 1 if x > 0 else -1
        for i in range(8):  # The truss under the deck, with a plate at every joint.
            y0, y1 = 19 - i * 2.375, 19 - (i + 1) * 2.375
            z0, z1 = (DECK_Z - 0.35, DECK_Z - 1.5) if i % 2 == 0 else (DECK_Z - 1.5, DECK_Z - 0.35)
            beam((x, s * y0, z0), (x, s * y1, z1), 0.1, 0.1, "PanelGrey", show=False)
            girder((x, s * y0, z0), (x, s * y1, z1), 0.12, "PanelGrey", col=False)
            for y, z in ((y0, z0),) + (((y1, z1),) if i == 7 else ()):
                tall = 0.34 if z < DECK_Z - 1 else 0.26
                box(x - 0.075, x + 0.075, s * y - 0.24, s * y + 0.24, z - tall / 2, z + tall / 2, "PanelGrey", 0.012, col=False)
                for u in (-0.17, 0, 0.17):
                    for w in (-0.07, 0.07):
                        bolt((x + out * 0.075, s * y + u, z + w), (out, 0, 0), 0.016)
        beam((x, s * 16.6, DECK_Z - 1.5), (x, 0, DECK_Z - 1.5), 0.14, 0.14, "PanelGrey", show=False)
        girder((x, s * 16.8, DECK_Z - 1.5), (x, 0, DECK_Z - 1.5), 0.17, "PanelGrey", col=False)
        girder((x, s * 19.4, DECK_Z - 0.3), (x, 0, DECK_Z - 0.3), 0.2, "PanelGrey", col=False)
        # Waist-high plates on the railings: cover on part of the bridge.
        y0, y1 = sorted((s * 8.0, s * 12.5))
        box(x - 0.03, x + 0.03, y0, y1, DECK_Z + 0.02, DECK_Z + 1.05, "PanelWhite", show=False)
        for k in range(3):
            a, b = y0 + (y1 - y0) * k / 3, y0 + (y1 - y0) * (k + 1) / 3
            box(x - 0.014, x + 0.014, a + 0.01, b - 0.01, DECK_Z + 0.03, DECK_Z + 1.04, "PanelWhite", 0.004, col=False)
            for y in (a + 0.05, b - 0.05):
                box(x - 0.03, x + 0.03, y - 0.03, y + 0.03, DECK_Z + 0.02, DECK_Z + 1.05, "PanelGrey", 0.006, col=False)
                for z in (0.15, 0.53, 0.9):
                    bolt((x - out * 0.03, y, DECK_Z + z), (-out, 0, 0), 0.012)
            for z in (0.06, 1.0):
                box(x - 0.028, x + 0.028, a + 0.02, b - 0.02, DECK_Z + z - 0.03, DECK_Z + z + 0.03, "PanelGrey", 0.006, col=False)
    for i in range(7):  # Cross-beams, and the deck's plates.
        y = 2.9 + 2.35 * i
        girder((-1.35, s * y, DECK_Z - 0.3), (1.35, s * y, DECK_Z - 0.3), 0.18, "PanelGrey", col=False)
        girder((-1.35, s * y, DECK_Z - 1.5), (1.35, s * y, DECK_Z - 1.5), 0.1, "PanelGrey", col=False)
    for i in range(12):
        a, b = 2.7 + 16.9 * i / 12, 2.7 + 16.9 * (i + 1) / 12
        for x0, x1 in ((-1.36, -0.005), (0.005, 1.36)):
            box(x0, x1, *sorted((s * (a + 0.004), s * (b - 0.004))), DECK_Z - 0.05, DECK_Z, "PanelGrey", 0.005, col=False)
            for x in (x0 + 0.08, x1 - 0.08):
                for y in (a + 0.09, b - 0.09):
                    lathe((x, s * y, DECK_Z), UP, [(0, 0.02), (0.004, 0.016), (0.006, 0.004)], "SteelBare", 8, caps=(False, True))
        for x in (-1.0, -0.6, -0.2, 0.2, 0.6, 1.0):  # Raised bars for grip.
            box(x - 0.11, x + 0.11, *sorted((s * (a + 0.35), s * (a + 0.42)))[0:2], DECK_Z - 0.01, DECK_Z + 0.008, "PanelGrey", 0.003, col=False)
            box(x - 0.11, x + 0.11, *sorted((s * (a + 0.95), s * (a + 1.02)))[0:2], DECK_Z - 0.01, DECK_Z + 0.008, "PanelGrey", 0.003, col=False)
    for x in (-1.42, 1.42):
        box(x - 0.02, x + 0.02, *sorted((s * 2.6, s * 19.6)), DECK_Z - 0.2, DECK_Z + 0.1, "PanelGrey", 0.006, col=False)
    sweep([(0.9, s * 19.3, DECK_Z - 0.42), (0.9, s * 14, DECK_Z - 0.5), (0.9, s * 9, DECK_Z - 0.46), (0.9, s * 2.4, DECK_Z - 0.44)], 0.045, "Black")  # Cables to the receiver.
    sweep([(0.78, s * 19.3, DECK_Z - 0.42), (0.78, s * 13, DECK_Z - 0.48), (0.78, s * 7, DECK_Z - 0.5), (0.78, s * 2.4, DECK_Z - 0.44)], 0.03, "SignalOrange")
box(-1.4, 1.4, -19.6, 19.6, DECK_Z - 0.2, DECK_Z, "PanelGrey", show=False)
# The cabin: open to the bridge at both ends, with windows east and west.
C, T = 2.3, 0.15
box(-C - 0.1, C + 0.1, -2.7, 2.7, DECK_Z - 0.35, DECK_Z + 0.02, "SteelDark", 0.03)
for i in range(4):
    for j in range(4):
        box(-C + 1.15 * i + 0.004, -C + 1.15 * (i + 1) - 0.004, -2.68 + 1.34 * j + 0.004, -2.68 + 1.34 * (j + 1) - 0.004, DECK_Z - 0.01, DECK_Z + 0.026, "SteelDark", 0.004, col=False)
box(-C - 0.3, C + 0.3, -2.9, 2.9, DECK_Z + 2.7, DECK_Z + 2.95, "SignalOrange", show=False)
box(-C - 0.3, C + 0.3, -2.9, 2.9, DECK_Z + 2.76, DECK_Z + 2.92, "SignalOrange", 0.03, col=False)
box(-C - 0.2, C + 0.2, -2.8, 2.8, DECK_Z + 2.69, DECK_Z + 2.78, "PanelGrey", 0.01, col=False)
for i in range(8):  # Its standing seams.
    x = -C - 0.12 + 4.84 * i / 7
    box(x - 0.018, x + 0.018, -2.86, 2.86, DECK_Z + 2.9, DECK_Z + 2.965, "SignalOrange", 0.006, col=False)
for s in (1, -1):
    x = sorted((s * C, s * (C - T)))
    box(*x, -2.6, 2.6, DECK_Z, DECK_Z + 1.05, "PanelWhite", show=False)
    box(*x, -2.6, 2.6, DECK_Z + 2.05, DECK_Z + 2.7, "PanelWhite", show=False)
    for i in range(4):  # Sheets, with a gap between each.
        a, b = -2.6 + 1.3 * i + 0.005, -2.6 + 1.3 * (i + 1) - 0.005
        box(*x, a, b, DECK_Z + 0.02, DECK_Z + 1.05, "PanelWhite", 0.012, col=False)
        box(*x, a, b, DECK_Z + 2.05, DECK_Z + 2.7, "PanelWhite", 0.012, col=False)
        for y in (a + 0.07, b - 0.07):
            for z in (0.12, 0.55, 2.2, 2.6):
                lathe((s * C, y, DECK_Z + z), (s, 0, 0), [(0, 0.014), (0.004, 0.012), (0.006, 0.003)], "SteelBare", 8, caps=(False, True))
    for y0, y1 in ((-2.6, -2.0), (-0.3, 0.3), (2.0, 2.6)):
        box(*x, y0, y1, DECK_Z + 1.05, DECK_Z + 2.05, "PanelWhite", 0.012)
    for y0, y1 in ((-2.0, -0.3), (0.3, 2.0)):  # Window frames, and a visor over each.
        for y in (y0, y1):
            box(s * (C - T / 2) - 0.1, s * (C - T / 2) + 0.1, y - 0.03, y + 0.03, DECK_Z + 1.03, DECK_Z + 2.07, "PanelGrey", 0.008, col=False)
        for z in (1.04, 2.06):
            box(s * (C - T / 2) - 0.1, s * (C - T / 2) + 0.1, y0 - 0.03, y1 + 0.03, DECK_Z + z - 0.03, DECK_Z + z + 0.03, "PanelGrey", 0.008, col=False)
        beam((s * (C + 0.1), y0 - 0.05, DECK_Z + 2.14), (s * (C + 0.1), y1 + 0.05, DECK_Z + 2.14), 0.22, 0.02, "PanelGrey", 0.004, col=False)
    for y in (-2.6, 2.45):
        box(*sorted((s * C, s * 0.75)), y, y + T, DECK_Z, DECK_Z + 2.7, "PanelWhite", 0.012)
        box(s * 0.75 - 0.03, s * 0.75 + 0.03, y - 0.02, y + T + 0.02, DECK_Z + 0.02, DECK_Z + 2.7, "PanelGrey", 0.01, col=False)
        end = 1 if y > 0 else -1
        for z in (0.02, 1.35, 2.6):
            box(*sorted((s * (C + 0.01), s * 0.78)), *sorted((end * 2.6, end * 2.615)), DECK_Z + z, DECK_Z + z + 0.07, "PanelGrey", 0.004, col=False)
    # What's left of the receivers, on the wall between the windows.
    box(*sorted((s * (C - T), s * (C - T - 0.09))), -0.26, 0.26, DECK_Z + 1.12, DECK_Z + 1.98, "PanelGrey", 0.01, col=False)
    for k in range(3):
        lathe((s * (C - T - 0.09), -0.14 + 0.14 * k, DECK_Z + 1.8), (-s, 0, 0), [(0, 0.055), (0.012, 0.055), (0.016, 0.045)], "SteelDark", 20)
        lathe((s * (C - T - 0.105), -0.14 + 0.14 * k, DECK_Z + 1.8), (-s, 0, 0), [(0, 0.043), (0.002, 0.043)], "Marking", 20)
        for z in (1.3, 1.45, 1.6):
            lathe((s * (C - T - 0.09), -0.14 + 0.14 * k, DECK_Z + z), (-s, 0, 0), [(0, 0.022), (0.02, 0.02), (0.022, 0.012)], "Black", 14)
    sweep([(s * (C - T - 0.03), 0.2, DECK_Z + 1.12), (s * (C - T - 0.03), 0.2, DECK_Z + 0.3), (s * (C - T - 0.03), 0.6, DECK_Z + 0.08), (s * (C - T - 0.03), 2.3, DECK_Z + 0.07)], 0.018, "Black")
bulkhead((0, 0, DECK_Z + 2.69), (0, 0, -1))
column((0, 0, DECK_Z - 0.35), (0, 0, DECK_Z - 2.1), 1.3, 0.75, None, 20)  # The receiver under it, and its horn.
lathe((0, 0, DECK_Z - 0.35), -UP, [(0, 1.3), (0.06, 1.33), (0.12, 1.33), (0.13, 1.27), (0.55, 1.14), (0.56, 1.18), (0.62, 1.18), (0.63, 1.12), (1.15, 0.97), (1.16, 1.01), (1.22, 1.01), (1.23, 0.95), (1.68, 0.8), (1.69, 0.86), (1.77, 0.86), (1.78, 0.6)],
      "PanelWhite", 64, edges=(1, 5, 9, 13))
for k in range(16):
    p = polar(1.0, 22.5 * k)
    bolt((p.x * 0.815, p.y * 0.815, DECK_Z - 2.12), -UP, 0.02)
column((0, 0, DECK_Z - 2.1), (0, 0, DECK_Z - 3.3), 0.35, 0.95, None, 20)
horn = [(0, 0.4)]
for k in range(8):
    r = 0.36 + 0.072 * k
    horn += [(0.05 + 0.14 * k, r), (0.12 + 0.14 * k, r + 0.036), (0.13 + 0.14 * k, r + 0.07), (0.17 + 0.14 * k, r + 0.07)]
lathe((0, 0, DECK_Z - 2.12), -UP, horn + [(1.18, 0.96), (1.18, 0.9), (0.6, 0.58), (0.1, 0.3)], "SignalOrange", 56, caps=(True, True), edges=(33,))
column((0, 0, DECK_Z + 2.95), (0, 0, DECK_Z + 9.5), 0.09, 0.04, "SteelDark", 8)
lathe((0, 0, DECK_Z + 2.92), UP, [(0, 0.24), (0.03, 0.24), (0.04, 0.14), (0.25, 0.1)], "SteelDark", 24)
for z, reach in ((5.6, 0.7), (7.0, 0.55), (8.3, 0.4)):
    for a in (0, 90):
        way = polar(1, a + z * 20)
        bar([Vector((0, 0, DECK_Z + z)) - way * reach, Vector((0, 0, DECK_Z + z)) + way * reach], 0.014, "SteelBare")
for k in range(3):  # Its stays.
    p = polar(2.2, 120 * k + 30)
    sweep([(p.x, p.y, DECK_Z + 2.93), (0, 0, DECK_Z + 7.4)], 0.009, "SteelDark", 6)

# ---------------------------------------------------------------- Station (origin at the plateau, facing +X)
module("Station")
W0, W1, D, H, TH = -6.0, 6.0, 7.0, 3.2, 0.4
box(W0 - 1, W1 + 1, -D - 1, D + 1, -1.5, 0.06, "ConcreteDark", show=False)
for i in range(4):
    for j in range(4):
        box(W0 - 1 + 3.5 * i, W0 - 1 + 3.5 * (i + 1), -D - 1 + 4 * j, -D - 1 + 4 * (j + 1), -1.5, 0.06, "ConcreteDark", 0.02, col=False)


def pour(x0, x1, y0, y1, z0, z1, step=2.4, slot="Board"):
    """A cast wall, drawn as pours that meet at the same places whatever is cut out of it."""
    box(x0, x1, y0, y1, z0, z1, slot, show=False)
    flat = x1 - x0 > y1 - y0
    a, b = (x0, x1) if flat else (y0, y1)
    marks = [a] + [m * step for m in range(math.ceil(a / step + 0.12), math.ceil(b / step - 0.12))] + [b]
    for p, q in zip(marks, marks[1:]):
        box(*((p, q, y0, y1) if flat else (x0, x1, p, q)), z0, z1, slot, 0.012, col=False)


pour(W0, W0 + TH, -D, D, 0, H)  # Back wall.
pour(W1 - TH, W1, -D, D, 0, 1.05)  # Front, with a long slit cut by posts.
pour(W1 - TH, W1, -D, D, 2.05, H)
for y0, y1 in ((-D, -5.2), (-2.0, -1.4), (1.4, 2.0), (5.2, D)):
    pour(W1 - TH, W1, y0, y1, 1.05, 2.05)
for y0, y1 in ((-5.2, -2.0), (-1.4, 1.4), (2.0, 5.2)):
    surround(W1 - TH / 2, TH / 2, y0, y1, 1.05, 2.05, False, "PanelGrey")
for s in (1, -1):  # Side walls, each with a door.
    y = sorted((s * D, s * (D - TH)))
    pour(W0, -1.0, *y, 0, H)
    pour(0.8, W1, *y, 0, H)
    pour(-1.0, 0.8, *y, 2.4, H)
    surround(s * (D - TH / 2), TH / 2, -1.0, 0.8, 0, 2.4, True, "SignalOrange")
    box(-1.15, 0.95, *sorted((s * D, s * (D + 0.12))), 2.4, 2.6, "SignalOrange", 0.015)
    bulkhead((1.5, s * D, 2.2), (0, s, 0))
    for z0, z1, out in ((0.06, 0.3, 0.05),):  # Plinth.
        coping(W0 - out, -1.06, *sorted((s * (D - 0.05), s * (D + out))), z0, z1, "ConcreteDark", 2.4)
        coping(0.86, W1 + out, *sorted((s * (D - 0.05), s * (D + out))), z0, z1, "ConcreteDark", 2.4)
coping(W1 - 0.05, W1 + 0.05, -D, D, 0.06, 0.3, "ConcreteDark", 2.4)
box(W0 - 0.3, W1 + 0.5, -D - 0.3, D + 0.3, H, H + 0.35, "Concrete", show=False)
ROOF = H + 0.35
for j in range(4):
    for i in range(3):
        box(W0 - 0.3 + 12.8 / 3 * i, W0 - 0.3 + 12.8 / 3 * (i + 1), -D - 0.3 + 3.65 * j, -D - 0.3 + 3.65 * (j + 1), H + 0.06, ROOF, "ConcreteDark", 0.015, col=False)
box(W0 - 0.28, W1 + 0.48, -D - 0.28, D + 0.28, H, H + 0.2, "Concrete", 0.03, col=False)
box(W0 - 0.31, W1 + 0.51, -D - 0.31, D + 0.31, H + 0.17, H + 0.23, "SteelDark", 0.01, col=False)  # A drip edge.
pour(W1 + 0.2, W1 + 0.5, -D - 0.3, D + 0.3, ROOF, ROOF + 0.95)  # Parapet.
coping(W1 + 0.16, W1 + 0.54, -D - 0.34, D + 0.34, ROOF + 0.88, ROOF + 0.965, "Concrete", 1.8)
for s in (1, -1):
    y = sorted((s * (D + 0.3), s * D))
    pour(-1.0, W1 + 0.5, *y, ROOF, ROOF + 0.95)
    coping(-1.04, W1 + 0.16, y[0] - 0.04, y[1] + 0.04, ROOF + 0.88, ROOF + 0.965, "Concrete", 1.8)
    for x in (-3.5, 3.4):  # Spouts through the roof's edge, and a pipe down from one.
        lathe((x, s * (D + 0.25), H + 0.1), (0, s, 0), [(0, 0.05), (0.2, 0.05), (0.2, 0.038), (0.05, 0.036)], "SteelDark", 16, caps=(False, True))
tread((W0 - 1.7, -D - 5.4, 0.0), (W0 - 1.7, 3.6, ROOF), 2.4, "Concrete", 0.3)  # Up the back to the roof.
box(W0 - 2.9, W0 - 0.2, 3.5, 6.2, ROOF - 0.3, ROOF, "Concrete", 0.03)
box(W0 - 2.9, W0 - 2.5, 5.6, 6.2, 0, ROOF - 0.3, "Board", 0.03)
for y in (-3.6, 0.4):  # Brackets that hold the ramp to the wall.
    z = ROOF * (y + D + 5.4) / 16.0 - 0.3
    beam((W0 - 2.8, y, z - 0.1), (W0, y, z - 0.1), 0.25, 0.2, "Concrete", 0.02, col=False)
    beam((W0 - 2.2, y, z - 0.2), (W0, y, max(0.3, z - 1.4)), 0.16, 0.16, "Concrete", 0.02, col=False)
railing((W0 - 2.8, -4.0, 2.05), (W0 - 2.8, 3.5, ROOF), "SignalOrange")
pour(W1 - TH, W1, D, D + 8.5, -1.5, 2.6)  # Screens the yard, where the spawn is.
box(W1 - TH - 0.1, W1 + 0.1, D + 0.3, D + 8.6, 2.6, 2.75, "ConcreteDark", show=False)
coping(W1 - TH - 0.1, W1 + 0.1, D + 0.3, D + 8.6, 2.6, 2.75, "ConcreteDark", 1.7)
for y in (D + 2.4, D + 4.8, D + 7.2):  # Its buttresses.
    block([(W1 - TH - 0.3, y - 0.14, 0), (W1 - TH, y - 0.14, 0), (W1 - TH, y + 0.14, 0), (W1 - TH - 0.3, y + 0.14, 0)],
          [(W1 - TH - 0.04, y - 0.14, 2.3), (W1 - TH, y - 0.14, 2.3), (W1 - TH, y + 0.14, 2.3), (W1 - TH - 0.04, y + 0.14, 2.3)], "Concrete", 0.02, col=False)
text("FARFIELD", 0.62, facing((W1 + 0.001, D + 4.4, 1.55), 180), "Marking", 0.002)
text("RADIO OBSERVATORY", 0.27, facing((W1 + 0.001, D + 4.4, 1.05), 180), "Marking", 0.002)
# The control desk: sloped panels round a bank of screens.
box(-1.6, 1.6, -0.9, 0.9, 0.06, 0.95, "PanelGrey", show=False)
box(-1.3, 1.3, -0.25, 0.25, 0.95, 1.7, "SteelDark", show=False)
box(-1.55, 1.55, -0.85, 0.85, 0.06, 0.16, "SteelDark", 0.01, col=False)
for i in range(4):
    a, b = -1.6 + 0.8 * i + 0.004, -1.6 + 0.8 * (i + 1) - 0.004
    box(a, b, -0.86, 0.86, 0.14, 0.72, "PanelGrey", 0.012, col=False)
    for s in (-1, 1):
        y0, y1 = (0.26, 0.9) if s > 0 else (-0.9, -0.26)
        z = lambda y: 0.95 - 0.2 * (abs(y) - 0.26) / 0.64
        block([(a, y0, 0.7), (b, y0, 0.7), (b, y1, 0.7), (a, y1, 0.7)], [(a, y0, z(y0)), (b, y0, z(y0)), (b, y1, z(y1)), (a, y1, z(y1))], "PanelWhite", 0.012, col=False)
        normal = Vector((0, s * 0.2, 0.64)).normalized()
        for row in range(4):  # Buttons, switches and dials.
            for k in range(6):
                y = s * (0.38 + 0.12 * row)
                p = Vector((a + 0.13 + 0.107 * k, y, z(y)))
                kind = (i * 7 + row * 3 + k * (2 if s > 0 else 1)) % 7
                if kind < 3:
                    lathe(p, normal, [(0, 0.022), (0.012, 0.02), (0.014, 0.012)], ("Black", "SignalOrange", "PanelGrey")[kind], 12, caps=(False, True))
                elif kind == 3:
                    lathe(p, normal, [(0, 0.012), (0.004, 0.012), (0.008, 0.004)], "LampWarm", 10, caps=(False, True))
                elif kind == 4:
                    lathe(p, normal, [(0, 0.035), (0.01, 0.034), (0.012, 0.018), (0.03, 0.016), (0.032, 0.01)], "Black", 18, caps=(False, True))
        for k in range(2):
            box(a + 0.08 + 0.34 * k, a + 0.38 + 0.34 * k, *sorted((s * 0.855, s * 0.872)), 0.2, 0.66, "PanelGrey", 0.006, col=False)
            box(a + 0.18 + 0.34 * k, a + 0.28 + 0.34 * k, *sorted((s * 0.87, s * 0.885)), 0.58, 0.6, "SteelBare", 0.003, col=False)
for i in range(3):
    a, b = -1.3 + 2.6 / 3 * i + 0.006, -1.3 + 2.6 / 3 * (i + 1) - 0.006
    box(a, b, -0.24, 0.24, 0.93, 1.7, "SteelDark", 0.03, col=False)
    for s in (-1, 1):
        box(a + 0.06, b - 0.06, *sorted((s * 0.235, s * 0.255)), 1.12, 1.62, "PanelGrey", 0.012, col=False)
        box(a + 0.1, b - 0.1, *sorted((s * 0.25, s * 0.258)), 1.16, 1.58, "Black", 0.004, col=False)
        for k in range(5):
            lathe((a + 0.12 + 0.13 * k, s * 0.24, 1.03), (0, s, 0), [(0, 0.018), (0.015, 0.016), (0.017, 0.01)], "SteelBare", 10, caps=(False, True))
for s in (1, -1):  # Racks of receivers and tape machines along the back.
    box(W0 + TH, W0 + TH + 0.8, *sorted((s * 2.5, s * 5.5)), 0.06, 2.1, "PanelGrey", show=False)
    X = W0 + TH + 0.8
    for i in range(4):
        a = 2.5 + 0.75 * i
        y = lambda t: s * (a + 0.75 * t)
        box(W0 + TH, X - 0.03, *sorted((y(0.006), y(0.994))), 0.06, 2.1, "PanelGrey", 0.012, col=False)
        for t in (0.03, 0.97):
            box(X - 0.05, X, *sorted((y(t - 0.025), y(t + 0.025))), 0.1, 2.08, "SteelDark", 0.005, col=False)
        if i % 2:  # Two reels over a row of switches.
            box(X - 0.04, X - 0.012, *sorted((y(0.06), y(0.94))), 0.95, 2.02, "PanelWhite", 0.008, col=False)
            for t in (0.28, 0.72):
                lathe((X - 0.014, y(t), 1.7), (1, 0, 0), [(0, 0.145), (0.012, 0.145), (0.014, 0.05), (0.03, 0.045), (0.032, 0.02)], "SteelBare", 32, edges=(0,))
                lathe((X - 0.004, y(t), 1.7), (1, 0, 0), [(0, 0.115), (0.004, 0.115)], "Black", 32)
            box(X - 0.02, X, *sorted((y(0.36), y(0.64))), 1.18, 1.34, "SteelDark", 0.006, col=False)
            low = 0.88
        else:
            low = 1.95
        z = 0.16
        while z < low - 0.12:  # Drawers of electronics.
            tall = (0.17, 0.26, 0.13, 0.22)[int(z * 10 + i) % 4]
            if z + tall > low:
                break
            box(X - 0.04, X - 0.012, *sorted((y(0.06), y(0.94))), z + 0.004, z + tall - 0.004, ("PanelWhite", "PanelGrey", "SteelDark")[int(z * 13 + i * 2) % 3], 0.006, col=False)
            for t in (0.13, 0.87):
                sweep([(X - 0.014, y(t), z + 0.04), (X + 0.012, y(t), z + 0.045), (X + 0.012, y(t), z + tall - 0.045), (X - 0.014, y(t), z + tall - 0.04)], 0.005, "SteelBare")
            for k in range(4):
                lathe((X - 0.012, y(0.27 + 0.15 * k), z + tall / 2), (1, 0, 0), [(0, 0.017), (0.012, 0.015), (0.014, 0.008)], ("Black", "LampWarm", "Black", "SignalOrange")[(k + int(z * 9)) % 4], 10, caps=(False, True))
            z += tall
for y in (-4, 4):
    bulkhead((1.0, y, H), -UP)
for x in (-3.0, 0.2, 3.4):  # Ribs under the roof, and a tray of cables.
    box(x - 0.12, x + 0.12, -D + TH, D - TH, H - 0.16, H + 0.02, "Board", 0.015, col=False)
box(-4.35, -3.95, -D + TH, D - TH, H - 0.27, H - 0.255, "SteelBare", 0.003, col=False)
for x in (-4.35, -3.95):
    box(x - 0.006, x + 0.006, -D + TH, D - TH, H - 0.27, H - 0.2, "SteelBare", 0.002, col=False)
for i in range(7):
    y = -6 + 2 * i
    for x in (-4.35, -3.95):
        bar([(x, y, H - 0.26), (x, y, H)], 0.007, "SteelBare")
for k in range(5):
    sweep([(-4.29 + 0.07 * k, -D + TH, H - 0.235)] + [(-4.29 + 0.07 * k + random.Random(k * 31 + i).uniform(-0.012, 0.012), -6 + 1.5 * i, H - 0.235) for i in range(9)] + [(-4.29 + 0.07 * k, D - TH, H - 0.235)],
          0.022, ("Black", "Black", "SignalOrange", "Black", "PanelGrey")[k], 8)
# The radome: panels whose seams stand a little proud, on a bolted ring.
RADOME = 2.9
column((-2.4, 0, ROOF), (-2.4, 0, ROOF + 0.7), 2.3, 2.3, None, 24)
curved((-2.4, 0), 1.9, 2.3, 0, 360, ROOF, ROOF + 0.62, "PanelGrey", 0.02, 4)
curved((-2.4, 0), 1.9, 2.38, 0, 360, ROOF + 0.58, ROOF + 0.7, "PanelGrey", 0.015, 4)
curved((-2.4, 0), 2.2, 2.42, 0, 360, ROOF, ROOF + 0.08, "ConcreteDark", 0.02, 4)
for k in range(24):
    p = polar(2.3, 15 * k, (-2.4, 0))
    solid(rot(15 * k, (p.x, p.y, ROOF + 0.33)), (0.05, 0.05, 0.5), "PanelGrey", 0.01, col=False)
    q = polar(2.3, 15 * k + 7.5, (-2.4, 0), ROOF + 0.7)
    bolt(q, UP, 0.02)
RAD_CENTER = Vector((-2.4, 0, ROOF + 0.7 + 1.75))
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=RADOME)
ico = bpy.context.object
bm_verts = [v.co.copy() for v in ico.data.vertices]
bm_faces = [tuple(p.vertices) for p in ico.data.polygons]
bpy.data.objects.remove(ico)
seated = [Vector((v.x, v.y, max(v.z, -1.75))) + RAD_CENTER for v in bm_verts]
collide(seated, bm_faces)
for f in bm_faces:  # Flat, as a radome's panels are.
    if sum(seated[k].z for k in f) / 3 > RAD_CENTER.z - 1.74:
        emit([seated[k] for k in f], [(0, 1, 2)], "PanelWhite")
for a, b in {tuple(sorted((f[k], f[(k + 1) % 3]))) for f in bm_faces for k in range(3)}:
    p, q = seated[a], seated[b]
    if max(p.z, q.z) > RAD_CENTER.z - 1.74:
        out = ((p + q) / 2 - RAD_CENTER).normalized()
        x = (q - p).normalized()
        matrix = Matrix((x, out.cross(x), out)).transposed().to_4x4()
        matrix.translation = (p + q) / 2
        solid(matrix, ((q - p).length, 0.045, 0.022), "PanelWhite", 0.006, col=False, vary=False)
column((4.6, -5.8, ROOF), (4.6, -5.8, ROOF + 6), 0.07, 0.03, "SteelDark", 8)
lathe((4.6, -5.8, ROOF), UP, [(0, 0.2), (0.025, 0.2), (0.035, 0.11), (0.2, 0.08)], "SteelDark", 24)
for z in (3.2, 4.4, 5.4):
    way = polar(0.5, z * 50)
    bar([Vector((4.6, -5.8, ROOF + z)) - way, Vector((4.6, -5.8, ROOF + z)) + way], 0.012, "SteelBare")
for k in range(3):
    p = polar(1.3, 120 * k + 10, (4.6, -5.8), ROOF)
    sweep([p, (4.6, -5.8, ROOF + 4.0)], 0.007, "SteelDark", 6)
    lathe(p, UP, [(0, 0.05), (0.02, 0.05), (0.03, 0.02)], "SteelDark", 12)

# ---------------------------------------------------------------- Gallery (along +X, valley side +Y)
module("Gallery")
GL, GW, GH = 16.0, 2.4, 2.7  # Half length, half width, height.
box(-GL, GL, -GW, GW, -1.0, 0.06, "ConcreteDark", show=False)
for i in range(10):
    box(-GL + 3.2 * i, -GL + 3.2 * (i + 1), -GW, GW, -1.0, 0.06, "ConcreteDark", 0.02, col=False)
pour(-GL, GL, -GW, -GW + 0.4, 0, GH, 3.2)
box(-GL - 0.4, GL + 0.4, -GW - 0.2, GW + 0.7, GH, GH + 0.35, "Concrete", show=False)
for i in range(6):
    a, b = -GL - 0.4 + 32.8 / 6 * i, -GL - 0.4 + 32.8 / 6 * (i + 1)
    box(a, b, -GW - 0.2, GW + 0.7, GH, GH + 0.35, "Concrete", 0.035, col=False)
box(-GL - 0.41, GL + 0.41, GW + 0.62, GW + 0.72, GH - 0.03, GH + 0.05, "Concrete", 0.015, col=False)  # A drip under its edge.
edges = [-GL]
for c in (-13, -9.5, -6, 6, 9.5, 13):
    edges += [c - 1.2, c + 1.2]
    pour(c - 1.2, c + 1.2, GW - 0.35, GW, 0, 1.0, 9)
    pour(c - 1.2, c + 1.2, GW - 0.35, GW, 2.0, GH, 9)
    surround(GW - 0.175, 0.175, c - 1.2, c + 1.2, 1.0, 2.0, True, "PanelGrey")
edges.append(GL)
for a, b in zip(edges[::2], edges[1::2]):
    if a < 0 < b:  # The door half-way.
        pour(a, -1.3, GW - 0.35, GW, 0, GH, 9)
        pour(1.3, b, GW - 0.35, GW, 0, GH, 9)
        for x in (-1.3, 1.3):
            box(x - 0.04, x + 0.04, GW - 0.39, GW + 0.04, 0.06, GH, "SignalOrange", 0.012, col=False)
    else:
        pour(a, b, GW - 0.35, GW, 0, GH, 9)
for x in range(-14, 15, 4):
    if abs(x) > 1.5:
        beam((x, GW + 0.55, 0), (x, GW + 0.15, GH), 0.35, 0.3, "Concrete", 0.03)
        box(x - 0.24, x + 0.24, GW + 0.3, GW + 0.82, -0.3, 0.12, "Concrete", 0.03, col=False)
for x in (-GL, GL):  # Steel round its open ends.
    for y in (-GW + 0.4, GW - 0.35):
        box(x - 0.05, x + 0.05, y - 0.04, y + 0.04, 0.06, GH, "PanelGrey", 0.01, col=False)
    box(x - 0.05, x + 0.05, -GW + 0.4, GW - 0.35, GH - 0.06, GH + 0.01, "PanelGrey", 0.01, col=False)
for i in range(21):  # The cables it was built for, on their brackets.
    x = -15.5 + 1.55 * i
    box(x - 0.025, x + 0.025, -GW + 0.4, -GW + 0.425, 1.3, 2.36, "SteelDark", 0.004, col=False)
    for z in (1.5, 1.85, 2.2):
        box(x - 0.025, x + 0.025, -GW + 0.41, -GW + 0.62, z - 0.105, z - 0.075, "SteelDark", 0.004, col=False)
        lathe((x - 0.03, -GW + 0.52, z), (1, 0, 0), [(0, 0.072), (0.004, 0.08), (0.056, 0.08), (0.06, 0.072)], "SteelBare", 24, caps=(False, False))
for k, z in enumerate((1.5, 1.85, 2.2)):
    slot = ("Black", "SignalOrange", "Black")[k]
    sweep([(-GL - 0.02, -GW + 0.52, z)] + [(-15.5 + 1.55 * i + (0.775 if j else 0), -GW + 0.52, z - (0.022 if j else 0)) for i in range(20) for j in (0, 1)] + [(15.5, -GW + 0.52, z), (GL + 0.02, -GW + 0.52, z)], 0.068, slot, 16)
for x in (-12, 0, 12):
    bulkhead((x, 0, GH), -UP)
    box(x - 0.1, x + 0.1, -GW + 0.4, -GW + 0.52, 2.45, 2.62, "PanelGrey", 0.01, col=False)
    bar([(x, -GW + 0.5, GH - 0.03), (x, -0.12, GH - 0.03)], 0.012, "SteelBare")
for x in (-9, 9):  # Junction boxes under the cables.
    box(x - 0.35, x + 0.35, -GW + 0.4, -GW + 0.55, 0.55, 1.2, "PanelGrey", 0.015, col=False)
    box(x - 0.3, x + 0.3, -GW + 0.54, -GW + 0.565, 0.6, 1.15, "PanelGrey", 0.008, col=False)
    bar([(x + 0.24, -GW + 0.575, 0.82), (x + 0.24, -GW + 0.575, 0.94)], 0.01, "SteelBare")
    for u in (-0.2, 0, 0.2):
        bar([(x + u, -GW + 0.46, 1.18), (x + u, -GW + 0.47, 1.44)], 0.014, "SteelBare")

# ---------------------------------------------------------------- Rock and plants
def basalt(name, seed, length, depth, low, high, size):
    """A bank of six-sided columns. Its face looks along -Y; the tops step at random."""
    module(name)
    rng, looks = random.Random(seed), random.Random(seed + 100)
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
            collide(verts, faces)
            rings, worn = basalt_column(looks, size, -2.5, top, tilt, (lean.x, lean.y))
            loft([[p + at for p in r] for r in rings], "Basalt", (False, True), worn)


basalt("ColumnsA", 3, 6.2, 1.6, 6.5, 7.7, 0.52)
basalt("ColumnsB", 8, 6.2, 1.6, 6.3, 8.1, 0.52)
basalt("CliffA", 5, 10.5, 3.6, 9.0, 14.5, 0.85)
basalt("CliffB", 12, 10.5, 3.6, 7.5, 13.0, 0.85)
basalt("Outcrop", 21, 3.0, 2.3, 1.1, 2.5, 0.5)

SCARPS = []
looks = random.Random(77)
S = 0.55  # The rock behind the banks: columns that follow the slope there, which is what stops shots.
for part in range(4):
    SCARPS.append(f"Scarp{part}")
    module(SCARPS[-1])
    x0, x1 = -106.0 + 26.5 * part, -106.0 + 26.5 * (part + 1)
    for row in range(int(128 / (1.5 * S))):
        y = -64 + 1.5 * S * row
        xs = np.arange(x0 + (row % 2) * S * 0.866, x1, S * math.sqrt(3))
        d = edge_distance(xs, np.full(len(xs), y))
        for x in xs[(d > 0.1) & (d < 4.5)]:
            around = [float(floor_z(x + 0.4 * math.cos(a), y + 0.4 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, 7)[:6]]
            if max(around) - min(around) < 0.5:
                continue
            top = float(floor_z(x, y)) + looks.uniform(0.0, 0.55)
            rings, worn = basalt_column(looks, S, top - 4.2, top, [looks.uniform(-0.1, 0.1) for _ in range(6)], (0, 0), 0.1)
            loft([[p + Vector((x, y, 0)) for p in r] for r in rings], "Basalt", (False, True), worn)

module("Scree")  # What has fallen from the rock. In place, west; it's small, so nothing collides.
gen = np.random.default_rng(19)
made = 0
while made < 520:
    x, y = gen.uniform(-92, 0), gen.uniform(-52, 52)
    d = float(edge_distance(x, y))
    bench = 23.6 < y < 25.0 and -60 < x < -17
    if not (-1.7 < d < 0.4 or bench):
        continue
    size = 0.06 + 0.3 * gen.random() ** 2.4
    shape, faces = stone(size * gen.uniform((0.8, 0.7, 0.5), (1.3, 1.1, 0.9)), gen, 9, 2 if size < 0.2 else 3)
    turn = rot(gen.uniform(0, 360), (x, y, float(floor_z(x, y)) + size * 0.2))
    emit([turn @ v for v in shape], faces, "Basalt")
    made += 1

for k in range(34):  # Under the boulder that leans on the bench's end, which overhangs.
    x, y = -13.2 + gen.uniform(-1.7, 1.7), gen.uniform(23.9, 25.5)
    size = gen.uniform(0.16, 0.34)
    shape, faces = stone(size * gen.uniform((0.9, 0.8, 0.7), (1.3, 1.1, 1.0)), gen, 9, 3)
    turn = rot(gen.uniform(0, 360), (x, y, float(floor_z(x, y)) + size * gen.uniform(0.1, 0.7)))
    emit([turn @ v for v in shape], faces, "Basalt")

LEAVES = {}  # Loose triangles: (corners, slot of each, tone of each, normal of each corner).


def needles(points, ways, length, width, gen):
    """A thin triangle at each point, pointing its way."""
    n = len(points)
    ways = ways / np.linalg.norm(ways, axis=1, keepdims=True)
    side = np.cross(ways, gen.normal(size=(n, 3)))
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-6)
    length, width = gen.uniform(0.7, 1.25, (n, 1)) * length, gen.uniform(0.75, 1.2, (n, 1)) * width
    return np.stack([points - side * width / 2, points + side * width / 2, points + ways * length], 1)


def larch(name, seed, tall):
    """A golden larch. Bare below 3 m, so it hides nobody; only its trunk stops shots."""
    module(name)
    rng, gen = random.Random(seed), np.random.default_rng(seed)
    column((0, 0, -1), (0, 0, tall), 0.2 * tall / 10, 0.02, None, 9)
    heights = np.linspace(-1, tall, 12)
    bend = [Vector((0.05 * math.sin(h * 0.7 + seed), 0.05 * math.cos(h * 0.55 + seed), h)) * 1.0 for h in heights]
    bend = [Vector((p.x * min(1, max(0, p.z) / 3), p.y * min(1, max(0, p.z) / 3), p.z)) for p in bend]
    sweep(bend, [0.2 * tall / 10 * (1 - (h + 1) / (tall + 1)) + 0.018 + (0.09 * math.exp(-max(0, h) * 2.2)) for h in heights], "Bark", 12)
    for k in range(9):  # Dead stubs on the bare part.
        a, z = rng.uniform(0, 2 * math.pi), rng.uniform(1.3, 3.0)
        way = Vector((math.cos(a), math.sin(a), rng.uniform(-0.1, 0.25)))
        r = 0.2 * tall / 10 * (1 - z / tall)
        sweep([Vector((0, 0, z)) + way * r * 0.6, Vector((0, 0, z)) + way * (r + rng.uniform(0.05, 0.3))], [0.016, 0.006], "Bark", 5)
    points, ways = [], []
    z = 3.0
    while z < tall - 0.15:
        t = (z - 3.0) / (tall - 3.0)
        reach = (1 - t) ** 0.8 * tall * 0.21 + 0.25
        for _ in range(4 if t > 0.75 else 6):
            a = rng.uniform(0, 2 * math.pi)
            out, side = np.array((math.cos(a), math.sin(a), 0.0)), np.array((-math.sin(a), math.cos(a), 0.0))
            size, base = reach * rng.uniform(0.7, 1.1), z + rng.uniform(-0.15, 0.15)
            sag, wave = rng.uniform(0.34, 0.48), rng.uniform(-0.12, 0.12)

            def along(s):  # Sags, then lifts at the tip.
                s = np.asarray(s, dtype=float)[..., None]
                return np.array((0, 0, base)) + out * size * s + side * size * wave * np.sin(3 * s) + np.array((0, 0, 1.0)) * size * (-sag * s + 0.26 * s * s)

            if size > 0.45:
                line = along(np.linspace(0, 0.92, 5))
                sweep([Vector(p) for p in line], [0.012 + 0.012 * size * (1 - k / 5) for k in range(5)], "Bark", 5)
            step = gen.random(max(4, int(size * 44)))
            points.append(along(step))
            ways.append(out * 0.6 + gen.normal(0, 0.6, (len(step), 3)))
            for k in range(max(4, int(size * 13))):  # Twigs to both sides, hanging a little.
                s = 0.1 + 0.88 * (k + rng.random()) / max(4, int(size * 13))
                long = (0.36 * size * (1 - 0.72 * s) + 0.1) * rng.uniform(0.7, 1.15)
                way = out * 0.55 + side * (1 if k % 2 else -1) * rng.uniform(0.7, 1.0) + np.array((0, 0, rng.uniform(-0.45, -0.05)))
                way /= np.linalg.norm(way)
                u = gen.random(max(3, int(long * 60)))[:, None]
                points.append(along(s) + way * long * u + np.array((0, 0, -0.18)) * long * u * u)
                ways.append(way * 0.75 + gen.normal(0, 0.55, (len(u), 3)))
        z += 0.24 + 0.16 * (1 - t)
    points, ways = np.concatenate(points), np.concatenate(ways)
    corners = needles(points, ways, 0.105, 0.029, gen)
    tone = np.clip(0.5 + 0.3 * np.sin(points[:, 2] * 1.7 + np.arctan2(points[:, 1], points[:, 0]) * 2) + gen.normal(0, 0.16, len(points)), 0, 1)
    middle = corners.mean(1)  # Shaded as if the tree were a solid cone, so it isn't a flicker of light and dark.
    normal = np.stack([middle[:, 0], middle[:, 1], 0.35 * np.hypot(middle[:, 0], middle[:, 1]) + 0.25], -1) + gen.normal(0, 0.18, (len(points), 3))
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    LEAVES[name + "Needles"] = (corners, ["Needles"] * len(corners), tone, np.repeat(normal[:, None], 3, 1))


larch("LarchA", 4, 11.0)
larch("LarchB", 9, 14.5)
larch("LarchC", 15, 8.0)


def grass(name, seed, blades, spread, tall):
    """A clump of bent blades. Below the knee, so it hides nobody."""
    gen = np.random.default_rng(seed)
    a, r = gen.uniform(0, 2 * math.pi, blades), spread * np.sqrt(gen.random(blades))
    foot = np.stack([r * np.cos(a), r * np.sin(a), np.full(blades, -0.03)], -1)
    way = np.stack([np.cos(a), np.sin(a)], -1) * 0.6 + gen.normal(0, 0.6, (blades, 2))
    lean, high = gen.uniform(0.1, 0.55, blades), gen.uniform(0.5, 1.0, blades) * tall
    across = gen.uniform(0, 2 * math.pi, blades)
    side = np.stack([np.cos(across), np.sin(across), np.zeros(blades)], -1) * gen.uniform(0.0035, 0.0065, blades)[:, None]
    bent = lambda t: foot + np.concatenate([way * (lean * high * t * t)[:, None], (high * (t - 0.18 * lean * t * t))[:, None]], 1)
    low, tip = bent(0.55), bent(1.0)
    corners = np.concatenate([np.stack([foot - side, foot + side, low + side * 0.8], 1), np.stack([foot - side, low + side * 0.8, low - side * 0.8], 1),
                              np.stack([low - side * 0.8, low + side * 0.8, tip], 1)])
    tone = np.tile(gen.random(blades), 3)
    up = np.zeros(corners.shape)
    up[..., :2], up[..., 2] = np.tile(way, (3, 1))[:, None] * 0.25, 1
    LEAVES[name] = (corners, ["Blades"] * len(corners), tone, up / np.linalg.norm(up, axis=-1, keepdims=True))


def heath(name, seed, sprigs, spread, tall):
    """A heather bush: woody sprigs, their upper halves in flower."""
    gen = np.random.default_rng(seed)
    corners, slots, tones = [], [], []
    for _ in range(sprigs):
        a, r = gen.uniform(0, 2 * math.pi), spread * math.sqrt(gen.random())
        foot = np.array((r * math.cos(a) * 0.55, r * math.sin(a) * 0.55, -0.03))
        tip = np.array((r * math.cos(a) * 1.25, r * math.sin(a) * 1.25, tall * gen.uniform(0.6, 1.0) * (1 - 0.35 * (r / spread) ** 2)))
        n, tone = 13, gen.random()
        t = np.linspace(0.12, 0.98, n)[:, None]
        points = foot + (tip - foot) * t
        ways = (tip - foot) * 1.6 / np.linalg.norm(tip - foot) + gen.normal(0, 0.8, (n, 3))
        corners.append(needles(points, ways, 0.042, 0.017, gen))
        slots += ["Heather" if k > 0.42 else "Stems" for k in t[:, 0]]
        tones += [tone] * n
        corners.append(needles(np.array([foot]), np.array([tip - foot]), np.linalg.norm(tip - foot), 0.007, gen))
        slots.append("Stems")
        tones.append(tone)
    corners = np.concatenate(corners)
    middle = corners.mean(1)
    normal = middle / spread * np.array((0.6, 0.6, 0)) + np.array((0, 0, 0.8))
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    LEAVES[name] = (corners, slots, np.array(tones), np.repeat(normal[:, None], 3, 1))


for k, (blades, spread, tall) in enumerate(((44, 0.24, 0.30), (34, 0.17, 0.35), (54, 0.30, 0.22))):
    grass(f"Grass{'ABC'[k]}", 60 + k, blades, spread, tall)
heath("HeathA", 71, 34, 0.24, 0.25)
heath("HeathB", 72, 26, 0.18, 0.30)
gen = np.random.default_rng(83)
for name, count, size in (("PebblesA", 9, 0.035), ("PebblesB", 5, 0.06)):
    module(name)
    for _ in range(count):
        own = size * gen.uniform(0.4, 1.3)
        shape, faces = stone(own * gen.uniform((0.8, 0.7, 0.45), (1.3, 1.1, 0.75)), gen, 5, 1)
        turn = rot(gen.uniform(0, 360), (gen.normal(0, 0.16), gen.normal(0, 0.16), own * 0.15))
        emit([turn @ v for v in shape], faces, "Pebble")

# ---------------------------------------------------------------- Layout
places = []


def put(name, x, y, z=None, yaw=0.0):
    places.append({"module": NAMES.get(name, name), "at": [round(x, 3), round(y, 3), round(ground(x, y) if z is None else z, 3)], "yaw": round(yaw, 2)})


def both(name, x, y, z=None, yaw=0.0):
    """One on the west side and its match, turned 180 degrees, on the east."""
    put(name, x, y, z, yaw)
    put(name, -x, -y, z, yaw + 180)


PROPS = ["AntennaBig", "AntennaSmall", "BasaltA", "BasaltB", "BasaltC", "DishPanel", "EquipmentCase"]
NAMES = {"BigAntenna": "AntennaBig", "Antenna": "AntennaSmall", "BoulderA": "BasaltA", "BoulderB": "BasaltB", "BoulderC": "BasaltC", "Panel": "DishPanel", "Crate": "EquipmentCase"}
for name in (*GROUND, *FAR, "GreatDish", "Bridge"):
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
for p in list(places):
    if p["module"].startswith("Larch"):
        places.append({**p, "module": p["module"] + "Needles"})
for name in (*SCARPS, "Scree"):
    both(name, 0, 0, 0)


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


PLANTS = {}  # Clump: where each stands, as (x, y, z, turn, size, and the ground's normal there).
gen = np.random.default_rng(8)


def scatter(names, count, chance, sizes):
    """Clumps over half the valley, and their match on the other side."""
    at = gen.uniform((-90, -52), (0, 52), (count, 2))
    x, y = at[:, 0], at[:, 1]
    built = (np.hypot(x, y) < 19.6) | ((np.abs(x + 72.9) < 8.2) & (y > -13.6) & (y < 8.3)) | ((np.abs(x + 66.2) < 0.45) & (y > 0) & (y < 15.8)) | ((np.abs(x + 32.5) < 16.6) & (np.abs(y + 36) < 3.2)) \
        | ((np.abs(x) < 1.7) & (np.abs(y) < 30))
    ok = ~built & (slope(x, y) < 0.85) & (edge_distance(x, y) < 0.2) & (gen.random(count) < chance(x, y))
    x, y = x[ok], y[ok]
    normal = slope_normals(x, y)
    rows = np.stack([x, y, floor_z(x, y), gen.uniform(0, 360, len(x)), gen.uniform(*sizes, len(x)), normal[:, 0], normal[:, 1]], -1)
    turned = rows * np.array((-1, -1, 1, 1, 1, -1, -1))
    pick = gen.integers(0, len(names), len(x))
    for k, name in enumerate(names):
        chosen = np.concatenate([rows[pick == k], turned[pick == k]])
        PLANTS[name] = np.round(chosen, 3).tolist()
    print("FARFIELD:", 2 * len(x), names)


patchy = lambda x, y: np.clip(0.68 + 0.5 * even_noise(x, y, 6), 0.22, 1) * (1 - np.clip(track(x, y) * 1.25, 0, 1))
scatter(("GrassA", "GrassB", "GrassC"), 112000, lambda x, y: patchy(x, y) * (1 - 0.75 * heather(x, y)), (0.75, 1.15))
scatter(("HeathA", "HeathB"), 24000, lambda x, y: np.clip(heather(x, y) * 1.3, 0, 1) * 0.9 + 0.01, (0.7, 1.15))
scatter(("PebblesA", "PebblesB"), 9000, lambda x, y: np.clip(0.75 * track(x, y) * (1 - 0.5 * track(x, y)) + 0.9 * smooth(-3.5, -0.3, edge_distance(x, y)) + 0.05, 0, 1), (0.6, 1.6))

starts = [{"slot": 0, "at": [-75.5, 10.8, PLATEAU_Z], "yaw": 0}, {"slot": 1, "at": [75.5, -10.8, PLATEAU_Z], "yaw": 180}]
lights = [[s * x, s * y, z] for s in (1, -1) for x, y, z in ((-44.5, -36, 2.45), (-32.5, -36, 2.45), (-20.5, -36, 2.45), (-71, 4, 6.9), (-71, -4, 6.9))]


# ---------------------------------------------------------------- Textures
def make_textures():
    """Mask: R tone, G wear (or lichen), B roughness. Normal: OpenGL (+Y up). Stone is for Spillway's water. Concrete and steel are
    Drydock's, boards Spillway's, and basalt comes with the boulders (props/basalt_boulders.py)."""
    def keep(kind, tone, wear, rough, height, strength):
        save(OUT, f"T_Farfield_{kind}_Mask", np.stack([tone, wear, rough], -1))
        save(OUT, f"T_Farfield_{kind}_Normal", normal_map(height, strength * tone.shape[0] / 1024))

    rng = np.random.default_rng(29)
    size = 1024
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.2, 8), noise(rng, size, 0.4, 40)
    lichen = smooth(0.62, 0.72, 0.6 * noise(rng, size, 1.5, 4) + 0.4 * noise(rng, size, 0.8, 20))
    crack = smooth(0.985, 0.999, 1 - np.abs(2 * noise(rng, size, 1.8, 3) - 1))
    keep("Stone", 0.25 + 0.45 * broad + 0.2 * fine + 0.12 * grain - 0.3 * crack, lichen, 0.4 + 0.4 * fine + 0.2 * grain, 0.7 * fine + 0.25 * grain - 0.8 * crack, 2.4)

    # Turf seen from above, 3 m across: short strokes lying every way, one over another.
    size = 2048
    level, tone = np.zeros((size, size), np.float32), np.full((size, size), 0.18, np.float32)
    clump = noise(rng, size, 1.4, 5)
    for k in range(52000):
        x, y, a, long = rng.random() * size, rng.random() * size, rng.uniform(0, 2 * math.pi), rng.uniform(18, 62)
        t = np.arange(int(long))
        curl = rng.uniform(-0.012, 0.012)
        i = ((y + np.sin(a + curl * t) * t) % size).astype(int)
        j = ((x + np.cos(a + curl * t) * t) % size).astype(int)
        high = (k / 52000) * 0.6 + 0.4 * clump[i[0], j[0]]
        own = 0.25 + 0.6 * rng.random() * (0.4 + 0.6 * k / 52000)
        rise = high * (0.6 + 0.4 * np.sin(np.pi * t / len(t)))
        for di, dj in ((0, 0), (1, 0), (0, 1)):
            ii, jj = (i + di) % size, (j + dj) % size
            over = rise >= level[ii, jj] - 0.05
            level[ii[over], jj[over]], tone[ii[over], jj[over]] = rise[over], own * (0.6 + 0.4 * (t / len(t))[over])
    keep("Turf", tone * 0.85 + 0.12 * noise(rng, size, 1.6, 2), step(0.5, 0.75, clump), 0.75 + 0.2 * tone, level * 0.8, 1.5)

    # Trodden earth, 3 m across: grit, and pebbles pressed into it.
    broad, fine, grain = noise(rng, size, 1.8, 2), noise(rng, size, 1.2, 8), noise(rng, size, 0.35, 90)
    level, tone, rock = 0.35 * fine + 0.12 * grain, 0.30 + 0.28 * broad + 0.18 * fine + 0.14 * grain, np.zeros((size, size))
    for _ in range(2600):
        cu, cv, r, squash, a = rng.integers(0, size), rng.integers(0, size), 4 + 26 * rng.random() ** 3.5, rng.uniform(0.6, 1.0), rng.uniform(0, math.pi)
        w = np.arange(-34, 34)
        p, q = np.meshgrid(w, w)
        d = np.hypot(p * math.cos(a) + q * math.sin(a), (q * math.cos(a) - p * math.sin(a)) / squash) / r
        d = d + 0.12 * np.sin(3 * np.arctan2(q, p) + a * 5)
        at = np.ix_((cv + w) % size, (cu + w) % size)
        dome = np.sqrt(np.clip(1 - d * d, 0, 1)) * r / 40
        inside = dome > 0.02
        level[at] = np.where(inside, np.maximum(level[at], 0.2 + dome), level[at])
        tone[at] = np.where(inside, rng.uniform(0.2, 0.75) + 0.1 * grain[at], tone[at])
        rock[at] = np.where(inside, 1, rock[at])
    keep("Dirt", tone, rock, 0.75 + 0.2 * grain - 0.15 * rock, level, 2.2)

    # The ground's paint: R track, G heather, B how much light reaches it (dark at the foot of cliffs).
    size = 2048
    axis = (np.arange(size) + 0.5) / size * 2 * SPLAT_HALF - SPLAT_HALF
    px, py = np.meshgrid(axis, axis)  # Row 0 is the bottom of the image: y = -SPLAT_HALF.
    here = height(px, py)
    around = sum(height(px + 3 * math.cos(a), py + 3 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)) / 8
    save(OUT, "T_Farfield_Paint", np.stack([track(px, py) * (0.75 + 0.25 * value_noise(px, py, 1.5)), heather(px, py), 1 - 0.5 * smooth(0.3, 2.5, around - here)], -1))


# ---------------------------------------------------------------- Blender scene and export
scene = bpy.context.scene
for obj in list(scene.objects):
    bpy.data.objects.remove(obj)
if "--no-textures" not in sys.argv:
    make_textures()
materials = {}
for slot, (color, metallic, roughness, _, glow) in SURFACES.items():
    material = materials[slot] = bpy.data.materials.new(slot)
    material.use_nodes = True
    material.diffuse_color = (*color, 1)
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness


def loose_mesh(name, corners, slots, tones, normals):
    """A mesh of triangles that share no corners. Green: each one's tone."""
    n = len(corners)
    mesh = bpy.data.meshes.new(f"SM_Farfield_{name}")
    mesh.from_pydata(corners.reshape(-1, 3).tolist(), [], np.arange(3 * n).reshape(-1, 3).tolist())
    used = sorted(set(slots), key=SLOTS.index)
    for slot in used:
        mesh.materials.append(materials[slot])
    mesh.polygons.foreach_set("material_index", [used.index(s) for s in slots])
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", np.tile(np.array((0, 0, 0.02, 0, 0.01, 0.1), np.float32), n))
    color = np.zeros((3 * n, 4), np.float32)
    color[:, 1], color[:, 3] = np.repeat(tones, 3), 1
    mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", color.ravel())
    mesh.color_attributes.active_color_index = 0
    mesh.update()
    shade(mesh, normals.reshape(-1, 3))
    mesh.update()
    return mesh


def terrain_mesh(name, points, faces, normals, bulge):
    mesh = bpy.data.meshes.new(f"SM_Farfield_{name}")
    mesh.from_pydata(points.tolist(), [], faces.tolist())
    mesh.materials.append(materials["Ground"])
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", points[faces.ravel()][:, :2].astype(np.float32).ravel())
    color = np.zeros((faces.size, 4), np.float32)
    color[:, 0], color[:, 1], color[:, 2], color[:, 3] = np.clip(bulge, 0, 1)[faces.ravel()], 0.5, np.clip(-bulge, 0, 1)[faces.ravel()], 1
    mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", color.ravel())
    mesh.color_attributes.active_color_index = 0
    mesh.update()
    shade(mesh, normals[faces.ravel()])
    mesh.update()
    return mesh


meshes = {n: make_mesh(f"SM_Farfield_{n}", m.verts, m.faces, m.slots, materials, m) for n, m in modules.items() if m.faces}
meshes.update({n: loose_mesh(n, *leaves) for n, leaves in LEAVES.items()})
meshes.update({n: terrain_mesh(n, *piece) for n, piece in TERRAIN.items()})
meshes["Solid"] = terrain_mesh("Solid", *SOLID, np.broadcast_to((0.0, 0.0, 1.0), SOLID[0].shape), np.zeros(len(SOLID[0])))
collision = {n: make_mesh(f"SM_Farfield_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}
export(os.path.join(OUT, "Farfield.glb"), meshes.values())
export(os.path.join(OUT, "Farfield_Collision.glb"), collision.values())
with open(os.path.join(OUT, "Farfield.json"), "w", newline="\n") as f:
    json.dump({"surfaces": SURFACES, "splat_half": SPLAT_HALF, "starts": starts, "lights": lights, "modules": sorted(meshes), "collision": sorted(collision),
               "props": PROPS, "places": places}, f, indent=1)
with open(os.path.join(OUT, "Farfield_Plants.json"), "w", newline="\n") as f:
    json.dump(PLANTS, f, separators=(",", ":"))

for name in PROPS:
    with bpy.data.libraries.load(os.path.join(ROOT, "etc", "art", "props", f"{name}.blend")) as (_, wanted):
        wanted.meshes = [f"SM_Prop_{name}"]
    meshes[name] = wanted.meshes[0]
for i, p in enumerate(places):
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Farfield.blend"), compress=True)

triangles = {n: len(mesh.loops) - 2 * len(mesh.polygons) for n, mesh in meshes.items()}
print("FARFIELD:", len(places), "placed,", sum(triangles[p["module"]] for p in places) + sum(triangles[n] * len(at) for n, at in PLANTS.items()), "triangles;",
      {n: t for n, t in triangles.items() if not n.startswith(("Ground", "Far"))})
