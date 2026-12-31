"""Model the Ropeway map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_ropeway.py

Writes to etc/art/ropeway: Ropeway.glb (one mesh per module), Ropeway_Collision.glb (plain versions for collision),
Ropeway.json (surface colours, placements, starts and the cable cars' path), Ropeway_Plants.json (where grass and stones are) and
Ropeway.blend (to look at; edits there are lost on the next run). Then run scripts/editor/create_ropeway_map.py in the Unreal editor.
The shapes are in map_parts.py and rock_parts.py. PROPS are only placed here: the scripts in props/ model them, and have to run first.

An original map: the top of a derelict cableway, on two sandstone mesas above a sea of cloud, about 116 m x 60 m, that
matches itself turned 180 degrees. Falling off is death. Metres, +Z up. For the west side (x < 0; the east is the same, turned):

- Winding house: masonry, with windows over the chasm and a roof to stand on. The spawn is behind it, to the north.
- Shoulder: 3 m up in the north-east corner, with a waiting shelter. The high end of the north footbridge.
- Ledge: 5 m down along the chasm, by a broad ramp or a stair. A causeway leads from it to the Stack.
- South corner: level with the house. The low end of the south footbridge.
- Middle: the Stack, a rock standing in the chasm, low and seen from everywhere. On both sides of it the cable cars
  still run along the chasm, across every line of sight from one mesa to the other.

What's drawn is finer than what it collides with, and keeps within a few centimetres of it wherever one can stand.
"""

import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import map_parts as parts
from map_parts import *
from rock_parts import beds, blur, ease, stone, value_noise

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "ropeway")
os.makedirs(OUT, exist_ok=True)

MESA_X, HALF_X, HALF_Y = -37.0, 21.0, 30.0
SHOULDER_Z, LEDGE_Z, STACK_Z = 3.0, -5.0, -4.5
ROPE_X, TOWER_Y, TERMINAL_Y = 12.0, 26.5, 72.0
BRIDGE_X, BRIDGE_Y = 18.6, 22.0
CLOUD_Z = -33.0

# Slot: colour, metallic, roughness, texture set, glow. Rock, Ground and Cloud have materials of their own.
SURFACES = {
    "Rock": ((0.42, 0.22, 0.11), 0.0, 0.9, "Sandstone", 0),
    "Ground": ((0.36, 0.22, 0.12), 0.0, 0.9, "Dirt", 0),
    "Cloud": ((0.85, 0.87, 0.90), 0.0, 1.0, None, 0),
    "Ashlar": ((0.53, 0.465, 0.37), 0.0, 0.85, "Sandstone", 0),
    "AshlarDark": ((0.28, 0.24, 0.205), 0.0, 0.85, "Sandstone", 0),
    "Mortar": ((0.21, 0.175, 0.13), 0.0, 0.95, "Concrete", 0),
    "Plaster": ((0.50, 0.47, 0.40), 0.0, 0.85, "Concrete", 0),
    "Concrete": ((0.27, 0.25, 0.22), 0.0, 0.8, "Concrete", 0),
    "Timber": ((0.23, 0.15, 0.088), 0.0, 0.85, "Wood", 0),
    "TimberDark": ((0.10, 0.065, 0.04), 0.0, 0.85, "Wood", 0),
    "Copper": ((0.115, 0.24, 0.20), 0.2, 0.55, "Steel", 0),
    "SteelRed": ((0.40, 0.055, 0.03), 0.1, 0.5, "Steel", 0),
    "SteelDark": ((0.07, 0.075, 0.08), 0.6, 0.5, "Steel", 0),
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel", 0),
    "Brass": ((0.50, 0.31, 0.10), 1.0, 0.36, "Steel", 0),
    "CarBlue": ((0.04, 0.15, 0.34), 0.1, 0.45, "Steel", 0),
    "CarCream": ((0.60, 0.53, 0.39), 0.1, 0.45, "Steel", 0),
    "Black": ((0.012, 0.013, 0.014), 0.0, 0.7, "Concrete", 0),
    "Marking": ((0.60, 0.57, 0.48), 0.0, 0.7, "Concrete", 0),
    "LampWarm": ((1.0, 0.72, 0.42), 0.0, 0.5, None, 10),
    "FlagRed": ((0.60, 0.05, 0.03), 0.0, 0.8, "Cloth", 0),
    "FlagBlue": ((0.03, 0.17, 0.60), 0.0, 0.8, "Cloth", 0),
    "Pebble": ((0.42, 0.25, 0.14), 0.0, 0.9, "Sandstone", 0),
    "Straw": ((0.40, 0.29, 0.12), 0.0, 0.8, "Leaf", 0),
    "Sage": ((0.20, 0.215, 0.13), 0.0, 0.8, "Leaf", 0),
    "Twig": ((0.12, 0.085, 0.055), 0.0, 0.8, "Leaf", 0),
}
SLOTS[:] = list(SURFACES)


# ---------------------------------------------------------------- Shapes of this map
def solid_box(*sides):
    """A box to collide with, that something finer shows."""
    box(*sides, "Ashlar", show=False)


def slab(corners_low, corners_high):
    """The same for any six-sided block."""
    collide([Vector(v) for v in (*corners_low, *corners_high)], HEX)


COURSE = 0.36


def cuts(a, b, least, most, rng):
    """Where joints go between a and b."""
    points = [a]
    while b - points[-1] > most:
        points.append(points[-1] + rng.uniform(least, most))
    if b - points[-1] < least * 0.5 and len(points) > 1:
        points.pop()
    return points + [b]


def ashlar(x0, x1, y0, y1, z0, z1, slot="Ashlar", top=None, course=COURSE, long=(0.5, 1.05), core=True):
    """Coursed stone blocks filling a box, each a little out of line. A thick one is built as four leaves round a core. top: its height
    at a place along its long side, where it slopes. No collision."""
    if x1 - x0 > 0.95 and y1 - y0 > 0.95:
        t = 0.32
        if core:
            low = z1 if top is None else min(top(v) for v in ((x0, x1) if x1 - x0 > y1 - y0 else (y0, y1)))
            if low - 0.02 > z0:
                box(x0 + 0.1, x1 - 0.1, y0 + 0.1, y1 - 0.1, z0, low - 0.02, "Mortar", 0, col=False)
        along_x = x1 - x0 > y1 - y0
        if along_x:
            leaves = ((x0, x1, y0, y0 + t), (x0, x1, y1 - t, y1), (x0, x0 + t, y0 + t, y1 - t), (x1 - t, x1, y0 + t, y1 - t))
        else:
            leaves = ((x0, x0 + t, y0, y1), (x1 - t, x1, y0, y1), (x0 + t, x1 - t, y0, y0 + t), (x0 + t, x1 - t, y1 - t, y1))
        for k, leaf in enumerate(leaves):
            if top is None:
                ashlar(*leaf, z0, z1, slot, None, course, long, core)
            elif k < 2:
                ashlar(*leaf, z0, z1, slot, top, course, long, core)
            else:  # An end: as high as the slope is there.
                end = top((leaf[0] + leaf[1]) / 2 if along_x else (leaf[2] + leaf[3]) / 2)
                if end > z0 + 0.05:
                    ashlar(*leaf, z0, end, slot, None, course, long, core)
        return
    rng, along_x = parts.current.rng, x1 - x0 >= y1 - y0
    a0, a1, b0, b1 = (x0, x1, y0, y1) if along_x else (y0, y1, x0, x1)
    levels = [z0] + [k * course for k in range(math.ceil((z0 + 0.12) / course), math.floor((z1 - 0.12) / course) + 1)] + [z1]
    place = lambda p, q, r, s: (p, q, r, s) if along_x else (r, s, p, q)
    for za, zb in zip(levels, levels[1:]):
        joints = cuts(a0, a1, *long, rng)
        if len(joints) > 2:
            joints = [a0] + [j + rng.uniform(-0.12, 0.12) for j in joints[1:-1]] + [a1]
        for p, q in zip(joints, joints[1:]):
            r, s = b0 + rng.uniform(0, 0.012), b1 - rng.uniform(0, 0.012)
            u, v = p + (0.004 if p > a0 else 0), q - (0.004 if q < a1 else 0)
            if top is None:
                box(*place(u, v, r, s), za + 0.003, zb - 0.003, slot, 0.016, col=False)
                continue
            hu, hv = min(zb - 0.003, top(u)), min(zb - 0.003, top(v))
            if max(hu, hv) < za + 0.03:
                continue
            hu, hv = max(hu, za + 0.012), max(hv, za + 0.012)
            if along_x:
                low, high = [(u, r), (v, r), (v, s), (u, s)], (hu, hv, hv, hu)
            else:
                low, high = [(r, u), (s, u), (s, v), (r, v)], (hu, hu, hv, hv)
            block([(*c, za + 0.003) for c in low], [(*c, h) for c, h in zip(low, high)], slot, 0.012, col=False)
    if core and b1 - b0 > 0.12:
        c0, c1 = b0 + 0.028, b1 - 0.028
        if top is None:
            box(*place(a0 + 0.02, a1 - 0.02, c0, c1), z0, z1 - 0.02, "Mortar", 0, col=False)
        else:
            ends = [max(z0 + 0.01, top(a) - 0.02) for a in (a0 + 0.02, a1 - 0.02)]
            if along_x:
                low, high = [(a0 + 0.02, c0), (a1 - 0.02, c0), (a1 - 0.02, c1), (a0 + 0.02, c1)], (ends[0], ends[1], ends[1], ends[0])
            else:
                low, high = [(c0, a0 + 0.02), (c1, a0 + 0.02), (c1, a1 - 0.02), (c0, a1 - 0.02)], (ends[0], ends[0], ends[1], ends[1])
            emit([(*c, z0) for c in low] + [(*c, h) for c, h in zip(low, high)], HEX, "Mortar")


def flags(x0, x1, y0, y1, z, size=0.9, slot="Ashlar", thick=0.12):
    """Paving in rows, with its face at z. No collision."""
    rng, n = parts.current.rng, max(1, round((y1 - y0) / size))
    for k in range(n):
        a, b = y0 + (y1 - y0) * k / n, y0 + (y1 - y0) * (k + 1) / n
        joints = cuts(x0, x1, size * 0.8, size * 1.5, rng)
        for p, q in zip(joints, joints[1:]):
            box(p + 0.004, q - 0.004, a + 0.004, b - 0.004, z - thick, z - rng.uniform(0, 0.006), slot, 0.014, col=False)


def coped(x0, x1, y0, y1, z0, z1, z2, over=0.1):
    """A low wall of blocks with a coping, and its two collision boxes."""
    solid_box(x0, x1, y0, y1, z0, z1)
    solid_box(x0 - over, x1 + over, y0 - over, y1 + over, z1, z2)
    ashlar(x0, x1, y0, y1, z0, z1)
    coping(x0 - over, x1 + over, y0 - over, y1 + over, z1, z2, "AshlarDark", 1.1)


def flight(x0, x1, y0, y1, z0, z1, count, floor):
    """Stone steps along Y from (y0, z0) to (y1, z1), half above and half below the plain ramp that they collide as."""
    low, high = (y0, y1) if y0 < y1 else (y1, y0)
    za, zb = (z0, z1) if y0 < y1 else (z1, z0)
    slab([(x0, low, floor), (x1, low, floor), (x1, high, floor), (x0, high, floor)], [(x0, low, za), (x1, low, za), (x1, high, zb), (x0, high, zb)])
    slope = lambda y: z0 + (z1 - z0) * (y - y0) / (y1 - y0)
    rise = abs(z1 - z0) / count
    ashlar(x0 + 0.02, x1 - 0.02, low, high, floor, max(z0, z1), top=lambda y: slope(y) - rise * 1.05)
    for k in range(count):
        a, b = y0 + (y1 - y0) * k / count, y0 + (y1 - y0) * (k + 1) / count
        z = slope((a + b) / 2) - 0.015
        lip = 0.03 if y0 < y1 else -0.03  # Its nose stands out over the step below.
        middle = (x0 + x1) / 2 + parts.current.rng.uniform(-0.3, 0.3)
        for p, q in ((x0, middle - 0.003), (middle + 0.003, x1)):
            box(p, q, *sorted((a - lip, b + lip)), z - rise * 1.7, z - parts.current.rng.uniform(0, 0.006), "Ashlar", 0.018, col=False)


def angle_bar(a, b, size, slot="SteelRed", col=False):
    """A light bar of a lattice."""
    beam(a, b, size, size * 0.4, slot, 0.006, col=col)


def rivets(points, way, size=0.013, slot="SteelRed"):
    for p in points:
        lathe(p, way, [(0, size), (size * 0.35, size * 0.85), (size * 0.6, size * 0.3)], slot, 8, caps=(False, True))


# ---------------------------------------------------------------- Rock
def rough(x, y, size, seed=0.0):
    return mnoise.noise(Vector((x / size + seed, y / size - seed, seed * 0.37)))


def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3 - 2 * t)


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


def stack_radius(a):
    return 8.6 + 0.8 * (mnoise.noise(Vector((math.cos(a) * 1.7, math.sin(a) * 1.7, 2.0))) + mnoise.noise(Vector((-math.cos(a) * 1.7, -math.sin(a) * 1.7, 2.0)))) / 2


def stack_top(x, y):
    return STACK_Z + 0.05 * (rough(x, y, 3.0) + rough(-x, -y, 3.0))


ROCKS = {}  # Pieces of rock and ground, drawn at the end: (points, triangles, normals, colours, slot).


def pillar(name, seed, radius, top, sectors, rings, depth, flare=0.10, centre=(0.0, 0.0), col=True):
    """The plain shape of a pillar of rock: (outline and depths, points, triangles). radius(angle) is its outline at the top, top(x, y)
    its ground. This is what the mesas and the Stack collide with."""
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
    reach = [outline]
    for d in drops:
        reach.append([])
        for a, r, z in zip(angles, outline, edge):
            low = z - d
            band = mnoise.noise(Vector((low * 0.55, seed, 0.0))) * 0.55 + mnoise.noise(Vector((low * 0.17, seed + 9, 0.0))) * 1.0
            cut = mnoise.noise(Vector((math.cos(a) * r * 0.22, math.sin(a) * r * 0.22, low * 0.03 + seed)))
            crag = mnoise.noise(Vector((math.cos(a) * r * 0.7, math.sin(a) * r * 0.7, low * 0.35 + seed)))
            out = r + 0.12 + min(1.0, d / 4.0) * (0.7 * band + 1.5 * cut + 0.4 * crag) + flare * d
            reach[-1].append(out)
            verts.append((centre[0] + out * math.cos(a), centre[1] + out * math.sin(a), low))
    total = rings + len(drops)
    for j in range(sectors):
        k = (j + 1) % sectors
        faces.append((0, 1 + j, 1 + k))
        for i in range(total - 1):
            a, b, c, d = 1 + i * sectors + j, 1 + (i + 1) * sectors + j, 1 + (i + 1) * sectors + k, 1 + i * sectors + k
            faces += [(a, b, c), (a, c, d)] if (i + j) % 2 else [(a, b, d), (b, c, d)]
    return {"name": name, "seed": seed, "centre": np.array(centre), "sectors": sectors, "rings": rings, "angles": np.array(angles), "reach": np.array(reach),
            "drops": np.array([0.0] + drops), "edge": np.array(edge), "verts": np.array(verts), "faces": np.array(faces)}


def shaded(points, faces, limit=32):
    """A normal per corner of these triangles, as (faces, 3, 3)."""
    whole = bpy.data.meshes.new("Whole")
    whole.from_pydata(points.tolist(), [], faces.tolist())
    whole.update()
    normals = corner_normals(whole, np.full(len(faces), 3), limit).reshape(-1, 3, 3)
    bpy.data.meshes.remove(whole)
    return normals


def cliff(rock, cell, down, bottom, scale, amount, pieces, halves):
    """Breaks a pillar's side into beds and blocks, from its edge down to the height bottom. cell: how far apart its points are along it.
    down: the same downward, at the top and at the bottom. scale: how big the beds are. amount: how far they stand out."""
    n = rock["sectors"]
    ring = rock["reach"][:, :, None] * np.stack([np.cos(rock["angles"]), np.sin(rock["angles"])], -1)[None]  # Per depth, per sector.
    ring = np.concatenate([ring, ring[:, :1]], 1)
    edge = np.append(rock["edge"], rock["edge"][0])
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(ring[0], axis=0), axis=1))])
    count = int(run[-1] / cell)
    s = np.linspace(0, run[-1], count + 1)
    u = np.interp(s, run, np.arange(n + 1))
    lowest = float(edge.max()) - bottom
    d, step_d = [0.0], down[0]
    while d[-1] < lowest:
        d.append(d[-1] + down[0] + (down[1] - down[0]) * min(1, d[-1] / lowest) ** 1.3)
    d = np.array(d)
    j = np.minimum(u.astype(int), n - 1)
    fu = (u - j)[:, None, None]
    fall = ease(0, 10, d)[None]  # Rows of points start along the edge, and are level further down: or they'd fold where the edge steps.

    def column(k):
        """The plain rock below each point's sector: where it is, and how high."""
        z = edge[k][:, None] * (1 - fall) + edge.mean() * fall - d[None]
        at = np.interp(edge[k][:, None] - z, rock["drops"], np.arange(len(rock["drops"])))
        i = np.minimum(at.astype(int), len(rock["drops"]) - 2)
        t = (at - i)[..., None]
        return ring[i, k[:, None]] * (1 - t) + ring[i + 1, k[:, None]] * t, z

    (one, one_z), (two, two_z) = column(j), column(j + 1)
    base, z = one * (1 - fu) + two * fu, one_z * (1 - fu[..., 0]) + two_z * fu[..., 0]
    S, D = np.meshgrid(s, d, indexing="ij")
    rng = np.random.default_rng(int(rock["seed"]) + 100)
    b = z + scale * (0.5 * value_noise(S, z, 17 * scale, 5) + 0.12 * value_noise(S, z, 3.0 * scale, 6))
    lean = S + scale * (0.35 * value_noise(S, z, 5 * scale, 13))
    large, tone = beds(lean, b, (0.7 * scale, 3.4 * scale), (1.3 * scale, 7.0 * scale), 0.62, rng)
    small, small_tone = beds(lean + 0.3 * value_noise(S, z, 2 * scale, 7), b + 0.08 * value_noise(S, z, 2.2 * scale, 8), (0.16 * scale, 0.65 * scale), (0.35 * scale, 2.4 * scale), 0.4, rng)
    fade = 0.5 + 0.7 * value_noise(S, z, 9 * scale, 9)
    split = np.abs(value_noise(S + 0.12 * z, z * 0.10, 5.5 * scale, 21))  # Deep upright joints.
    joint = np.exp(-(split / 0.035) ** 2) * ease(-0.1, 0.3, value_noise(S, z, 11 * scale, 22))
    out = large * np.clip(fade + 0.45, 0.25, 1.2) + 0.7 * small * np.clip(1.25 - fade, 0.35, 1.0) - 0.42 * scale * joint
    out = out - np.median(out) + scale * (0.05 * value_noise(S, z, 0.8 * scale, 10) + 0.025 * value_noise(S, z, 0.3 * scale, 11))
    t = ease(run[-1] - 3 * scale, run[-1], S)  # Its two ends meet.
    out = out * (1 - t) + out[:1] * t
    out = np.clip(out * amount, -0.75 * scale, 0.42 * scale) * ease(0.0, 0.9 * scale, D)
    bulge = out - blur(out, 0.45 * scale / cell)
    way = base / np.linalg.norm(base, axis=-1, keepdims=True)
    flat = base + way * out[..., None] + rock["centre"]
    lip = np.concatenate([flat[:, :1] - way[:, :1] * 0.25, flat], 1)  # It starts a little under the ground, so no light comes through.
    z = np.concatenate([z[:, :1] - 0.04, z], 1)
    points = np.concatenate([lip, z[..., None]], -1)
    pad = lambda f: np.concatenate([f[:, :1], f], 1)
    colors = np.stack([np.clip(pad(bulge) * 4.0 / scale, 0, 1), pad(tone) * 0.6 + pad(small_tone) * 0.4, np.clip(pad(bulge) * -4.0 / scale, 0, 1)], -1)
    n, m = points.shape[:2]
    a = np.arange(n - 1)[:, None] * m + np.arange(m - 1)[None]
    p, q, r = a + m, a + m + 1, a + 1
    whole = points.reshape(-1, 3)
    cut = (np.linalg.norm(whole[a] - whole[q], axis=-1) <= np.linalg.norm(whole[p] - whole[r], axis=-1))[..., None, None]
    faces = np.where(cut, np.stack([np.stack([a, q, p], -1), np.stack([a, r, q], -1)], 2), np.stack([np.stack([a, r, p], -1), np.stack([p, r, q], -1)], 2))
    normals = shaded(whole, faces.reshape(-1, 3)).reshape(*faces.shape, 3)
    names = []
    for k in range(pieces):  # In pieces no bigger than the engine lights well.
        for h in range(halves):
            rows = slice((n - 1) * k // pieces, (n - 1) * (k + 1) // pieces)
            columns = slice((m - 1) * h // halves, (m - 1) * (h + 1) // halves)
            names.append(f"{rock['name']}Side{k:02}{'ABC'[h]}")
            ROCKS[names[-1]] = (whole, faces[rows, columns].reshape(-1, 3), normals[rows, columns].reshape(-1, 3, 3), colors.reshape(-1, 3), "Rock")
    return names


def cap(rock, slot, paint, parts=(1, 1), slope=None):
    """A pillar's top, as it collides. paint(x, y) gives its colours."""
    many = 1 + rock["rings"] * rock["sectors"]
    points = rock["verts"][:many]
    faces = rock["faces"][(rock["faces"] < many).all(1)]
    if slope:  # Shaded as the curve that the triangles follow.
        e = 0.25
        x, y = points[:, 0], points[:, 1]
        f = np.vectorize(slope)
        normal = np.stack([f(x - e, y) - f(x + e, y), f(x, y - e) - f(x, y + e), np.full(many, 2 * e)], -1)
        normals = (normal / np.linalg.norm(normal, axis=1, keepdims=True))[faces]
        flat = shaded(points, faces, 25)
        normals = np.where((normals * flat).sum(-1, keepdims=True) > 0.93, normals, flat)
    else:
        normals = shaded(points, faces)
    colors = paint(points[:, 0], points[:, 1])
    middle = points[faces].mean(1)
    low, high = points.min(0), points.max(0) + 1e-6
    names = []
    for p in range(parts[0]):
        for q in range(parts[1]):
            inside = np.floor((middle[:, 0] - low[0]) / (high[0] - low[0]) * parts[0]) == p
            inside &= np.floor((middle[:, 1] - low[1]) / (high[1] - low[1]) * parts[1]) == q
            names.append(f"{rock['name']}Top{p}{q}")
            ROCKS[names[-1]] = (points, faces[inside], normals[inside], colors, slot)
    return names


# ---------------------------------------------------------------- What the ground is like
TRACKS = [[(-53, 13.5), (-49.5, 9.5), (-46, 7.5), (-39.4, 6.8), (-34, 8.5), (-29.5, 4.0), (-28.6, -2.4), (-28.8, -10), (-27.5, -17), (-24.4, -17.4), (-21, -20.5), (-17.5, -22)],
          [(-53, 13.5), (-49, 19), (-43, 20.5), (-36, 19), (-29, 15.5), (-22, 19), (-17.8, 22)], [(-29.5, 4.0), (-28, 8.8), (-23.5, 10.4), (-20.8, 7), (-20.4, 0), (-19.5, -4.8), (-15, -5)],
          [(-39.4, 6.8), (-39.4, 5.2)], [(-39.4, -9.2), (-39.4, -13), (-33, -16), (-28, -16.5)], [(-50, -11.8), (-46, -13.5), (-39.4, -13)], [(-20.4, -3), (-22.5, -4), (-24.4, -4)]]
STACK_TRACKS = [[(8, 5), (4.0, 3.0), (0, 0), (-4.0, -3.0), (-8, -5)]]


def track(x, y, lines, width=0.8):
    """How trodden the ground is, 0..1."""
    x, y = np.asarray(x, float), np.asarray(y, float)
    near = np.full(x.shape, 99.0)
    for line in lines:
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            t = np.clip(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2), 0, 1)
            near = np.minimum(near, np.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)))
    return 1 - ease(width * 0.6, width * 1.9, near + 0.35 * value_noise(x, y, 1.7, 31))


def rim(x, y):
    """How near the west mesa's edge, 0 (at it) to 1 (in the middle)."""
    return 1 - ((np.abs(np.asarray(x, float) - MESA_X) / HALF_X) ** 4 + (np.abs(np.asarray(y, float)) / HALF_Y) ** 4) ** 0.25


def mesa_paint(x, y):
    """Red: trodden. Green: where grass grows. Blue: bare rock, blown clean."""
    walked = track(x, y, TRACKS)
    bare = 1 - ease(0.02, 0.13, rim(x, y) + 0.07 * value_noise(x, y, 3.5, 33) + 0.03 * value_noise(x, y, 1.1, 34))
    patch = ease(0.42, 0.72, value_noise(x, y, 6.5, 35) + 0.4 * value_noise(x, y, 2.0, 36))
    bare = np.maximum(bare, patch * 0.85 * (1 - 0.6 * walked))
    grass = ease(-0.1, 0.6, value_noise(x, y, 5, 37) + 0.35 * value_noise(x, y, 1.6, 38)) * (1 - walked) * (1 - bare)
    return np.stack([walked, grass, bare], -1)


def stack_paint(x, y):
    walked = np.maximum(track(x, y, STACK_TRACKS, 0.7), track(-x, -y, STACK_TRACKS, 0.7))
    bare = ease(5.8, 7.9, np.hypot(x, y) + 0.6 * value_noise(x, y, 1.9, 39) + 0.6 * value_noise(-x, -y, 1.9, 39))
    return np.stack([walked, 0.4 * (1 - walked) * (1 - bare), bare], -1)


def bare_paint(x, y):
    return np.stack([x * 0, 0.3 + x * 0, 0.75 + 0.25 * value_noise(x, y, 5, 40)], -1)


mesa = pillar("Mesa", 3.0, mesa_radius, mesa_top, 330, 74, 60.0, centre=(MESA_X, 0.0))
stack = pillar("Stack", 11.0, stack_radius, stack_top, 110, 22, 55.0, 0.06)
MESA_PIECES = cap(mesa, "Ground", mesa_paint, (2, 3), mesa_top) + cliff(mesa, 0.15, (0.10, 0.5), -39.0, 1.0, 1.0, 12, 2)
STACK_PIECES = cap(stack, "Ground", stack_paint, slope=stack_top) + cliff(stack, 0.13, (0.10, 0.5), -39.0, 0.9, 0.9, 5, 2)
for rock, name in ((mesa, "MesaSolid"), (stack, "StackSolid")):  # What they collide with. Never drawn, but navigation overlooks it without a mesh.
    module(name)
    collide(rock["verts"].tolist(), rock["faces"].tolist())
    ROCKS[name] = (rock["verts"], rock["faces"], np.broadcast_to((0.0, 0.0, 1.0), (len(rock["faces"]), 3, 3)), np.zeros((len(rock["verts"]), 3)), "Ground")


def butte(seed, size):
    """An outline with bays and corners, and a level top that steps down in places."""
    def outline(a):
        c, s = math.cos(a), math.sin(a)
        wide = 1 + 0.30 * mnoise.noise(Vector((c * 1.3, s * 1.3, seed))) + 0.13 * mnoise.noise(Vector((c * 3.4, s * 3.4, seed + 5)))
        return size * wide * (1 + 0.18 * math.cos(2 * a + seed))

    def ground(x, y):
        lift = rough(x, y, size * 0.9, seed)
        return size * (0.10 * math.floor(lift * 4 + 0.5) / 2 + 0.012 * rough(x, y, size * 0.2, seed + 3))
    return outline, ground


SPIRES = {}
for name, seed, size, flare in (("SpireA", 21.0, 9.0, 0.10), ("SpireB", 34.0, 16.0, 0.16), ("SpireC", 47.0, 26.0, 0.20), ("SpireD", 63.0, 20.0, 0.13)):
    rock = pillar(name, seed, *butte(seed, size), 120, 16, 130.0, flare)
    scale = size / 5.2
    SPIRES[name] = cap(rock, "Rock", bare_paint) + cliff(rock, size * 0.026, (size * 0.018, size * 0.05), {"SpireA": -34.0, "SpireB": -58.0, "SpireC": -125.0, "SpireD": -90.0}[name], scale, 1.0, 1, 1)
rock = pillar("TerminalRock", 58.0, lambda a: 25.0 + 2.5 * mnoise.noise(Vector((math.cos(a) * 1.6, math.sin(a) * 1.6, 5.0))), lambda x, y: 0.3 * rough(x, y, 4.0), 140, 20, 80.0, 0.12)
TERMINAL_PIECES = cap(rock, "Ground", bare_paint) + cliff(rock, 0.3, (0.2, 0.6), -48.0, 2.0, 1.0, 5, 1)

# ---------------------------------------------------------------- Cloud
module("CloudSea")


def old_cloud(x, y):
    return 5.0 * rough(x, y, 60.0, 2.0) + 2.2 * rough(x, y, 21.0, 4.0) + 0.9 * rough(x, y, 8.0, 6.0)


steps = np.sinh(np.linspace(-6.4, 6.4, 421)) / math.sinh(6.4) * 12000.0
gx, gy = np.meshgrid(steps, steps, indexing="ij")
far = np.hypot(gx, gy)
gz = np.vectorize(old_cloud)(gx, gy)
puff = np.zeros(gx.shape)  # Round heads with creases between, on heads on heads.
for size, tall, seed in ((190.0, 11.0, 1), (80.0, 5.5, 2), (31.0, 2.6, 3), (12.0, 1.15, 4), (5.0, 0.42, 5)):
    seen = 1 - ease(size * 9, size * 22, far)  # No finer than the grid out there.
    near = ease(45, 260, far) if size > 40 else 1
    lump = np.minimum(np.abs(value_noise(gx + 0.3 * gy, gy, size, seed)), np.abs(value_noise(gx - 0.4 * gy + 50, gy + 0.2 * gx, size * 1.3, seed + 20))) * 2.2
    puff += (np.sqrt(np.clip(lump, 0, 1.4)) - 0.62) * tall * seen * near
top = gz + puff
n = len(steps)
index = np.arange(n - 1)[:, None] * n + np.arange(n - 1)[None]
faces = np.stack([np.stack([index, index + n, index + n + 1], -1), np.stack([index, index + n + 1, index + 1], -1)], 2).reshape(-1, 3)
points = np.stack([gx, gy, top], -1).reshape(-1, 3)
hollow = np.clip(0.5 + (top - blur(top, 4)) / 3.0, 0, 1)
ROCKS["CloudSea"] = (points, faces, shaded(points, faces, 80), np.stack([hollow, np.clip(0.5 + top / 14, 0, 1), far * 0], -1).reshape(-1, 3), "Cloud")
near = np.arange(-150.0, 150.1, 2.5).tolist()  # What the bodies of the fallen lie on: a little under the top, so they sink in.
n = len(near)
collide([(x, y, old_cloud(x, y) - 0.35) for x in near for y in near],
        [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)])

# ---------------------------------------------------------------- Walls holding up the terraces (in place, west)
module("Walls")
solid_box(-26.9, -25.5, -16.2, 1.0, LEDGE_Z - 1, 0.12)  # Behind the ledge.
slab([(-26.9, 1.0, LEDGE_Z - 1), (-25.5, 1.0, LEDGE_Z - 1), (-25.5, 10.6, -1.0), (-26.9, 10.6, -1.0)],
     [(-26.9, 1.0, 0.12), (-25.5, 1.0, 0.12), (-25.5, 10.6, 0.12), (-26.9, 10.6, 0.12)])
solid_box(-25.5, -16.6, -16.2, -14.8, LEDGE_Z - 1, 0.12)  # Its south end.
ashlar(-25.85, -25.5, -14.8, 10.6, LEDGE_Z - 0.4, -0.06, long=(0.6, 1.3))
ashlar(-25.5, -16.6, -15.15, -14.8, LEDGE_Z - 0.4, -0.06, long=(0.6, 1.3))
ashlar(-16.95, -16.6, -16.2, -15.15, LEDGE_Z - 0.4, -0.06)
flags(-26.9, -25.5, -16.2, 10.6, 0.12, 0.7, "AshlarDark", 0.18)
flags(-25.5, -16.6, -16.2, -14.8, 0.12, 0.7, "AshlarDark", 0.18)
for y in (-10.8, -6.2, 1.2, 5.6):  # Drains through it, and the stains' cause.
    lathe((-25.52, y, -1.1 if y < 2 else -0.9), (1, 0, 0), [(0, 0.075), (0.10, 0.08), (0.105, 0.075), (0.105, 0.06), (0.02, 0.055)], "SteelDark", 20, caps=(False, False))
    lathe((-25.49, y, -1.1 if y < 2 else -0.9), (1, 0, 0), [(0, 0.058), (0.02, 0.058)], "Black", 20)
for y0, y1 in ((-9.5, -4.0), (-1.0, 5.0)):  # Parapets: cover on the terrace over it.
    coped(-26.9, -26.3, y0, y1, 0.12, 1.1, 1.22)
slab([(-43.0, 11.3, -1), (-36.0, 11.3, -1), (-36.0, 12.7, -1), (-43.0, 12.7, -1)],  # Under the shoulder.
     [(-43.0, 11.3, 0.1), (-36.0, 11.3, SHOULDER_Z + 0.12), (-36.0, 12.7, SHOULDER_Z + 0.12), (-43.0, 12.7, 0.1)])
rake = lambda x: 0.1 + (SHOULDER_Z + 0.02) * (x + 43.0) / 7.0
ashlar(-43.0, -36.0, 11.3, 11.65, -0.4, SHOULDER_Z + 0.12, top=lambda x: rake(x) - 0.15)
for k in range(7):  # Its raking coping.
    a, b = -43.0 + k + 0.003, -42.0 + k - 0.003
    block([(a, 11.3, rake(a) - 0.16), (b, 11.3, rake(b) - 0.16), (b, 12.7, rake(b) - 0.16), (a, 12.7, rake(a) - 0.16)],
          [(a, 11.3, rake(a)), (b, 11.3, rake(b)), (b, 12.7, rake(b)), (a, 12.7, rake(a))], "AshlarDark", 0.025, col=False)
solid_box(-36.0, -16.7, 11.3, 12.7, -1, SHOULDER_Z + 0.12)
ashlar(-36.0, -16.7, 11.3, 11.65, -0.6, SHOULDER_Z - 0.06, long=(0.6, 1.3))
ashlar(-17.05, -16.7, 11.65, 12.7, -0.6, SHOULDER_Z - 0.06)
flags(-36.0, -16.7, 11.3, 12.7, SHOULDER_Z + 0.12, 0.7, "AshlarDark", 0.18)
for x0, x1 in ((-33.5, -28.0), (-21.5, -17.0)):
    coped(x0, x1, 11.4, 12.0, SHOULDER_Z + 0.12, SHOULDER_Z + 1.1, SHOULDER_Z + 1.22)
flight(-25.5, -23.3, -3.6, -13.0, LEDGE_Z, 0.12, 30, LEDGE_Z - 1)  # The stair up from the ledge.
solid_box(-25.5, -23.3, -14.8, -13.0, LEDGE_Z - 1, 0.12)
ashlar(-23.62, -23.3, -14.8, -13.0, LEDGE_Z - 0.4, -0.06)
flags(-25.5, -23.3, -14.8, -13.0, 0.12, 0.8, "Ashlar", 0.18)
for y, z0, z1 in ((-15.5, LEDGE_Z - 2.6, 0.12), (12.0, -2.8, SHOULDER_Z + 0.12)):  # Piers where they meet the edge, over the step in the rock.
    ashlar(-17.15, -16.0, y - 0.78, y + 0.78, z0, z1 - 0.2)
    box(-17.2, -15.95, y - 0.83, y + 0.83, z1 - 0.2, z1 + 0.005, "AshlarDark", 0.03, col=False)
railing((-23.4, -5.0, LEDGE_Z + 0.75), (-23.4, -13.0, 0.12), "SteelRed")
railing((-23.4, -13.0, 0.12), (-23.4, -14.8, 0.12), "SteelRed")

# ---------------------------------------------------------------- Winding house (origin at its middle, front +X)
module("House")
W, D, H, TH = 6.0, 7.0, 3.5, 0.45
ROOF, IN = H + 0.35, 0.05  # The plaster's thickness.
solid_box(-W - 0.5, W + 0.5, -D - 0.5, D + 0.5, -1.0, 0.15)
flags(-W + 0.05, W - 0.05, -D + 0.05, D - 0.05, 0.15, 1.1, "Concrete")
for x0, x1, y0, y1 in ((-W - 0.5, W + 0.5, -D - 0.5, -D + 0.05), (-W - 0.5, W + 0.5, D - 0.05, D + 0.5), (-W - 0.5, -W + 0.05, -D + 0.05, D - 0.05), (W - 0.05, W + 0.5, -D + 0.05, D - 0.05)):
    coping(x0, x1, y0, y1, -0.3, 0.15, "AshlarDark", 1.3)
solid_box(-W, -W + TH, -D, D, 0.15, H)
ashlar(-W, -W + TH - IN, -D, D, 0.15, H)
box(-W + TH - IN, -W + TH, -D + TH, D - TH, 0.15, H, "Plaster", 0.004, col=False)
WINDOWS = ((-5.6, -3.2), (-1.2, 1.2), (3.2, 5.6))
PIERS = ((-D, -5.6), (-3.2, -1.2), (1.2, 3.2), (5.6, D))
for y0, y1, z0, z1 in [(-D, D, 0.15, 1.15), (-D, D, 2.25, H)] + [(*pier, 1.15, 2.25) for pier in PIERS]:
    solid_box(W - TH, W, y0, y1, z0, z1)
    ashlar(W - TH + IN, W, y0, y1, z0, z1, long=(0.45, 0.95))
    box(W - TH, W - TH + IN, max(y0, -D + TH), min(y1, D - TH), z0, z1, "Plaster", 0.004, col=False)
for y in (-4.4, 0.0, 4.4):  # Sills, lintels and timber frames.
    solid_box(W - 0.02, W + 0.14, y - 1.35, y + 1.35, 1.03, 1.15)
    box(W - TH - 0.03, W + 0.14, y - 1.35, y + 1.35, 1.03, 1.15, "AshlarDark", 0.02, col=False)
    box(W - TH + 0.02, W + 0.03, y - 1.45, y + 1.45, 2.25, 2.5, "AshlarDark", 0.02, col=False)
    for a in (y - 1.2, y + 1.2):
        box(W - 0.27, W - 0.17, a - 0.035, a + 0.035, 1.14, 2.26, "Timber", 0.008, col=False)
    for z in (1.15, 2.25):
        box(W - 0.27, W - 0.17, y - 1.2, y + 1.2, z - 0.03, z + 0.03, "Timber", 0.008, col=False)
    for k in range(3):  # What's left of the shutters, folded back against the wall.
        for s in (-1, 1):
            a = y + s * (1.24 + 0.17 * k)
            if k < 2 or s > 0:
                box(W + 0.012, W + 0.035, *sorted((a, a + s * 0.163)), 1.17, 2.2, "Copper", 0.005, col=False)
    for s in (-1, 1):
        for z in (1.32, 2.04):
            box(W + 0.03, W + 0.045, *sorted((y + s * 1.2, y + s * 1.58)), z - 0.03, z + 0.03, "SteelDark", 0.004, col=False)
for s in (1, -1):
    outer, inner = s * D, s * (D - TH)
    y = sorted((outer, inner))
    lined, faced = sorted((inner, inner + s * IN)), sorted((outer, inner + s * IN))
    for x0, x1, z0, z1 in ((-W, 0.6, 0.15, H), (2.6, W, 0.15, H), (0.6, 2.6, 2.5, H)):
        solid_box(x0, x1, *y, z0, z1)
        a, b = max(x0, -W + TH - IN), min(x1, W - TH + IN)
        ashlar(a, b, *faced, z0, z1)
        box(max(x0, -W + TH), min(x1, W - TH), *lined, z0, z1, "Plaster", 0.004, col=False)
    solid_box(0.4, 2.8, *sorted((outer, s * (D + 0.14))), 2.5, 2.75)
    girder((0.4, s * (D + 0.07), 2.625), (2.8, s * (D + 0.07), 2.625), 0.17, "SteelRed", col=False)
    for x in (0.62, 2.58):  # The door's frame, and the door itself, slid aside on its rail.
        box(x - 0.03, x + 0.03, *sorted((outer + s * 0.02, inner - s * 0.02)), 0.15, 2.5, "Timber", 0.008, col=False)
    box(0.6, 2.6, *sorted((outer + s * 0.02, inner - s * 0.02)), 2.45, 2.51, "Timber", 0.008, col=False)
    box(0.5, 5.1, *sorted((s * (D + 0.05), s * (D + 0.075))), 2.80, 2.87, "SteelDark", 0.005, col=False)
    door = Matrix.Translation((3.9, s * (D + 0.05), 1.42)) @ Matrix.Rotation(math.radians(90), 4, "X") @ Matrix.Rotation(math.radians(90), 4, "Z")
    planks(door, (2.4, 2.1, 0.035), "Timber", 11, 0.006, 0.005, 0.003)
    for z in (0.5, 1.42, 2.34):
        box(2.86, 4.94, *sorted((s * (D + 0.066), s * (D + 0.09))), z - 0.07, z + 0.07, "Timber", 0.006, col=False)
    for x in (3.3, 4.5):
        box(x - 0.03, x + 0.03, *sorted((s * (D + 0.088), s * (D + 0.1))), 2.2, 2.9, "SteelDark", 0.004, col=False)
        lathe((x, s * (D + 0.06), 2.9), (0, s, 0), [(0, 0.06), (0.03, 0.06)], "SteelDark", 24)
    bulkhead((-1.2, s * D, 2.75), (0, s, 0))
solid_box(-W - 0.3, W + 0.4, -D - 0.3, D + 0.3, H, ROOF)
flags(-W, W, -D, D, ROOF, 1.0, "AshlarDark", 0.10)
for x0, x1, y0, y1 in ((-W - 0.3, W + 0.4, -D - 0.3, -D), (-W - 0.3, W + 0.4, D, D + 0.3), (-W - 0.3, -W, -D, D), (W, W + 0.4, -D, D)):  # The cornice.
    coping(x0, x1, y0, y1, H + 0.13, ROOF, "AshlarDark", 1.2)
    coping(x0 + (0.09 if x0 < -W else 0), x1 - (0.11 if x1 > W else 0), y0 + (0.09 if y0 < -D else 0), y1 - (0.09 if y1 > D else 0), H, H + 0.13, "Ashlar", 0.9)
box(-W + TH, W - TH, -D + TH, D - TH, H - 0.012, H + 0.1, "TimberDark", 0, col=False)
planks(Matrix.Translation((0, 0, H - 0.015)) @ Matrix.Rotation(math.radians(90), 4, "Z"), (2 * (D - TH), 2 * (W - TH), 0.03), "Timber", 44, 0.006, 0.004, 0.003)
for y in (-5.4, -2.7, -1.35, 1.35, 2.7, 5.4):  # Its beams.
    box(-W + TH, W - TH, y - 0.08, y + 0.08, H - 0.2, H - 0.02, "TimberDark", 0.012, col=False)
for y0, y1 in ((-D - 0.3, -1.6), (1.6, D + 0.3)):  # Crenel in the middle.
    solid_box(W, W + 0.4, y0, y1, ROOF, ROOF + 1.0)
    ashlar(W, W + 0.4, y0, y1, ROOF, ROOF + 0.88)
    coping(W, W + 0.4, y0, y1, ROOF + 0.88, ROOF + 1.0, "AshlarDark", 1.1)
for s in (1, -1):
    y = sorted((s * (D + 0.3), s * (D - 0.1)))
    solid_box(-1.0, W, *y, ROOF, ROOF + 1.0)
    ashlar(-1.0, W, *y, ROOF, ROOF + 0.88)
    coping(-1.0, W, *y, ROOF + 0.88, ROOF + 1.0, "AshlarDark", 1.1)
flight(-W - 2.9, -W - 0.3, -D - 2.6, 5.0, 0.05, ROOF, 22, -1.0)  # Up the back to the roof.
solid_box(-W - 2.9, -W - 0.3, 5.0, D + 0.3, -1.0, ROOF)
ashlar(-W - 2.9, -W - 0.3, 5.0, D + 0.3, -0.3, ROOF - 0.12)
flags(-W - 2.9, -W - 0.3, 5.0, D + 0.3, ROOF, 0.8, "AshlarDark", 0.12)
railing((-W - 2.8, -2.0, 2.0), (-W - 2.8, 5.0, ROOF), "SteelRed")
railing((-W - 2.8, 5.0, ROOF), (-W - 2.8, D + 0.2, ROOF), "SteelRed")
railing((-W - 2.8, D + 0.2, ROOF), (-W - 0.4, D + 0.2, ROOF), "SteelRed")
# The machine: two great wheels on one shaft, and the switchgear.
solid_box(-3.6, 0.2, -1.3, 1.3, 0.15, 0.75)
box(-3.6, 0.2, -1.3, 1.3, 0.15, 0.66, "Concrete", 0.04, col=False)
box(-3.45, 0.05, -1.18, 1.18, 0.6, 0.75, "Concrete", 0.04, col=False)
for y in (-0.75, 0.75):
    ring = [Vector((-1.7 + 1.25 * math.cos(a), y, 1.85 + 1.25 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, 21)]
    for p, q in zip(ring, ring[1:]):
        beam(p, q, 0.24, 0.16, "SteelRed", show=False)
    hub = Vector((-1.7, y - 0.12, 1.85))
    lathe(hub, (0, 1, 0), [(0, 1.16), (0, 1.33), (0.02, 1.35), (0.05, 1.35), (0.085, 1.26), (0.155, 1.26), (0.19, 1.35), (0.22, 1.35), (0.24, 1.33), (0.24, 1.16), (0, 1.16)],
          "SteelRed", 96, caps=(False, False), edges=(1, 2, 6, 7))
    lathe(hub + Vector((0, -0.05, 0)), (0, 1, 0), [(0, 0.2), (0.02, 0.22), (0.32, 0.22), (0.34, 0.2)], "SteelRed", 40, edges=(0, 2))
    for k in range(8):
        a = math.radians(45 * k + 10)
        way = Vector((math.cos(a), 0, math.sin(a)))
        girder(hub + Vector((0, 0.12, 0)) + way * 0.2, hub + Vector((0, 0.12, 0)) + way * 1.18, 0.11, "SteelRed", col=False)
        bolt(hub + Vector((0, -0.05, 0)) + way * 0.16, (0, -1, 0), 0.016)
    lathe(hub + Vector((0, 0.085, 0)), (0, 1, 0), [(0, 1.24), (0, 1.285), (0.07, 1.285), (0.07, 1.24)], "SteelBare", 96, caps=(False, False))  # The rope in its groove.
    for x in (-3.0, -0.4):
        box(x - 0.1, x + 0.1, y - 0.09, y + 0.09, 0.74, 0.757, "SteelDark", 0.004, col=False)
        sweep([(x, y, 0.74), (x + (0.02 if x < -1 else -0.02), y, 1.85)], 0.022, "SteelBare", 10)
tube((-1.7, -1.2, 1.85), (-1.7, 1.2, 1.85), 0.14, "SteelDark", 10)
for s in (-1, 1):  # Its bearings.
    block([(-2.0, s * 1.1 - 0.09, 0.74), (-1.4, s * 1.1 - 0.09, 0.74), (-1.4, s * 1.1 + 0.09, 0.74), (-2.0, s * 1.1 + 0.09, 0.74)],
          [(-1.87, s * 1.1 - 0.07, 1.75), (-1.53, s * 1.1 - 0.07, 1.75), (-1.53, s * 1.1 + 0.07, 1.75), (-1.87, s * 1.1 + 0.07, 1.75)], "SteelDark", 0.012, col=False)
    lathe((-1.7, s * 1.1 - 0.1, 1.85), (0, 1, 0), [(0, 0.2), (0.015, 0.215), (0.185, 0.215), (0.2, 0.2)], "SteelDark", 32, edges=(0, 2))
    for x in (-1.95, -1.45):
        bolt((x, s * 1.22, 0.75), UP, 0.02)
    lathe((-1.7, s * 1.1, 2.06), UP, [(0, 0.03), (0.05, 0.03), (0.055, 0.045), (0.09, 0.045), (0.1, 0.035)], "Brass", 16)
solid_box(-5.4, -4.4, 2.6, 5.4, 0.15, 1.9)
box(-5.4, -4.42, 2.6, 5.4, 0.15, 1.9, "Copper", 0.015, col=False)
for k in range(4):  # Its back, riveted.
    a = 2.6 + 0.7 * k
    box(-5.42, -5.395, a + 0.02, a + 0.68, 0.25, 1.84, "Copper", 0.006, col=False)
    rivets([(-5.42, a + 0.08 + 0.18 * i, z) for i in range(4) for z in (0.31, 1.78)], (-1, 0, 0), 0.01, "Copper")
    for z in (1.35, 1.41, 1.47, 1.53):
        box(-5.424, -5.41, a + 0.16, a + 0.54, z, z + 0.022, "Black", 0, col=False)
for k in range(4):  # Doors, dials, levers and vents.
    a, b = 2.62 + 0.695 * k, 2.62 + 0.695 * (k + 1) - 0.02
    box(-4.43, -4.40, a, b, 0.28, 1.86, "Copper" if k != 2 else "SteelDark", 0.006, col=False)
    lathe((-4.402, (a + b) / 2, 1.58), (1, 0, 0), [(0, 0.12), (0.02, 0.12), (0.028, 0.105)], "Brass", 28)
    lathe((-4.373, (a + b) / 2, 1.58), (1, 0, 0), [(0, 0.1), (0.002, 0.1)], "Marking", 28)
    way = Vector((0, math.cos(0.8 + k * 0.6), math.sin(0.8 + k * 0.6)))
    beam(Vector((-4.368, (a + b) / 2, 1.555)), Vector((-4.368, (a + b) / 2, 1.555)) + way * 0.075, 0.008, 0.008, "Black", 0, col=False)
    for z in (0.42, 0.47, 0.52, 0.57):
        box(-4.402, -4.39, a + 0.12, b - 0.12, z, z + 0.018, "Black", 0, col=False)
    box(-4.402, -4.385, b - 0.09, b - 0.05, 0.98, 1.16, "SteelBare", 0.004, col=False)
    if k in (0, 3):
        sweep([(-4.41, (a + b) / 2, 0.95), (-4.27, (a + b) / 2, 1.16)], 0.012, "SteelBare", 10)
        lathe((-4.275, (a + b) / 2, 1.15), (0.14, 0, 0.21), [(0, 0.02), (0.02, 0.03), (0.05, 0.03), (0.07, 0.015)], "Black", 16)
for y in (3.0, 3.25, 4.9):  # Conduits up the wall and along the beams.
    pipe_run(bend((-5.25, y, 1.88), (-5.25, y, H - 0.26), (-2.0, y * 0.3 + 0.35, H - 0.26), 0.14), 0.024, "SteelDark")
for y in (-4.0, 4.0):
    pendant((0, y, 2.95), H, "Copper")
for z in (1.5,):  # Notices, a shelf of tools and a bench under the back wall.
    box(-W + TH, -W + TH + 0.02, -3.3, -2.3, z, z + 0.7, "Timber", 0.005, col=False)
    box(-W + TH + 0.018, -W + TH + 0.024, -3.22, -2.85, z + 0.08, z + 0.6, "Marking", 0, col=False)
    box(-W + TH + 0.018, -W + TH + 0.024, -2.75, -2.4, z + 0.2, z + 0.62, "Marking", 0, col=False)
for k in range(5):
    lathe((-W + TH, -1.7 + 0.28 * k, 1.95), (1, 0, 0), [(0, 0.012), (0.09, 0.012), (0.1, 0.02)], "SteelDark", 10)
    if k != 3:
        sweep(arc((-W + TH + 0.06, -1.7 + 0.28 * k, 1.83), (0, 1, 0), (0, 0, 1), 0.105, 0, 340, 20), 0.012, "SteelBare" if k % 2 else "Timber", 8)
# A chimney on the roof: cover up there.
solid_box(-3.4, -1.8, -4.4, -2.8, ROOF, ROOF + 4.6)
ashlar(-3.4, -1.8, -4.4, -2.8, ROOF, ROOF + 4.6, long=(0.45, 0.8))
for z in (0.0, 3.6):
    box(-3.46, -1.74, -4.46, -2.74, ROOF + z, ROOF + z + 0.16, "AshlarDark", 0.025, col=False)
solid_box(-3.55, -1.65, -4.55, -2.65, ROOF + 4.6, ROOF + 4.9)
coping(-3.55, -1.65, -4.55, -3.6, ROOF + 4.6, ROOF + 4.9, "AshlarDark", 1.0)
coping(-3.55, -1.65, -3.6, -2.65, ROOF + 4.6, ROOF + 4.9, "AshlarDark", 1.0)
for x in (-3.0, -2.2):
    lathe((x, -3.6, ROOF + 4.88), UP, [(0, 0.24), (0.08, 0.24), (0.1, 0.2), (0.62, 0.165), (0.64, 0.2), (0.72, 0.2), (0.72, 0.13), (0.1, 0.14)], "SteelRed", 28, caps=(False, True), edges=(4, 5))
solid_box(1.0, 2.2, 2.2, 4.4, ROOF, ROOF + 1.15)  # A water tank.
for y in (2.45, 3.3, 4.15):
    box(1.02, 2.18, y - 0.09, y + 0.09, ROOF, ROOF + 0.16, "TimberDark", 0.012, col=False)
box(1.0, 2.2, 2.2, 4.4, ROOF + 0.15, ROOF + 1.11, "Copper", 0.03, col=False)
box(0.985, 2.215, 2.185, 4.415, ROOF + 1.05, ROOF + 1.15, "Copper", 0.012, col=False)
for x, way in ((1.0, -1), (2.2, 1)):
    for k in range(4):
        y = 2.2 + 2.2 * (k + 0.5) / 4
        box(*sorted((x, x + way * 0.02)), y - 0.03, y + 0.03, ROOF + 0.17, ROOF + 1.05, "Copper", 0.005, col=False)
        rivets([(x + way * 0.02, y, ROOF + 0.24 + 0.107 * i) for i in range(8)], (way, 0, 0), 0.011, "Copper")
for y, way in ((2.2, -1), (4.4, 1)):
    rivets([(1.08 + 0.13 * i, y, ROOF + z) for i in range(9) for z in (0.22, 0.98)], (0, way, 0), 0.011, "Copper")
lathe((1.6, 3.7, ROOF + 1.14), UP, [(0, 0.24), (0.02, 0.24), (0.03, 0.22), (0.05, 0.05), (0.07, 0.04)], "Copper", 32)
pipe_run(bend((1.0, 2.6, ROOF + 0.3), (0.6, 2.6, ROOF + 0.3), (0.6, 2.6, ROOF - 0.05), 0.12), 0.04, "SteelDark", [((0.9, 2.6, ROOF + 0.3), (1, 0, 0))])
for y in (-D - 0.36, D + 0.36):  # Downpipes.
    pipe_run([(-W + 0.6, y, ROOF - 0.12), (-W + 0.6, y, 0.2)], 0.05, "SteelRed", (), [((-W + 0.6, y, z), UP) for z in (0.6, 1.9, 3.1)])

# ---------------------------------------------------------------- Shelter (origin at its middle, open to +X)
module("Shelter")
solid_box(-2.6, 2.8, -4.2, 4.2, -1.0, 0.14)
flags(-2.3, 2.5, -3.9, 3.9, 0.14, 0.9, "Ashlar")
for x0, x1, y0, y1 in ((-2.6, 2.8, -4.2, -3.9), (-2.6, 2.8, 3.9, 4.2), (-2.6, -2.3, -3.9, 3.9), (2.5, 2.8, -3.9, 3.9)):
    coping(x0, x1, y0, y1, -0.4, 0.14, "AshlarDark", 1.3)
solid_box(-2.4, -2.0, -4.0, 4.0, 0.14, 2.7)
ashlar(-2.4, -2.05, -4.0, 4.0, 0.14, 2.7)
box(-2.05, -2.0, -3.6, 3.6, 0.14, 2.7, "Plaster", 0.004, col=False)
box(-2.0, -1.985, -3.6, 3.6, 0.14, 1.12, "Copper", 0.004, col=False)  # Painted boarding below, with a rail.
box(-2.0, -1.965, -3.6, 3.6, 1.1, 1.16, "Timber", 0.006, col=False)
for k in range(29):
    box(-1.987, -1.982, -3.5 + 0.25 * k - 0.005, -3.5 + 0.25 * k + 0.005, 0.16, 1.1, "Black", 0, col=False)
for s in (1, -1):
    outer, inner = s * 4.0, s * 3.6
    y, lined, faced = sorted((outer, inner)), sorted((inner, inner + s * IN)), sorted((outer, inner + s * IN))
    for x0, x1, z0, z1 in ((-2.4, 0.2, 0.14, 1.1), (-2.4, 0.2, 2.0, 2.7), (-2.4, -1.4, 1.1, 2.0), (-0.4, 0.2, 1.1, 2.0)):
        solid_box(x0, x1, *y, z0, z1)
        ashlar(max(x0, -2.05), x1, *faced, z0, z1)
        box(max(x0, -2.0), x1 - 0.02, *lined, z0, z1, "Plaster", 0.004, col=False)
    box(-1.5, -0.3, *sorted((outer + s * 0.06, inner - s * 0.03)), 1.02, 1.11, "AshlarDark", 0.015, col=False)
    box(-1.6, -0.2, *sorted((outer + s * 0.03, inner - s * 0.005)), 1.99, 2.18, "AshlarDark", 0.015, col=False)
    for x in (-1.4, -0.4):
        box(x - 0.03, x + 0.03, *sorted((outer - s * 0.1, outer - s * 0.2)), 1.1, 2.0, "Timber", 0.006, col=False)
    beam((2.3, s * 3.7, 0.14), (2.3, s * 3.7, 2.75), 0.22, 0.22, "Timber", show=False)
    box(2.19, 2.41, s * 3.7 - 0.11, s * 3.7 + 0.11, 0.3, 2.72, "Timber", 0.025, col=False)
    box(2.15, 2.45, s * 3.7 - 0.15, s * 3.7 + 0.15, 0.12, 0.32, "AshlarDark", 0.025, col=False)
    for way, start in (((-1, 0), (2.3, s * 3.7)), ((0, -s), (2.3, s * 3.7))):  # Braces.
        a, b = Vector((start[0] + way[0] * 0.08, start[1] + way[1] * 0.08, 2.15)), Vector((start[0] + way[0] * 0.62, start[1] + way[1] * 0.62, 2.68))
        beam(a, b, 0.09, 0.09, "Timber", 0.01, col=False)
low = [(-2.9, -4.5, 2.7), (3.1, -4.5, 2.7), (3.1, 4.5, 2.7), (-2.9, 4.5, 2.7)]
high = [(-2.9, -4.5, 2.95), (3.1, -4.5, 3.5), (3.1, 4.5, 3.5), (-2.9, 4.5, 2.95)]
slab(low, high)
pitch = lambda x: 2.95 + 0.55 * (x + 2.9) / 6.0
planks(Matrix.Translation((0.1, 0, 2.715)), (5.9, 8.9, 0.03), "Timber", 44, 0.006, 0.004, 0.003)  # Its ceiling, eaves and sheets.
for x0, x1, y0, y1 in ((-2.88, -2.84, -4.48, 4.48), (3.04, 3.08, -4.48, 4.48)):
    box(x0, x1, y0, y1, 2.7, pitch(x0) - 0.04, "Timber", 0.008, col=False)
for y in (-4.48, 4.44):
    block([(-2.88, y, 2.7), (3.08, y, 2.7), (3.08, y + 0.04, 2.7), (-2.88, y + 0.04, 2.7)],
          [(-2.88, y, pitch(-2.88) - 0.04), (3.08, y, pitch(3.08) - 0.04), (3.08, y + 0.04, pitch(3.08) - 0.04), (-2.88, y + 0.04, pitch(-2.88) - 0.04)], "Timber", 0.006, col=False)
for k in range(15):
    a, b = -4.52 + 9.04 * k / 15, -4.52 + 9.04 * (k + 1) / 15
    block([(-2.93, a, pitch(-2.93) - 0.05), (3.13, a, pitch(3.13) - 0.05), (3.13, b, pitch(3.13) - 0.05), (-2.93, b, pitch(-2.93) - 0.05)],
          [(-2.93, a, pitch(-2.93) - 0.01), (3.13, a, pitch(3.13) - 0.01), (3.13, b, pitch(3.13) - 0.01), (-2.93, b, pitch(-2.93) - 0.01)], "Copper", 0.004, col=False)
    beam((-2.93, a, pitch(-2.93) + 0.005), (3.13, a, pitch(3.13) + 0.005), 0.035, 0.05, "Copper", 0.008, col=False)
gutter = [(0.07 * math.cos(math.radians(t)), 0.07 * math.sin(math.radians(t))) for t in range(180, 361, 20)] + [(0.062 * math.cos(math.radians(t)), 0.062 * math.sin(math.radians(t))) for t in range(360, 179, -20)]
extrude(gutter, Matrix.Translation((-2.99, 0, 2.93)) @ Matrix.Rotation(math.radians(90), 4, "Z"), 9.04, "Copper")
pipe_run([(-2.99, 4.2, 2.88), (-2.99, 4.2, 2.7), (-2.47, 4.05, 2.45), (-2.47, 4.05, 0.15)], 0.04, "Copper")
solid_box(-1.95, -1.45, -3.0, 3.0, 0.45, 0.57)  # The bench.
for k in range(4):
    box(-1.945 + 0.125 * k, -1.835 + 0.125 * k, -3.0, 3.0, 0.515, 0.57, "Timber", 0.012, col=False)
for y in (-2.6, 0.0, 2.6):
    solid_box(-1.9, -1.5, y - 0.06, y + 0.06, 0.14, 0.45)
    box(-1.93, -1.47, y - 0.03, y + 0.03, 0.46, 0.515, "SteelDark", 0.008, col=False)
    for x in (-1.86, -1.54):
        sweep([(x, y, 0.47), (x * 0.99 - 0.01, y, 0.3), (x, y, 0.16)], 0.022, "SteelDark", 12)
        box(x - 0.05, x + 0.05, y - 0.04, y + 0.04, 0.14, 0.155, "SteelDark", 0.004, col=False)
    sweep([(-1.86, y, 0.24), (-1.7, y, 0.36), (-1.54, y, 0.24)], 0.014, "SteelDark", 10)
solid_box(0.9, 1.3, -1.6, 1.6, 0.14, 1.15)  # Turnstile wall: cover in the opening.
ashlar(0.9, 1.3, -1.6, 1.6, 0.14, 1.03)
coping(0.88, 1.32, -1.62, 1.62, 1.03, 1.15, "AshlarDark", 1.1)
bulkhead((-0.5, 0, 2.7), -UP)
box(-1.985, -1.955, -1.5, 1.5, 1.95, 2.4, "Copper", 0.008, col=False)  # Signs.
text("NEXT CAR  4 MIN", 0.24, facing(Vector((-1.955, 0, 2.17)), 180), "Marking", 0.003)
box(-1.985, -1.965, 2.0, 2.9, 1.35, 2.35, "Timber", 0.006, col=False)
box(-1.967, -1.96, 2.08, 2.82, 1.43, 2.27, "Marking", 0, col=False)
for k in range(9):
    box(-1.961, -1.957, 2.16, 2.74 - 0.13 * (k * 7 % 4), 2.13 - 0.075 * k, 2.155 - 0.075 * k, "Black", 0, col=False)

# ---------------------------------------------------------------- Causeway (in place, west)
module("Causeway")
deck_low = [(-18.2, -6.6, -6.2), (-7.0, -6.6, -5.7), (-7.0, -3.4, -5.7), (-18.2, -3.4, -6.2)]
deck_high = [(-18.2, -6.6, LEDGE_Z + 0.06), (-7.0, -6.6, STACK_Z + 0.06), (-7.0, -3.4, STACK_Z + 0.06), (-18.2, -3.4, LEDGE_Z + 0.06)]
slab(deck_low, deck_high)
face = lambda x: LEDGE_Z + 0.06 + 0.5 * (x + 18.2) / 11.2
under = lambda x: -6.2 + 0.5 * (x + 18.2) / 11.2
for k in range(12):  # Its paving, over a string course and walls on either side.
    a, b = -18.2 + 11.2 * k / 12 + 0.004, -18.2 + 11.2 * (k + 1) / 12 - 0.004
    split = -5.0 + parts.current.rng.uniform(-0.5, 0.5)
    for c, d in ((-6.6, split - 0.004), (split + 0.004, -3.4)):
        block([(a, c, face(a) - 0.16), (b, c, face(b) - 0.16), (b, d, face(b) - 0.16), (a, d, face(a) - 0.16)],
              [(a, c, face(a)), (b, c, face(b)), (b, d, face(b)), (a, d, face(a))], "Ashlar", 0.02, col=False)
    for c, d in ((-6.6, -6.25), (-3.75, -3.4)):
        for row in range(3):
            lift = lambda x, t: under(x) + (face(x) - 0.17 - under(x)) * t / 3
            for p, q in ((a, (a + b) / 2 - 0.004), ((a + b) / 2 + 0.004, b)) if row % 2 else ((a, b),):
                block([(p, c, lift(p, row) + 0.004), (q, c, lift(q, row) + 0.004), (q, d, lift(q, row) + 0.004), (p, d, lift(p, row) + 0.004)],
                      [(p, c, lift(p, row + 1)), (q, c, lift(q, row + 1)), (q, d, lift(q, row + 1)), (p, d, lift(p, row + 1))], "Ashlar" if row else "AshlarDark", 0.014, col=False)
drop = lambda t: -6.0 - 4.0 * abs(2 * t - 1) ** 2.4
for i in range(10):  # The arch.
    t0, t1 = i / 10, (i + 1) / 10
    x0, x1 = -17.4 + 10.0 * t0, -17.4 + 10.0 * t1
    slab([(x0, -6.2, drop(t0) - 0.2), (x1, -6.2, drop(t1) - 0.2), (x1, -3.8, drop(t1) - 0.2), (x0, -3.8, drop(t0) - 0.2)],
         [(x0, -6.2, -5.9), (x1, -6.2, -5.9), (x1, -3.8, -5.9), (x0, -3.8, -5.9)])
inside = [Vector((-17.4 + 10.0 * i / 60, 0, drop(i / 60) - 0.2)) for i in range(61)]
run = [0.0]
for p, q in zip(inside, inside[1:]):
    run.append(run[-1] + (q - p).length)
STONES = 25
edge_at = [Vector([np.interp(run[-1] * k / STONES, run, [p[c] for p in inside]) for c in range(3)]) for k in range(STONES + 1)]
out_at = []
for k in range(STONES + 1):
    along_arch = (edge_at[min(k + 1, STONES)] - edge_at[max(k - 1, 0)]).normalized()
    out_at.append(edge_at[k] + Vector((-along_arch.z, 0, along_arch.x)) * 0.42)
for k in range(STONES):  # Wedge-shaped stones round it, and the vault between.
    a, b, c, d = edge_at[k], edge_at[k + 1], out_at[k + 1], out_at[k]
    for y0, y1, name in ((-6.26, -5.7, "AshlarDark"), (-5.69, -4.31, "Ashlar"), (-4.3, -3.74, "AshlarDark")):
        gap = (b - a) * 0.012
        at_y = lambda p, y: Vector((p.x, y, min(p.z, -5.75)))
        block([at_y(a + gap, y0), at_y(b - gap, y0), at_y(b - gap, y1), at_y(a + gap, y1)], [at_y(d + gap, y0), at_y(c - gap, y0), at_y(c - gap, y1), at_y(d + gap, y1)], name, 0.016, col=False)
for x0, x1 in ((-17.4, -12.45), (-12.35, -7.4)):  # The walls over it.
    left = x0 < -15
    for row in range(12):
        za, zb = -5.95 - 0.36 * (row + 1), -5.95 - 0.36 * row
        spans = [x for x in np.linspace(x0, x1, 80) if drop((x + 17.4) / 10) + 0.12 < za]
        if len(spans) > 3:
            p, q = (x0, max(spans)) if left else (min(spans), x1)
            joints = cuts(p, q, 0.45, 0.95, parts.current.rng)
            for a, b in zip(joints, joints[1:]):
                box(a + 0.004, b - 0.004, -6.2, -3.8, za + 0.003, zb - 0.003, "Ashlar", 0.014, col=False)
for x0, x1 in ((-17.4, -12.4), (-12.4, -7.0)):
    for k in range(6):
        a, b = x0 + (x1 - x0) * k / 6 + 0.004, x0 + (x1 - x0) * (k + 1) / 6 - 0.004
        block([(a, -6.22, -5.98), (b, -6.22, -5.98), (b, -3.78, -5.98), (a, -3.78, -5.98)],
              [(a, -6.22, under(a) + 0.02), (b, -6.22, under(b) + 0.02), (b, -3.78, under(b) + 0.02), (a, -3.78, under(a) + 0.02)], "Ashlar", 0.012, col=False)
# Its feet stand on piers bedded in the rock. In what it collides with too: it used to hang beside the mesa.
for x0, x1, xa, xb, z0 in ((-20.6, -17.3, -20.6, -17.0, -12.2), (-7.5, -5.4, -7.8, -5.4, -11.6)):
    slab([(x0, -6.3, z0), (x1, -6.3, z0), (x1, -3.7, z0), (x0, -3.7, z0)], [(x0, -6.3, -5.9), (x1, -6.3, -5.9), (x1, -3.7, -5.9), (x0, -3.7, -5.9)])
    ashlar(x0, x1, -6.3, -3.7, z0, -6.05, long=(0.6, 1.1))
    slab([(xa, -6.4, -10.65), (xb, -6.4, -10.65), (xb, -3.6, -10.65), (xa, -3.6, -10.65)], [(xa, -6.4, -10.2), (xb, -6.4, -10.2), (xb, -3.6, -10.2), (xa, -3.6, -10.2)])
    box(xa, xb, -6.4, -3.6, -10.65, -10.2, "AshlarDark", 0.04, col=False)
for y in (-6.6, -3.75):
    for x0, x1 in ((-15.6, -13.2), (-10.8, -8.4)):
        solid_box(x0, x1, y, y + 0.35, -5.2, -3.95)
        ashlar(x0, x1, y, y + 0.35, -5.2, -4.07)
        coping(x0, x1, y, y + 0.35, -4.07, -3.95, "AshlarDark", 1.2)

module("Anchor")  # A block that once held the ropes down, with a broken ring.
solid_box(-1.5, 1.5, -1.0, 1.0, -0.6, 1.5)
solid_box(-1.65, 1.65, -1.15, 1.15, 1.5, 1.72)
solid_box(-1.7, 1.7, -1.2, 1.2, -0.6, 0.3)
coping(-1.7, 1.7, -1.2, 0.0, -0.3, 0.3, "AshlarDark", 1.1)
coping(-1.7, 1.7, 0.0, 1.2, -0.3, 0.3, "AshlarDark", 1.1)
ashlar(-1.5, 1.5, -1.0, 1.0, 0.3, 1.5)
coping(-1.65, 1.65, -1.15, 0.0, 1.5, 1.72, "AshlarDark", 1.1)
coping(-1.65, 1.65, 0.0, 1.15, 1.5, 1.72, "AshlarDark", 1.1)
ring = arc((0, 0, 1.76), (1, 0, 0), (0, 0, 1), 0.75, -3, 183, 7)  # Set in the block. It used to float over it.
for p, q in zip(ring, ring[1:]):
    beam(p, q, 0.16, 0.16, "SteelRed", show=False)
lathe_ring = arc((0, 0, 1.76), (1, 0, 0), (0, 0, 1), 0.75, -5, 185, 48)
sweep(lathe_ring, 0.08, "SteelRed", 20)
for x in (-0.75, 0.75):
    box(x - 0.24, x + 0.24, -0.24, 0.24, 1.7, 1.745, "SteelDark", 0.008, col=False)
    lathe((x, 0, 1.74), UP, [(0, 0.15), (0.05, 0.13), (0.09, 0.105)], "SteelDark", 24, caps=(False, True))
    for u in (-0.17, 0.17):
        for v in (-0.17, 0.17):
            bolt((x + u, v, 1.745), UP, 0.022)
lathe((-0.15, 0, 2.51), (1, 0, 0), [(0, 0.085), (0.02, 0.115), (0.28, 0.115), (0.3, 0.085)], "SteelDark", 24, edges=(0, 2))  # A clamp, and the frayed end it holds.
for k in range(7):
    a = 2 * math.pi * k / 7
    spray = Vector((math.cos(a), math.sin(a), 0))
    sweep([(0.0, 0.1, 2.5), (0.04, 0.35, 2.42), Vector((0.08, 0.55, 2.2)) + spray * 0.02, Vector((0.1, 0.68, 1.95 + 0.02 * k)) + spray * (0.05 + 0.02 * k)], [0.012, 0.012, 0.01, 0.006], "SteelBare", 6)

module("LowWall")
solid_box(-2.2, 2.2, -0.28, 0.28, -0.4, 1.0)
solid_box(-2.3, 2.3, -0.36, 0.36, 1.0, 1.12)
ashlar(-2.2, 2.2, -0.28, 0.28, -0.3, 1.0)
coping(-2.3, 2.3, -0.36, 0.36, 1.0, 1.12, "AshlarDark", 1.1)

# ---------------------------------------------------------------- Footbridge (north, in place: west end high)
module("Bridge")
A, B = Vector((-BRIDGE_X, BRIDGE_Y, SHOULDER_Z + 0.08)), Vector((BRIDGE_X, BRIDGE_Y, 0.08))
at = lambda t: A + (B - A) * t
beam(at(0) - UP * 0.12, at(1) - UP * 0.12, 2.8, 0.24, "Timber", show=False)
deck, length = along(A, B), (B - A).length
planks(deck @ Matrix.Translation((0, 0, -0.03)) @ Matrix.Rotation(math.radians(90), 4, "Z"), (2.8, length, 0.06), "Timber", 170, 0.012, 0.008, 0.005)
for x in (-length / 2 + 0.05, length / 2 - 0.05):
    solid(deck @ Matrix.Translation((x, 0, 0.0)), (0.12, 2.7, 0.02), "SteelDark", 0.004, col=False)
for y in (-0.8, 0.8):
    for k in range(85):
        lathe(deck @ Vector((-length / 2 + length * (k + 0.5) / 85, y, -0.002)), UP, [(0, 0.012), (0.003, 0.009)], "SteelBare", 6, caps=(False, True))
NODES = 14
for y in (-0.7, 0.0, 0.7):
    girder(at(0) + Vector((0, y, -0.15)), at(1) + Vector((0, y, -0.15)), 0.16, "SteelRed", col=False)
bow = lambda t: 0.5 + 2.6 * 4 * t * (1 - t)
for i in range(1, NODES):
    girder(at(i / NODES) + Vector((0, -1.38, -0.33)), at(i / NODES) + Vector((0, 1.38, -0.33)), 0.2, "SteelRed", col=False)
    low = at(i / NODES) - UP * bow(i / NODES)
    girder(low + Vector((0, -1.4, 0)), low + Vector((0, 1.4, 0)), 0.12, "SteelRed", col=False)
    if i < NODES - 1:
        after = at((i + 1) / NODES) - UP * bow((i + 1) / NODES)
        angle_bar(low + Vector((0, -1.35, 0)), after + Vector((0, 1.35, 0)), 0.07)
        angle_bar(low + Vector((0, 1.35, 0.03)), after + Vector((0, -1.35, 0.03)), 0.07)
for s in (1, -1):
    off = Vector((0, s * 1.4, 0))
    railing(at(0.02) + off, at(0.98) + off, "SteelRed")
    beam(at(0) + off - UP * 0.3, at(1) + off - UP * 0.3, 0.16, 0.36, "SteelRed", show=False)
    girder(at(0) + off - UP * 0.3, at(1) + off - UP * 0.3, 0.36, "SteelRed", col=False, stiff=length / NODES / 2)
    beam(at(0) + off + UP * 0.012, at(1) + off + UP * 0.012, 0.17, 0.02, "SteelRed", 0.004, col=False)
    low = lambda t: at(t) + off - UP * bow(t)
    for i in range(NODES):  # A bow of steel under it.
        a, b = low(i / NODES), low((i + 1) / NODES)
        beam(a, b, 0.16, 0.2, "SteelRed", show=False)
        girder(a, b, 0.19, "SteelRed", col=False)
        if i:
            top = at(i / NODES) + off - UP * 0.42
            beam(top, a, 0.1, 0.1, "SteelRed", 0.01, col=False)
            up = a if i <= NODES / 2 else b
            other = at((i + 1 if i < NODES / 2 else i) / NODES) + off - UP * 0.42
            if i < NODES - 1:
                angle_bar(a if i < NODES / 2 else b, other, 0.09)
            for middle, tall, wide in ((a, 0.36, 0.5), (at(i / NODES) + off - UP * 0.42, 0.26, 0.42)):  # Plates at the joints.
                box(middle.x - wide / 2, middle.x + wide / 2, middle.y - 0.085, middle.y + 0.085, middle.z - tall / 2, middle.z + tall / 2, "SteelRed", 0.012, col=False)
                rivets([(middle.x + u, middle.y + w * 0.085, middle.z + v) for u in (-wide * 0.36, -wide * 0.12, wide * 0.12, wide * 0.36) for v in (-tall * 0.32, tall * 0.32) for w in (s,)], (0, s, 0))


def sheet(t0, t1, s):
    """Windbreaks: chest-high plates, on one side and then the other."""
    a, b = at(t0) + Vector((0, s * 1.4, 0)), at(t1) + Vector((0, s * 1.4, 0))
    up, side = UP * 1.2, Vector((0, 0.03, 0))
    slab([a - side, b - side, b + side, a + side], [a - side + up, b - side + up, b + side + up, a + side + up])
    count = 5
    for k in range(count):
        p, q = a.lerp(b, k / count) + Vector((0.012, 0, 0)), a.lerp(b, (k + 1) / count) - Vector((0.012, 0, 0))
        thin = Vector((0, 0.034, 0))  # Just proud of the rail that runs through it.
        block([p - thin + UP * 0.05, q - thin + UP * 0.05, q + thin + UP * 0.05, p + thin + UP * 0.05], [p - thin + up, q - thin + up, q + thin + up, p + thin + up], "Copper", 0.01, col=False)
        for end in (p + Vector((0.06, 0, 0)), q - Vector((0.06, 0, 0))):
            for way in (-1, 1):
                foot = end + Vector((0, way * 0.036, 0))
                beam(foot + UP * 0.06, foot + UP * 1.19, 0.05, 0.012, "Copper", 0.004, col=False)
                rivets([foot + Vector((0, way * 0.008, z)) for z in (0.2, 0.45, 0.7, 0.95, 1.12)], (0, way, 0), 0.01, "Copper")
        for way in (-1, 1):
            for z in (0.1, 1.15):
                beam(p + Vector((0.08, way * 0.036, z)), q + Vector((-0.08, way * 0.036, z)), 0.012, 0.05, "Copper", 0.004, col=False)


sheet(0.14, 0.30, 1); sheet(0.14, 0.30, -1); sheet(0.42, 0.58, 1); sheet(0.42, 0.58, -1); sheet(0.70, 0.86, 1); sheet(0.70, 0.86, -1)
mid = at(0.5)
for s in (1, -1):  # Half-way, a staggered pair of plates across it: nobody shoots its whole length.
    x = mid.x + s * 1.1
    y0, y1 = sorted((BRIDGE_Y + s * 1.4, BRIDGE_Y + s * 0.05))
    solid_box(x - 0.05, x + 0.05, y0, y1, mid.z - 0.2, mid.z + 2.1)
    box(x - 0.03, x + 0.03, y0 + 0.03, y1 - 0.03, mid.z - 0.05, mid.z + 2.07, "Copper", 0.006, col=False)
    for y in (y0 + 0.035, (y0 + y1) / 2, y1 - 0.035):
        box(x - 0.05, x + 0.05, y - 0.035, y + 0.035, mid.z - 0.1, mid.z + 2.1, "Copper", 0.008, col=False)
        for way in (-1, 1):
            rivets([(x + way * 0.05, y, mid.z + 0.15 + 0.3 * k) for k in range(7)], (way, 0, 0), 0.012, "Copper")
    for z in (0.12, 1.05, 2.065):
        box(x - 0.048, x + 0.048, y0 + 0.02, y1 - 0.02, mid.z + z - 0.035, mid.z + z + 0.035, "Copper", 0.008, col=False)
    for y in (y0 + 0.1, y1 - 0.1):  # Struts to the deck.
        beam((x + s * 0.05, y, mid.z + 1.0), (x + s * 0.6, y, mid.z - 0.04), 0.05, 0.02, "SteelDark", 0.005, col=False)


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

module("Ropes")  # One rope, all the way round.
line = []
for sign in (1, -1):
    line += [Vector((sign * ROPE_X, sign * y, rope_height(y) + HANG)) for y in np.linspace(-TERMINAL_Y, TERMINAL_Y, 145)[:-1].tolist()]
    line += [Vector((sign * ROPE_X * math.cos(a), sign * (TERMINAL_Y + ROPE_X * math.sin(a)), rope_height(TERMINAL_Y) + HANG)) for a in np.linspace(0, math.pi, 49)[:-1].tolist()]
sweep(line, 0.042, "SteelDark", 8, closed=True)

module("Tower")  # Origin on the rope's line, at height 0. It comes up out of the cloud, in two masts that the cars pass between. Inward is -X.
TOP = rope_height(TOWER_Y) + HANG
APART = 2.15
spread = lambda z: 0.36 + (TOP + 1.3 - z) * 0.030
heights = [TOP + 1.3 - 2.0 * i for i in range(29)]
for side in (-1, 1):
    corner = lambda sx, sy, z: Vector((side * APART + sx * spread(z), sy * spread(z), z))
    for sx in (1, -1):
        for sy in (1, -1):
            beam(corner(sx, sy, heights[0]), corner(sx, sy, heights[-1]), 0.16, 0.16, "SteelRed", 0.012)
    for i, (z0, z1) in enumerate(zip(heights, heights[1:])):
        for (ax, ay), (bx, by) in (((1, 1), (1, -1)), ((1, -1), (-1, -1)), ((-1, -1), (-1, 1)), ((-1, 1), (1, 1))):
            angle_bar(corner(ax, ay, z0), corner(bx, by, z0), 0.09)
            angle_bar(corner(ax, ay, z0), corner(bx, by, z1), 0.07)
            angle_bar(corner(bx, by, z0), corner(ax, ay, z1), 0.07)
        if i < 14:
            for sx in (1, -1):
                for sy in (1, -1):
                    p = corner(sx, sy, z0)
                    box(p.x - 0.1, p.x + 0.1, p.y - 0.1, p.y + 0.1, z0 - 0.17, z0 + 0.17, "SteelRed", 0.01, col=False)
    box(side * APART - 0.46, side * APART + 0.46, -0.46, 0.46, TOP + 1.3, TOP + 1.38, "SteelRed", 0.012, col=False)
    lathe((side * APART, 0, TOP + 1.38), UP, [(0, 0.05), (0.7, 0.035), (0.72, 0.09), (0.85, 0.09), (0.9, 0.03)], "SteelDark", 16)
for i in range(24):  # A ladder up one of them.
    z = TOP + 1.0 - 0.3 * i
    x = APART + spread(z) + 0.1
    sweep([(x, -0.2, z), (x, 0.2, z)], 0.012, "SteelBare", 8)
for y in (-0.2, 0.2):
    sweep([(APART + spread(TOP + 1.3) + 0.1, y, TOP + 1.3), (APART + spread(TOP - 6.2) + 0.1, y, TOP - 6.2)], 0.018, "SteelBare", 8)
for y in (-0.3, 0.3):
    beam((-APART - 0.5, y, TOP + 1.05), (APART + 0.5, y, TOP + 1.05), 0.2, 0.3, "SteelRed", show=False)
    girder((-APART - 0.5, y, TOP + 1.05), (APART + 0.5, y, TOP + 1.05), 0.3, "SteelRed", col=False, stiff=0.65)
for s in (-1, 1):
    for y in (-0.3, 0.3):
        beam((s * (APART - 0.3), y, TOP - 0.1), (s * (APART - 1.15), y, TOP + 0.92), 0.1, 0.1, "SteelRed", 0.01, col=False)
# The rope lies on a rocking train of wheels, hung from its inner side: the cars' arms pass on the outer one.
box(-0.42, -0.24, -0.34, 0.34, TOP + 0.86, TOP + 0.92, "SteelDark", 0.008, col=False)
block([(-0.40, -0.12, TOP - 0.3), (-0.26, -0.12, TOP - 0.3), (-0.26, 0.12, TOP - 0.3), (-0.40, 0.12, TOP - 0.3)],
      [(-0.40, -0.3, TOP + 0.88), (-0.26, -0.3, TOP + 0.88), (-0.26, 0.3, TOP + 0.88), (-0.40, 0.3, TOP + 0.88)], "SteelRed", 0.015, col=False)
girder((-0.2, -1.05, TOP - 0.3), (-0.2, 1.05, TOP - 0.3), 0.16, "SteelRed", col=False)
lathe((-0.42, 0, TOP - 0.3), (1, 0, 0), [(0, 0.09), (0.32, 0.09)], "SteelDark", 20)
for y in (-0.9, -0.3, 0.3, 0.9):
    lathe((-0.075, y, TOP - 0.245), (1, 0, 0), [(0, 0.24), (0.03, 0.24), (0.055, 0.2), (0.095, 0.2), (0.12, 0.24), (0.15, 0.24)], "SteelDark", 32, edges=(0, 4))
    lathe((-0.2, y, TOP - 0.245), (1, 0, 0), [(0, 0.045), (0.3, 0.045)], "SteelBare", 14)

module("Car")  # Origin in the middle of its floor; it moves along +X.
CX, CY, CH = 1.7, 1.05, 2.35
solid_box(-CX, CX, -CY, CY, 0.0, 0.18)
solid_box(-CX, CX, -CY, CY, 0.18, 1.0)
solid_box(-CX, CX, -CY, CY, 1.1, 1.85)
solid_box(-CX, CX, -CY, CY, 1.85, 2.15)
slab([(-CX - 0.1, -CY - 0.1, 2.15), (CX + 0.1, -CY - 0.1, 2.15), (CX + 0.1, CY + 0.1, 2.15), (-CX - 0.1, CY + 0.1, 2.15)],
     [(-CX + 0.3, -CY + 0.35, CH + 0.1), (CX - 0.3, -CY + 0.35, CH + 0.1), (CX - 0.3, CY - 0.35, CH + 0.1), (-CX + 0.3, CY - 0.35, CH + 0.1)])


def shell(levels, slots, edges=()):
    """Rings of a rounded box, one per (height, how far in, corner's radius)."""
    loft([[Vector((x, y, z)) for x, y in rounded(-CX + i, CX - i, -CY + i, CY - i, r, 7)] for z, i, r in levels], None, (True, True), edges, slots)


shell([(0.0, 0.10, 0.14), (0.03, 0.04, 0.18), (0.16, 0.03, 0.18), (0.18, 0.0, 0.2), (0.94, 0.0, 0.2), (0.96, -0.025, 0.21), (1.1, -0.025, 0.21), (1.12, 0.04, 0.17), (1.85, 0.04, 0.17),
       (1.87, -0.01, 0.2), (2.12, 0.0, 0.2), (2.14, -0.09, 0.26), (2.19, -0.09, 0.26), (2.30, 0.10, 0.3), (2.40, 0.42, 0.34), (2.45, 0.75, 0.2)],
      ["SteelDark"] * 3 + ["CarBlue", "CarBlue", "CarCream", "CarCream", "TimberDark", "CarCream", "CarCream", "CarCream", "SteelDark"] + ["CarCream"] * 3, (2, 4, 6, 8, 10))
for s in (-1, 1):  # Boarded windows, so a car hides what's behind all of it.
    for x0, x1 in ((-1.42, -0.52), (-0.42, 0.42), (0.52, 1.42)):
        for k in range(4):
            z = 1.14 + 0.18 * k
            box(x0 + 0.02, x1 - 0.02, *sorted((s * (CY - 0.045), s * (CY - 0.022))), z, z + parts.current.rng.uniform(0.160, 0.172), "Timber", 0.004, col=False)
        for a, b, c, d in ((x0 - 0.04, x0 + 0.03, 1.1, 1.87), (x1 - 0.03, x1 + 0.04, 1.1, 1.87), (x0, x1, 1.1, 1.145), (x0, x1, 1.82, 1.87)):
            box(a, b, *sorted((s * (CY - 0.05), s * (CY + 0.004))), c, d, "CarCream", 0.01, col=False)
    for k in range(4):
        z = 1.14 + 0.18 * k
        box(*sorted((s * (CX - 0.045), s * (CX - 0.022))), -0.78, 0.78, z, z + 0.168, "Timber", 0.004, col=False)
    for a, b, c, d in ((-0.84, -0.76, 1.1, 1.87), (0.76, 0.84, 1.1, 1.87), (-0.05, 0.05, 1.1, 1.87), (-0.8, 0.8, 1.1, 1.145), (-0.8, 0.8, 1.82, 1.87)):
        box(*sorted((s * (CX - 0.05), s * (CX + 0.004))), a, b, c, d, "CarCream", 0.01, col=False)
    box(*sorted((s * (CX - 0.02), s * (CX + 0.07))), -0.72, 0.72, 0.28, 0.42, "SteelDark", 0.03, col=False)  # Bumpers.
    lathe((s * (CX - 0.01), 0, 0.72), (s, 0, 0), [(0, 0.13), (0.05, 0.13), (0.07, 0.115)], "Brass", 28)
    lathe((s * (CX + 0.058), 0, 0.72), (s, 0, 0), [(0, 0.11), (0.008, 0.09), (0.012, 0.004)], "Marking", 28)
    for x in (-0.47, 0.47):  # The door's edges, its handles, and rivets.
        box(x - 0.007, x + 0.007, *sorted((s * (CY - 0.01), s * (CY + 0.003))), 0.2, 0.95, "Black", 0, col=False)
    sweep([(0.34, s * CY, 0.62), (0.34, s * (CY + 0.05), 0.64), (0.34, s * (CY + 0.05), 0.86), (0.34, s * CY, 0.88)], 0.013, "Brass", 10)
    rivets([(x, s * CY, z) for z in (0.24, 0.89) for x in np.linspace(-1.42, 1.42, 23)], (0, s, 0), 0.011, "CarBlue")
    rivets([(s * CX, y, z) for z in (0.24, 0.89) for y in np.linspace(-0.78, 0.78, 13)], (s, 0, 0), 0.011, "CarBlue")
    text("ROPEWAY", 0.2, facing(Vector((-0.98, s * (CY + 0.001), 0.56)), 90 if s < 0 else -90), "CarCream", 0.003)
    text("ROPEWAY", 0.2, facing(Vector((0.98, s * (CY + 0.001), 0.56)), 90 if s < 0 else -90), "CarCream", 0.003)
    bar([(-1.3, s * 0.52, 2.44), (1.3, s * 0.52, 2.44)], 0.018, "SteelDark")
    for x in (-1.25, 0, 1.25):
        bar([(x, s * 0.52, 2.38), (x, s * 0.52, 2.44)], 0.014, "SteelDark")
beam((0, 0, CH), (0, 0, HANG + 0.05), 0.14, 0.14, "SteelDark", show=False)
beam((-0.6, 0, HANG + 0.05), (0.6, 0, HANG + 0.05), 0.16, 0.2, "SteelRed", show=False)
box(-0.5, 0.5, -0.12, 0.12, 2.42, 2.5, "SteelDark", 0.012, col=False)
for x in (-0.36, 0.36):
    beam((x, 0, 2.48), (x * 0.25, -0.02, 2.86), 0.07, 0.05, "SteelRed", 0.008, col=False)
lathe((-0.16, -0.02, 2.86), (1, 0, 0), [(0, 0.06), (0.02, 0.075), (0.3, 0.075), (0.32, 0.06)], "SteelDark", 24, edges=(0, 2))
# Its arm goes round the outside of the wheels that carry the rope.
arm = [Vector((0, -0.02, 2.86)), Vector((0, -0.14, 2.96)), Vector((0, -0.27, 3.08)), Vector((0, -0.3, 3.22)), Vector((0, -0.3, 3.44)), Vector((0, -0.26, 3.56)), Vector((0, -0.14, 3.6)), Vector((0, 0, 3.58))]
for p, q in zip(arm, arm[1:]):
    beam(p - (q - p) * 0.12, q + (q - p) * 0.12, 0.13, 0.07, "SteelRed", 0.012, col=False)
for x in (-0.42, 0.42):  # Two grips on the rope.
    box(x - 0.1, x + 0.1, -0.075, 0.075, HANG - 0.005, HANG + 0.13, "SteelDark", 0.02, col=False)
    lathe((x, -0.02, HANG + 0.13), UP, [(0, 0.035), (0.05, 0.035), (0.055, 0.02)], "SteelBare", 6)
box(-0.5, 0.5, -0.04, 0.04, HANG + 0.045, HANG + 0.115, "SteelRed", 0.012, col=False)

module("Terminal")  # Where the cars turn round, out of reach. Origin at the rope's end, floor level; open to -Y.
flags(-17, 17, -1, 18, -0.5, 2.0, "Concrete", 0.3)
for x0, x1, y0, y1 in ((-17.2, 17.2, -1.2, -0.9), (-17.2, 17.2, 17.9, 18.2), (-17.2, -16.9, -0.9, 17.9), (16.9, 17.2, -0.9, 17.9)):
    coping(x0, x1, y0, y1, -1.6, -0.5, "AshlarDark", 1.8)
for x0, x1, y0, y1 in ((-17, 17, 17.4, 18), (16.4, 17, -1, 17.4), (-17, -16.4, -1, 17.4)):
    ashlar(x0, x1, y0, y1, -0.5, 3.6, course=0.55, long=(0.9, 1.9))
    coping(x0 - 0.08, x1 + 0.08, y0 - 0.08, y1 + 0.08, 3.6, 3.85, "AshlarDark", 2.2)
for s in (1, -1):  # Timber above the masonry, with windows, some of them boarded.
    for k in range(9):
        y0, y1 = -1 + 2.04 * k, -1 + 2.04 * (k + 1)
        box(*sorted((s * 16.45, s * 16.95)), y0 - 0.13, y0 + 0.13, 3.85, 7.0, "Timber", 0.03, col=False)
        if k % 3 != 1:
            box(*sorted((s * 16.6, s * 16.8)), y0, y1, 3.85, 7.0, "CarCream", 0.01, col=False)
        else:
            for z in (3.9, 4.35, 5.7):
                box(*sorted((s * 16.62, s * 16.78)), y0, y1, z, z + 0.4, "TimberDark", 0.02, col=False)
    box(*sorted((s * 16.4, s * 17.0)), -1.1, 18, 6.8, 7.1, "Timber", 0.03, col=False)
for k in range(16):
    x0 = -16.4 + 2.05 * k
    box(x0 - 0.13, x0 + 0.13, 17.45, 17.95, 3.85, 7.0, "Timber", 0.03, col=False)
    box(x0, x0 + 2.05, 17.6, 17.8, 3.85, 7.0, "CarCream" if k % 4 else "TimberDark", 0.01, col=False)
box(-16.4, 16.4, 17.4, 18, 6.8, 7.1, "Timber", 0.03, col=False)
roof = lambda y: 7.12 + 4.5 * (1 - abs(y - 8.5) / 10.5)
for y in (-0.8, 2.3, 5.4, 11.6, 14.7, 17.6):  # Its trusses run between the walls, above the wheel.
    top = roof(y) - 0.25
    girder((-16.7, y, 7.0), (16.7, y, 7.0), 0.36, "SteelRed", col=False)
    if top > 7.7:
        girder((-16.7, y, top), (16.7, y, top), 0.26, "SteelRed", col=False)
        for k in range(16):
            x0, x1 = -16.7 + 33.4 * k / 16, -16.7 + 33.4 * (k + 1) / 16
            beam((x0, y, 7.15 if k % 2 else top - 0.1), (x1, y, top - 0.1 if k % 2 else 7.15), 0.12, 0.12, "SteelRed", 0, col=False)
for y0, y1 in ((-2.0, 8.5), (8.5, 19.0)):
    matrix = along((0, y0, roof(y0)), (0, y1, roof(y1)))
    long = (Vector((0, y1, roof(y1))) - Vector((0, y0, roof(y0)))).length
    solid(matrix @ Matrix.Translation((0, 0, 0.05)), (long, 35.6, 0.06), "TimberDark", 0, col=False)
    for k in range(30):  # Sheets with standing seams; one has slipped.
        c = -17.8 + 35.6 * (k + 0.5) / 30
        slip = -1.1 if k == 21 and y0 < 0 else 0
        solid(matrix @ Matrix.Translation((slip, c, 0.11 + (0.06 if slip else 0))), (long, 35.6 / 30 - 0.02, 0.03), "Copper", 0.006, col=False)
        solid(matrix @ Matrix.Translation((slip, c - 35.6 / 60, 0.15)), (long, 0.06, 0.1), "Copper", 0.015, col=False)
box(-17.9, 17.9, 8.3, 8.7, roof(8.5) + 0.1, roof(8.5) + 0.26, "Copper", 0.04, col=False)
box(-17.9, 17.9, -2.12, -2.02, roof(-2) - 0.16, roof(-2) + 0.22, "Timber", 0.02, col=False)
ashlar(-3, 3, -1.0, 0.0, -0.5, 2.2, course=0.55, long=(0.9, 1.6))  # What the wheel stands on.
ashlar(-2.2, 2.2, -2.2, 2.2, -0.5, 2.0, course=0.55, long=(0.9, 1.6))
lathe((0, 0, 1.9), UP, [(0, 1.5), (0.25, 1.5), (0.3, 1.4), (0.35, 0.8), (1.2, 0.6), (1.25, 0.85), (1.9, 0.85), (2.0, 0.6)], "SteelDark", 48, edges=(1, 5))
WHEEL = 11.95
lathe((0, 0, HANG - 0.2), UP, [(0, WHEEL - 0.45), (0, WHEEL - 0.03), (0.03, WHEEL), (0.10, WHEEL), (0.16, WHEEL - 0.05), (0.24, WHEEL - 0.05), (0.30, WHEEL), (0.37, WHEEL), (0.40, WHEEL - 0.03), (0.40, WHEEL - 0.45), (0, WHEEL - 0.45)],
      "SteelRed", 160, caps=(False, False), edges=(1, 2, 6, 7))
for k in range(16):
    a = 360 * k / 16
    p, q = polar(0.8, a, z=HANG + 0.25), polar(WHEEL - 0.4, a, z=HANG + 0.05)
    girder(p, q, 0.3, "SteelRed", col=False)
    beam(polar(0.8, a, z=HANG - 0.75), polar(WHEEL * 0.62, a, z=HANG - 0.02), 0.1, 0.1, "SteelRed", 0.01, col=False)
    beam(polar(WHEEL * 0.62, a, z=HANG + 0.1), polar(WHEEL * 0.62, a + 22.5, z=HANG + 0.1), 0.12, 0.12, "SteelRed", 0.01, col=False)
for x in (-13.8, 13.8):  # Platforms beside the cars.
    box(x - 0.6, x + 0.6, 1.0, 15.5, -0.5, 0.1, "Concrete", 0.04, col=False)
    box(x + (0.4 if x < 0 else -0.6), x + (0.6 if x < 0 else -0.4), 1.0, 15.5, 0.09, 0.105, "Marking", 0, col=False)
box(-5.2, 5.2, -1.75, -1.6, roof(-1.7) + 0.35, roof(-1.7) + 2.05, "CarCream", 0.03, col=False)  # Its sign, on posts.
for z in (0.35, 2.05):
    box(-5.3, 5.3, -1.79, -1.56, roof(-1.7) + z - 0.05, roof(-1.7) + z + 0.05, "SteelRed", 0.015, col=False)
for x in (-5.25, -1.75, 1.75, 5.25):
    box(x - 0.06, x + 0.06, -1.8 if abs(x) > 5 else -1.62, -1.5, roof(-1.7), roof(-1.7) + 2.2, "SteelRed", 0.015, col=False)
    beam((x, -1.55, roof(-1.7) + 1.7), (x, -0.4, roof(-0.4) + 0.1), 0.08, 0.08, "SteelRed", 0.01, col=False)
text("ROPEWAY", 1.55, facing(Vector((0, -1.76, roof(-1.7) + 1.16)), 90), "SteelRed", 0.02)

# ---------------------------------------------------------------- Things lying about
for name, slot in (("BannerRed", "FlagRed"), ("BannerBlue", "FlagBlue")):  # Which side you're on.
    module(name)
    column((0, 0, -0.3), (0, 0, 7.5), 0.07, 0.05, None, 8)
    lathe((0, 0, -0.3), UP, [(0, 0.07), (7.8, 0.045), (7.81, 0.08), (7.86, 0.1), (7.94, 0.1), (8.0, 0.06), (8.02, 0.01)], "SteelDark", 20)
    lathe((0, 0, -0.03), UP, [(0, 0.2), (0.05, 0.2), (0.06, 0.12), (0.2, 0.09)], "SteelDark", 24)
    fly, drop_of = 2.5, 1.5
    rows, columns = 28, 44
    verts = []
    for i in range(columns + 1):
        u = i / columns
        for j in range(rows + 1):
            v = j / rows
            wave = min(1, u * 2.5) * (0.17 * math.sin(u * 7.6 + v * 0.9) + 0.06 * math.sin(u * 15 - v * 2.4 + 1))
            sag = 0.30 * u * u + 0.05 * math.sin(u * 6 + 1) * u + 0.05 * u * v
            tear = 0.05 * max(0, u - 0.94) / 0.06 * math.sin(v * 41) * (0.5 + 0.5 * math.sin(v * 17))
            verts.append((0.075 + fly * (u * (1 - 0.06 * u)) + tear, wave, 7.32 - sag - drop_of * v))
    n = rows + 1
    emit(verts, [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(columns) for j in range(rows)], slot, vary=False)
    for z in (7.32, 5.82):
        lathe((0, 0, z - 0.02), UP, [(0, 0.065), (0.04, 0.065)], "SteelBare", 16, caps=(True, True))
    sweep([(0.075, 0.02, 7.4), (0.11, 0.03, 5.8), (0.13, 0.04, 3.6), (0.09, 0.02, 1.2)], 0.008, "Marking", 6)

module("Chocks")  # Wedges that hold a drum on a slope down +X. Origin on the ground under its axis.
for y in (-0.8, 0.8):
    block([(-0.06, y - 0.13, -0.4), (0.40, y - 0.13, -0.4), (0.40, y + 0.13, -0.4), (-0.06, y + 0.13, -0.4)],
          [(-0.06, y - 0.13, 0.07), (0.34, y - 0.13, 0.15), (0.34, y + 0.13, 0.15), (-0.06, y + 0.13, 0.07)], "Timber", 0.015, col=False)

module("Scree")  # What has fallen at the foot of walls and boulders. In place, west; it's small, so nothing collides.
gen = np.random.default_rng(19)
FEET = [((-25.3, -3.0), (-25.3, 9.5)), ((-25.2, -14.6), (-17.2, -14.6)), ((-42.5, 11.1), (-17.0, 11.1)), ((-47.9, -9.3), (-47.9, 5.0)), ((-34.3, -9.4), (-34.3, 5.4)), ((-23.1, -13.0), (-23.1, -5.0))]
for (ax, ay), (bx, by) in FEET:
    for _ in range(int(math.hypot(bx - ax, by - ay) * 5)):
        t, size = gen.random(), 0.03 + 0.15 * gen.random() ** 3
        x, y = ax + (bx - ax) * t + gen.normal(0, 0.12), ay + (by - ay) * t + gen.normal(0, 0.12)
        shape, faces = stone(size * gen.uniform((0.8, 0.7, 0.5), (1.3, 1.1, 0.9)), gen, 7, 2)
        turn = rot(gen.uniform(0, 360), (x, y, mesa_top(x, y) + size * 0.2))
        emit([turn @ v for v in shape], faces, "Pebble")

# ---------------------------------------------------------------- Plants and pebbles
LEAVES = {}  # Loose triangles: (corners, slot of each, tone of each, normal of each corner).


def straw(name, seed, blades, spread, tall):
    """A clump of dry, bent blades. Below the knee, so it hides nobody."""
    gen = np.random.default_rng(seed)
    a, r = gen.uniform(0, 2 * math.pi, blades), spread * gen.random(blades) ** 0.7
    foot = np.stack([r * np.cos(a) * 0.45, r * np.sin(a) * 0.45, np.full(blades, -0.03)], -1)
    way = np.stack([np.cos(a), np.sin(a)], -1) * 0.75 + gen.normal(0, 0.4, (blades, 2))
    lean, high = gen.uniform(0.2, 0.7, blades), gen.uniform(0.45, 1.0, blades) * tall
    across = gen.uniform(0, 2 * math.pi, blades)
    side = np.stack([np.cos(across), np.sin(across), np.zeros(blades)], -1) * gen.uniform(0.003, 0.0055, blades)[:, None]
    bent = lambda t: foot + np.concatenate([way * (lean * high * t * t)[:, None], (high * (t - 0.22 * lean * t * t))[:, None]], 1)
    low, tip = bent(0.55), bent(1.0)
    corners = np.concatenate([np.stack([foot - side, foot + side, low + side * 0.8], 1), np.stack([foot - side, low + side * 0.8, low - side * 0.8], 1),
                              np.stack([low - side * 0.8, low + side * 0.8, tip], 1)])
    tone = np.tile(gen.random(blades), 3)
    up = np.zeros(corners.shape)
    up[..., :2], up[..., 2] = np.tile(way, (3, 1))[:, None] * 0.25, 1
    LEAVES[name] = (corners, ["Straw"] * len(corners), tone, up / np.linalg.norm(up, axis=-1, keepdims=True))


def needles(points, ways, length, width, gen):
    """A thin triangle at each point, pointing its way."""
    n = len(points)
    ways = ways / np.linalg.norm(ways, axis=1, keepdims=True)
    side = np.cross(ways, gen.normal(size=(n, 3)))
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-6)
    length, width = gen.uniform(0.7, 1.25, (n, 1)) * length, gen.uniform(0.75, 1.2, (n, 1)) * width
    return np.stack([points - side * width / 2, points + side * width / 2, points + ways * length], 1)


def sage(name, seed, sprigs, spread, tall):
    """A low grey-green bush on woody stems."""
    gen = np.random.default_rng(seed)
    corners, slots, tones = [], [], []
    for _ in range(sprigs):
        a, r = gen.uniform(0, 2 * math.pi), spread * math.sqrt(gen.random())
        foot = np.array((r * math.cos(a) * 0.3, r * math.sin(a) * 0.3, -0.03))
        tip = np.array((r * math.cos(a) * 1.2, r * math.sin(a) * 1.2, tall * gen.uniform(0.6, 1.0) * (1 - 0.45 * (r / spread) ** 2)))
        n, tone = 34, gen.random()
        t = np.linspace(0.3, 1.0, n)[:, None]
        corners.append(needles(foot + (tip - foot) * t + gen.normal(0, 0.014, (n, 3)), (tip - foot) / np.linalg.norm(tip - foot) + gen.normal(0, 0.6, (n, 3)), 0.042, 0.011, gen))
        slots += ["Sage"] * n
        tones += [tone] * n
        corners.append(needles(np.array([foot]), np.array([tip - foot]), np.linalg.norm(tip - foot), 0.009, gen))
        slots.append("Twig")
        tones.append(tone)
    corners = np.concatenate(corners)
    normal = corners.mean(1) / spread * np.array((0.6, 0.6, 0)) + np.array((0, 0, 0.8))
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    LEAVES[name] = (corners, slots, np.array(tones), np.repeat(normal[:, None], 3, 1))


for k, (blades, wide, tall) in enumerate(((70, 0.20, 0.32), (48, 0.14, 0.38), (90, 0.26, 0.24))):
    straw(f"Straw{'ABC'[k]}", 60 + k, blades, wide, tall)
sage("SageA", 71, 60, 0.30, 0.30)
sage("SageB", 72, 40, 0.21, 0.36)
gen = np.random.default_rng(83)
for name, count, size in (("PebblesA", 9, 0.03), ("PebblesB", 5, 0.055), ("PebblesC", 3, 0.10)):
    module(name)
    for _ in range(count):
        own = size * gen.uniform(0.4, 1.3)
        shape, faces = stone(own * gen.uniform((0.8, 0.7, 0.4), (1.3, 1.1, 0.7)), gen, 5, 1 if size < 0.08 else 2)
        turn = rot(gen.uniform(0, 360), (gen.normal(0, 0.18), gen.normal(0, 0.18), own * 0.15))
        emit([turn @ v for v in shape], faces, "Pebble")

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


PROPS = ["FreightCrate", "RopeDrum", "SandstoneA", "SandstoneB", "SandstoneC"]
HIDDEN = ["MesaSolid", "StackSolid"]
for name in ("MesaSolid", *MESA_PIECES, "Walls", "Bridge", "Causeway", "Scree"):
    both(name, 0, 0, 0)
for name in ("StackSolid", *STACK_PIECES, "Ropes"):
    put(name, 0, 0, 0)
put("CloudSea", 0, 0, CLOUD_Z)
both("House", -41.0, -2.0, 0)
both("Shelter", -27.5, 21.0, SHOULDER_Z)
both("Anchor", -3.0, 3.4, STACK_Z, 35)
both("SandstoneC", 4.6, 5.6, STACK_Z - 0.1, 50)
both("Tower", ROPE_X, TOWER_Y, 0)
both("Tower", -ROPE_X, TOWER_Y, 0, 180)
both("Terminal", 0, TERMINAL_Y, rope_height(TERMINAL_Y))
for name in TERMINAL_PIECES:
    both(name, 0, TERMINAL_Y + 8, rope_height(TERMINAL_Y) - 1.2, 20)
put("BannerRed", -47.6, 4.6, 3.9, 25)
put("BannerBlue", 47.6, -4.6, 3.9, 205)
for x, y, yaw in ((-31.0, -19.5, 15), (-29.5, 7.6, 80), (-49.5, 18.5, 60), (-22.0, 16.4, 90)):
    both("FreightCrate", x, y, yaw=yaw)
for x, y, yaw in ((-24.5, -20.4, 70), (-51.8, -13.5, 20)):
    both("RopeDrum", x, y, yaw=yaw)
for x, y, slope, down in ((-38.5, 16.8, SHOULDER_Z / 7.0, 180), (-19.2, 2.6, -LEDGE_Z / 10.0, 270)):  # Across the slope and chocked, so that they lie on it.
    ground = mesa_top(x, y)
    both("RopeDrum", x, y, ground + 0.03 + 0.98 * (math.hypot(1, slope) - 1), down)
    both("Chocks", x, y, ground, down)
for x, y, yaw in ((-37.0, -15.0, 90), (-22.5, -25.0, 80), (-46.5, 14.0, 0), (-29.8, -9.0, 90), (-20.5, -11.4, 95)):
    both("LowWall", x, y, yaw=yaw)
BOULDERS = ((-34.5, -23.0, "B", 30), (-45.0, -20.5, "B", 110), (-53.5, 2.0, "A", 70), (-20.0, -1.8, "B", 80), (-41.5, 23.5, "B", 15), (-52.5, 22.5, "A", 200),
            (-31.2, 10.0, "A", 40), (-18.4, -19.2, "C", 10), (-54.0, -8.0, "B", 95), (-33.0, 27.0, "A", 160), (-50.0, 9.0, "C", 0), (-39.5, -26.0, "A", 260))
for x, y, name, yaw in BOULDERS:
    both("Sandstone" + name, x, y, mesa_top(x, y) - 0.15, yaw)
rng = random.Random(12)
for x, y, name, z in ((-95, 60, "SpireB", -8), (-120, -40, "SpireC", 6), (-78, -92, "SpireA", -14), (-160, 120, "SpireD", 30), (-230, -20, "SpireC", 48),
                      (-60, 150, "SpireB", 12), (-190, -170, "SpireD", 22), (-330, 150, "SpireC", 70), (-100, 260, "SpireD", 40), (-70, -210, "SpireB", 18),
                      (-420, -190, "SpireC", 85), (-88, 5, "SpireA", -20)):
    yaw = rng.uniform(0, 360)
    for piece in SPIRES[name]:
        both(piece, x, y, z, yaw)

PLANTS = {}  # Clump: where each stands, as (x, y, z, turn, size, and the ground's normal there).
gen = np.random.default_rng(8)
BUILT = ((-50.2, -34.1, -11.8, 5.8), (-30.3, -24.5, 16.6, 25.4), (-27.1, -25.3, -16.4, 10.8), (-25.6, -16.4, -16.4, -14.6), (-25.6, -23.1, -14.9, -3.4), (-43.2, -16.5, 11.1, 12.9), (-18.6, -16.0, -6.8, -3.2),
         (-19.0, -15.0, 20.4, 23.6), (-19.0, -15.0, -23.6, -20.4))
top_z = np.vectorize(mesa_top)


def scatter(names, count, chance, sizes):
    """Clumps over the west mesa, and their match on the east."""
    x, y = gen.uniform(MESA_X - HALF_X, MESA_X + HALF_X, count), gen.uniform(-HALF_Y, HALF_Y, count)
    ok = np.hypot(x - MESA_X, y) < np.array([mesa_radius(a) - 0.3 for a in np.arctan2(y, x - MESA_X)])
    for x0, x1, y0, y1 in BUILT:
        ok &= ~((x > x0) & (x < x1) & (y > y0) & (y < y1))
    walked, grown, bare = mesa_paint(x, y).T
    ok &= gen.random(count) < chance(walked, grown, bare)
    x, y = x[ok], y[ok]
    e = 0.3
    normal = np.stack([top_z(x - e, y) - top_z(x + e, y), top_z(x, y - e) - top_z(x, y + e), np.full(len(x), 2 * e)], -1)
    normal /= np.linalg.norm(normal, axis=1, keepdims=True)
    level = normal[:, 2] > 0.8
    x, y, normal = x[level], y[level], normal[level]
    rows = np.stack([x, y, top_z(x, y) - 0.01, gen.uniform(0, 360, len(x)), gen.uniform(*sizes, len(x)), normal[:, 0], normal[:, 1]], -1)
    turned = rows * np.array((-1, -1, 1, 1, 1, -1, -1))
    pick = gen.integers(0, len(names), len(x))
    for k, name in enumerate(names):
        PLANTS[name] = np.round(np.concatenate([rows[pick == k], turned[pick == k]]), 3).tolist()
    print("ROPEWAY:", 2 * len(x), names)


scatter(("StrawA", "StrawB", "StrawC"), 26000, lambda walked, grown, bare: 0.62 * grown ** 1.4 + 0.012 * (1 - walked) * (1 - bare), (0.6, 1.15))
scatter(("SageA", "SageB"), 5000, lambda walked, grown, bare: 0.16 * grown, (0.6, 1.2))
scatter(("PebblesA", "PebblesB"), 16000, lambda walked, grown, bare: 0.10 + 0.35 * walked * (1 - walked) * 2 + 0.25 * bare, (0.6, 1.5))
scatter(("PebblesC",), 5000, lambda walked, grown, bare: 0.05 * (1 - walked) + 0.18 * bare, (0.5, 1.4))

starts = [{"slot": 0, "at": [-53.0, 13.5, 0.1], "yaw": 0}, {"slot": 1, "at": [53.0, -13.5, 0.1], "yaw": 180}]
lights = [[s * x, s * y, z] for s in (1, -1) for x, y, z in ((-41.0, -6.0, 3.0), (-41.0, 2.0, 3.0), (-28.0, 21.0, SHOULDER_Z + 2.4))]

# ---------------------------------------------------------------- Blender scene and export
scene = bpy.context.scene
for obj in list(scene.objects):
    bpy.data.objects.remove(obj)
materials = {}
for slot, (color, metallic, roughness, _, glow) in SURFACES.items():
    material = materials[slot] = bpy.data.materials.new(slot)
    material.use_nodes = True
    material.diffuse_color = (*color, 1)
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness


def painted(mesh, colors, uvs):
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", uvs.astype(np.float32).ravel())
    rgba = np.ones((len(colors), 4), np.float32)
    rgba[:, :3] = colors
    mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", rgba.ravel())
    mesh.color_attributes.active_color_index = 0


def loose_mesh(name, corners, slots, tones, normals):
    """A mesh of triangles that share no corners. Green: each one's tone."""
    n = len(corners)
    mesh = bpy.data.meshes.new(f"SM_Ropeway_{name}")
    mesh.from_pydata(corners.reshape(-1, 3).tolist(), [], np.arange(3 * n).reshape(-1, 3).tolist())
    used = sorted(set(slots), key=SLOTS.index)
    for slot in used:
        mesh.materials.append(materials[slot])
    mesh.polygons.foreach_set("material_index", [used.index(s) for s in slots])
    painted(mesh, np.stack([np.zeros(3 * n), np.repeat(tones, 3), np.zeros(3 * n)], -1), np.tile(np.array(((0, 0), (0.02, 0), (0.01, 0.1))), (n, 1)))
    mesh.update()
    shade(mesh, normals.reshape(-1, 3))
    mesh.update()
    return mesh


def rock_mesh(name, points, faces, normals, colors, slot):
    used, index = np.unique(faces, return_inverse=True)
    mesh = bpy.data.meshes.new(f"SM_Ropeway_{name}")
    mesh.from_pydata(points[used].tolist(), [], index.reshape(-1, 3).tolist())
    mesh.materials.append(materials[slot])
    painted(mesh, colors[faces.ravel()], points[faces.ravel()][:, :2])
    mesh.update()
    shade(mesh, normals.reshape(-1, 3))
    mesh.update()
    return mesh


meshes = {n: make_mesh(f"SM_Ropeway_{n}", m.verts, m.faces, m.slots, materials, m) for n, m in modules.items() if m.faces}
meshes.update({n: loose_mesh(n, *leaves) for n, leaves in LEAVES.items()})
meshes.update({n: rock_mesh(n, *piece) for n, piece in ROCKS.items()})
collision = {n: make_mesh(f"SM_Ropeway_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}
export(os.path.join(OUT, "Ropeway.glb"), meshes.values())
export(os.path.join(OUT, "Ropeway_Collision.glb"), collision.values())
with open(os.path.join(OUT, "Ropeway.json"), "w", newline="\n") as f:
    json.dump({"surfaces": SURFACES, "rope": rope, "starts": starts, "lights": lights, "modules": sorted(meshes), "collision": sorted(collision),
               "hidden": HIDDEN, "props": PROPS, "places": places}, f, indent=1)
with open(os.path.join(OUT, "Ropeway_Plants.json"), "w", newline="\n") as f:
    json.dump(PLANTS, f, separators=(",", ":"))

for name in PROPS:
    with bpy.data.libraries.load(os.path.join(ROOT, "etc", "art", "props", f"{name}.blend")) as (_, wanted):
        wanted.meshes = [f"SM_Prop_{name}"]
    meshes[name] = wanted.meshes[0]
for i, p in enumerate(places):
    if p["module"] in HIDDEN:
        continue
    obj = bpy.data.objects.new(f"{p['module']}_{i}", meshes[p["module"]])
    obj.location = p["at"]
    obj.rotation_euler.z = math.radians(p["yaw"])
    scene.collection.objects.link(obj)
for k, distance in enumerate((0, 24)):  # A few of the cars, to see them on their rope.
    for sign in (1, -1):
        obj = bpy.data.objects.new(f"Car_{k}{sign}", meshes["Car"])
        obj.location = (sign * ROPE_X, sign * (distance - 8), rope_height(distance - 8))
        obj.rotation_euler.z = math.radians(90 * sign)
        scene.collection.objects.link(obj)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Ropeway.blend"), compress=True)

triangles = {n: len(mesh.loops) - 2 * len(mesh.polygons) for n, mesh in meshes.items()}
print("ROPEWAY:", len(places), "placed,", sum(triangles[p["module"]] for p in places) + sum(triangles[n] * len(at) for n, at in PLANTS.items()), "triangles;", triangles)
