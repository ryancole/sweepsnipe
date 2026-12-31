"""Model the Spillway map. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_spillway.py

Writes to etc/art/spillway: Spillway.glb (one mesh per module), Spillway_Collision.glb (plain versions for collision),
Spillway.json (surface colours, placements, starts, lights and vents), its textures and Spillway.blend (to look at; edits there
are lost on the next run). Then run scripts/editor/create_spillway_map.py in the Unreal editor. The shapes are in map_parts.py and
rock_parts.py.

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
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_parts import *
from rock_parts import beds, blur, ease, sample, stone, value_noise

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "spillway")
os.makedirs(OUT, exist_ok=True)

LOW_Z, PLATFORM_Z, ROOF_Z, WATER_Z, DEEP_Z = -4.0, 3.0, 5.0, -8.2, -16.0
SUNK_Z = -9.6  # As deep as anything needs to be drawn.
DRAIN = (-19.0, -13.0)
DRAIN_R, WALK_R, DECK_R = 9.0, 12.0, 11.0

# Slot: colour, metallic, roughness, texture set, glow. Concrete is cast flat, Board against planks.
SURFACES = {
    "Rock": ((0.17, 0.19, 0.19), 0.0, 0.9, "Rock", 0),
    "Water": ((0.02, 0.06, 0.06), 0.0, 0.1, "Water", 0),
    "Falls": ((0.6, 0.7, 0.7), 0.0, 0.5, "Water", 0),
    "Jet": ((0.8, 0.9, 0.9), 0.0, 1.0, "Jet", 0),
    "Concrete": ((0.27, 0.275, 0.265), 0.0, 0.78, "Concrete", 0),
    "ConcreteDark": ((0.15, 0.16, 0.165), 0.0, 0.75, "Concrete", 0),
    "Board": ((0.26, 0.265, 0.255), 0.0, 0.85, "Board", 0),
    "BoardDark": ((0.155, 0.165, 0.165), 0.0, 0.85, "Board", 0),
    "Asphalt": ((0.075, 0.08, 0.085), 0.0, 0.9, "Concrete", 0),
    "Marking": ((0.58, 0.57, 0.51), 0.0, 0.7, "Concrete", 0),
    "Brick": ((0.25, 0.10, 0.065), 0.0, 0.85, "Brick", 0),
    "Slate": ((0.075, 0.09, 0.105), 0.0, 0.7, "Concrete", 0),
    "Iron": ((0.045, 0.11, 0.085), 0.1, 0.5, "Steel", 0),
    "SteelDark": ((0.075, 0.08, 0.085), 0.6, 0.5, "Steel", 0),
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel", 0),
    "Brass": ((0.50, 0.31, 0.10), 1.0, 0.36, "Steel", 0),
    "PaintWhite": ((0.56, 0.56, 0.51), 0.1, 0.5, "Steel", 0),
    "PaintPlum": ((0.27, 0.035, 0.14), 0.1, 0.5, "Steel", 0),
    "PaintLime": ((0.33, 0.48, 0.05), 0.1, 0.5, "Steel", 0),
    "Timber": ((0.20, 0.135, 0.08), 0.0, 0.85, "Wood", 0),
    "Black": ((0.012, 0.013, 0.014), 0.0, 0.7, "Concrete", 0),
    "LampWarm": ((1.0, 0.72, 0.42), 0.0, 0.5, None, 10),
}
SLOTS[:] = list(SURFACES)
UP = Vector((0, 0, 1))


# ---------------------------------------------------------------- Shapes of this map
def rot(degrees, at=(0, 0, 0)):
    return Matrix.Translation(at) @ Matrix.Rotation(math.radians(degrees), 4, "Z")


def polar(r, a, centre=(0.0, 0.0), z=0.0):
    return Vector((centre[0] + r * math.cos(math.radians(a)), centre[1] + r * math.sin(math.radians(a)), z))


def arc_solid(centre, r0, r1, a0, a1, z0, z1, step=6.0):
    """The collision of a curved wall or slab between two radii and two angles (degrees)."""
    n = max(1, round((a1 - a0) / step))
    for i in range(n):
        a, b = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        if r0 <= 0.01:
            tri = [Vector((*centre, 0.0)), polar(r1, a, centre), polar(r1, b, centre)]
            collide([p + UP * z for z in (z0, z1) for p in tri], [(0, 2, 1), (3, 4, 5), (1, 2, 5, 4)])
            continue
        ring = [polar(r0, a, centre), polar(r1, a, centre), polar(r1, b, centre), polar(r0, b, centre)]
        collide([p + UP * z0 for p in ring] + [p + UP * z1 for p in ring], HEX)


def pours(centre, r0, r1, a0, a1, z0, z1, slot, count, bevel=0.02, step=2.0):
    """A curved slab drawn as separate pours."""
    for i in range(count):
        curved(centre, r0, r1, a0 + (a1 - a0) * i / count, a0 + (a1 - a0) * (i + 1) / count, z0, z1, slot, bevel, step)


def line_solid(points, half, z0, z1, offset=0.0):
    """The collision of a slab along a line of points in the plane, offset to its left."""
    sides = []
    for i, p in enumerate(points):
        d = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        n = Vector((-d.y, d.x, 0))
        sides.append((p + n * (offset - half), p + n * (offset + half)))
    for (a, b), (c, d) in zip(sides, sides[1:]):
        collide([a + UP * z0, c + UP * z0, d + UP * z0, b + UP * z0, a + UP * z1, c + UP * z1, d + UP * z1, b + UP * z1], HEX)


def column(a, b, ra, rb, slot, sides=12, col=True, profile=None):
    """A round, tapered column from a to b. sides is only the collision's. profile: (distance, radius) to draw in place of a plain one."""
    a, b = Vector(a), Vector(b)
    length = (b - a).length
    if slot:
        c = min(0.03, ra * 0.15)
        lathe(a, b - a, profile or [(0, ra - c), (c, ra), (length - c, rb), (length, rb - c)], slot, edges=(0, 2) if not profile else ())
    if col:
        _, u, v = frame(b - a)
        ring = [u * math.cos(2 * math.pi * i / sides) + v * math.sin(2 * math.pi * i / sides) for i in range(sides)]
        collide([a + r * ra for r in ring] + [b + r * rb for r in ring],
                [(i, (i + 1) % sides, sides + (i + 1) % sides, sides + i) for i in range(sides)] + [tuple(reversed(range(sides))), tuple(range(sides, 2 * sides))])


def bar(points, radius, slot="Iron"):
    """A round bar through points, its ends rounded off."""
    points = [Vector(p) for p in points]
    a, b = (points[0] - points[1]).normalized() * radius, (points[-1] - points[-2]).normalized() * radius
    sweep([points[0] + a] + points + [points[-1] + b], [radius * 0.55] + [radius] * len(points) + [radius * 0.55], slot, 12)


def post(p, height, slot="Iron", foot=True):
    lathe(p, UP, [(0, 0.03), (height, 0.03)], slot, 14, caps=(False, False))
    if foot:
        lathe(p, UP, [(0, 0.075), (0.01, 0.075), (0.014, 0.07)], slot, 16, caps=(False, True))
        for k in range(4):
            bolt(Vector(p) + polar(0.055, 45 + 90 * k, z=0.012), UP, 0.008)
    lathe(p + UP * (height * 0.52 - 0.03), UP, [(0, 0.031), (0.012, 0.036), (0.05, 0.036), (0.06, 0.031)], slot, 14, caps=(False, False))


def railing(a, b, slot="Iron", hang=None):
    """Welded tube on bolted feet. The collision is square bars of the same thickness. hang: the way to the slab, for posts that
    stand just off its edge: they're bolted to its side."""
    a, b = Vector(a), Vector(b)
    count = max(1, round((b - a).length / 2.0))
    for i in range(count + 1):
        p = a + (b - a) * i / count
        beam(p, p + UP * 1.05, 0.06, 0.06, slot, show=False)
        post(p, 1.05, slot, not hang)
        if hang:
            way = Vector(hang)
            lathe(p - UP * 0.3, UP, [(0, 0.022), (0.02, 0.03), (0.31, 0.03)], slot, 14, caps=(True, False))
            for z in (-0.24, -0.07):
                beam(p + UP * z, p + UP * z + way * 0.1, 0.05, 0.05, slot, 0.006, col=False)
            beam(p + way * 0.092 - UP * 0.3, p + way * 0.092, 0.14, 0.02, slot, 0.004, col=False)
    for h in (0.55, 1.05):
        beam(a + UP * h, b + UP * h, 0.06, 0.06, slot, show=False)
        bar([a + UP * h, b + UP * h], 0.03, slot)


def coping(x0, x1, y0, y1, z0, z1, slot="Concrete", step=2.6):
    """Capping stones along a wall, with joints between them. No collision."""
    long_x = x1 - x0 > y1 - y0
    a, b = (x0, x1) if long_x else (y0, y1)
    n = max(1, round((b - a) / step))
    for i in range(n):
        p, q = a + (b - a) * i / n + 0.003, a + (b - a) * (i + 1) / n - 0.003
        box(*((p, q, y0, y1) if long_x else (x0, x1, p, q)), z0, z1, slot, 0.025, col=False)


def wall(x0, x1, y0, y1, z0, z1, slot="Board", step=2.6, bevel=0.015):
    """A cast wall drawn as pours, over one collision box."""
    coping(x0, x1, y0, y1, z0, z1, slot, step)
    box(x0, x1, y0, y1, z0, z1, slot, show=False)


def brick(x0, x1, y0, y1, z0, z1, col=True):
    """Brickwork whose courses line up with every other piece's."""
    box(x0, x1, y0, y1, z0, z1, "Brick", 0, col, vary=False)


def surround(at, half, a, b, sill, head, along_x):
    """A steel frame round an opening in a wall, a concrete lintel over it and, for a window, a sill. No collision."""
    def piece(p, q, out, z0, z1, name, bevel=0.012):
        box(*((p, q, at - out, at + out) if along_x else (at - out, at + out, p, q)), z0, z1, name, bevel, col=False)

    for s, t in ((a, 1), (b, -1)):
        piece(*sorted((s - 0.01 * t, s + 0.05 * t)), half + 0.02, sill if sill else 0.005, head - 0.002, "Iron")
    piece(a, b, half + 0.02, head - 0.05, head + 0.01, "Iron")
    piece(a - 0.22, b + 0.22, half + 0.035, head + 0.005, head + 0.23, "Concrete", 0.02)
    if sill:
        piece(a - 0.12, b + 0.12, half + 0.07, sill - 0.09, sill + 0.012, "Concrete", 0.02)


def pipe_run(points, radius, slot, flanges=(), straps=()):
    """A pipe through points, with bolted flanges and straps at (point, direction). No collision."""
    sweep(points, radius, slot)
    for at, way in flanges:
        way = Vector(way).normalized()
        at = Vector(at)
        lathe(at - way * 0.03, way, [(0, radius * 1.45), (0.005, radius * 1.5), (0.026, radius * 1.5), (0.028, radius * 1.42), (0.032, radius * 1.42),
                                     (0.034, radius * 1.5), (0.055, radius * 1.5), (0.06, radius * 1.45)], slot)
        _, u, v = frame(way)
        for k in range(8):
            t = math.radians(45 * k + 22.5)
            for s in (-1, 1):
                bolt(at + (u * math.cos(t) + v * math.sin(t)) * radius * 1.24 + way * 0.029 * s, way * s, max(0.008, radius * 0.07))
    for at, way in straps:
        way = Vector(way).normalized()
        lathe(Vector(at) - way * 0.025, way, [(0, radius + 0.002), (0.003, radius + 0.01), (0.047, radius + 0.01), (0.05, radius + 0.002)], "SteelDark", caps=(False, False))


def bend(a, corner, b, radius, steps=8):
    """Points that go from a round a corner to b."""
    a, corner, b = Vector(a), Vector(corner), Vector(b)
    p, q = corner + (a - corner).normalized() * radius, corner + (b - corner).normalized() * radius
    return [a] + [p.lerp(corner, t).lerp(corner.lerp(q, t), t) for t in (i / steps for i in range(steps + 1))] + [b]


def bulkhead(at, way):
    """A caged lamp on a wall or ceiling, facing way."""
    way = Vector(way).normalized()
    lathe(at, way, [(0, 0.15), (0.03, 0.15), (0.045, 0.135), (0.06, 0.125)], "SteelDark", 24)
    lathe(Vector(at) + way * 0.055, way, [(0, 0.11), (0.03, 0.105), (0.06, 0.08), (0.075, 0.04), (0.078, 0.002)], "LampWarm", 24, caps=(False, False))
    _, u, v = frame(way)
    for w in (u, v):
        sweep([Vector(at) + w * 0.125 + way * 0.05, Vector(at) + w * 0.12 + way * 0.1, Vector(at) + w * 0.06 + way * 0.15,
               Vector(at) - w * 0.06 + way * 0.15, Vector(at) - w * 0.12 + way * 0.1, Vector(at) - w * 0.125 + way * 0.05], 0.007, "SteelBare")


def pendant(at, top):
    """A shaded lamp hung from a ceiling at top, over a light at at."""
    at = Vector(at)
    lathe(Vector((at.x, at.y, top)), (0, 0, -1), [(0, 0.07), (0.03, 0.07), (0.04, 0.02)], "SteelDark", 20)
    bar([Vector((at.x, at.y, top)), at + UP * 0.36], 0.012, "SteelDark")
    lathe(at + UP * 0.38, (0, 0, -1), [(0, 0.05), (0.1, 0.06), (0.13, 0.1), (0.2, 0.22), (0.24, 0.25), (0.25, 0.245), (0.2, 0.2), (0.14, 0.09)], "Iron", 32, caps=(True, True))
    lathe(at + UP * 0.25, (0, 0, -1), [(0, 0.045), (0.05, 0.06), (0.1, 0.05), (0.125, 0.02)], "LampWarm", 20)


def rungs(x, y, z0, z1, way):
    """A ladder cast into a wall that faces way."""
    way = Vector(way)
    side = UP.cross(way)
    for i in range(int((z1 - z0) / 0.3)):
        p = Vector((x, y, z0 + 0.3 * i + 0.15))
        sweep([p - side * 0.2 - way * 0.02, p - side * 0.2 + way * 0.11, p - side * 0.17 + way * 0.13, p + side * 0.17 + way * 0.13,
               p + side * 0.2 + way * 0.11, p + side * 0.2 - way * 0.02], 0.012, "SteelBare")


# ---------------------------------------------------------------- Rock
def rough(x, y, size, seed=0.0):
    return mnoise.noise(Vector((x / size + seed, y / size - seed, seed * 0.37)))


def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3 - 2 * t)


# What the foot of the cliff collides with along the terrace, up to 3 m, where people walk: plain folds. What's drawn keeps to it.
FOOT_Y, FOOT_Z = 27.0, 3.0
columns, rows = range(180, 241), 84
old, old_faces = [], []
for i in columns:
    y = -330.0 + 660.0 * i / 420
    away = max(0.0, abs(y) - 30.0)
    foot = -61.5 - 0.10 * away - 9.0 * smooth(0, 40, away) * (0.6 + rough(y, 3.0, 37.0, 4.0))
    for j in range(rows + 1):
        h = -17.0 + 92.0 * (j / rows) ** 1.25
        lean = y + 0.35 * h
        crack = 1.0 - min(1.0, abs(rough(lean, h * 0.25, 9.0, 8.0)) * 5.0)
        fold = 3.0 * rough(y, h * 0.5, 17.0, 1.0) + 1.3 * rough(lean, h * 0.3, 5.5, 2.0) + 0.4 * rough(lean, h * 0.4, 2.2, 3.0) - 1.5 * crack ** 2 + 0.5 * rough(y * 0.2, h, 3.0, 9.0)
        calm = 0.35 + 0.65 * smooth(0, 14, away + max(0.0, h - 5.0))
        old.append(Vector((foot - 0.42 * max(0.0, h) - 0.0022 * max(0.0, h) ** 2 + (fold - 2.0) * calm, y, h + 0.5 * rough(y, h, 7.0, 5.0))))
for i in range(len(columns) - 1):
    for j in range(rows):
        a = i * (rows + 1) + j
        old_faces += [(a, a + rows + 1, a + rows + 2), (a, a + rows + 2, a + 1)]
old_tree = BVHTree.FromPolygons(old, old_faces)


def foot_x(y, z):
    return old_tree.ray_cast(Vector((-45.0, y, z)), Vector((-1, 0, 0)))[0].x


# How far the rock stands out, on a fine grid of y along the cliff and height.
CELL, Y0_R, H0_R = 0.1, -331.0, -18.0
grid_y, grid_h = Y0_R + CELL * np.arange(6621), H0_R + CELL * np.arange(941)
Y, H = np.meshgrid(grid_y, grid_h, indexing="ij")
rng = np.random.default_rng(41)
away = np.maximum(0, np.abs(Y) - 30)
high = np.maximum(0, H)
calm = 0.35 + 0.65 * ease(0, 14, away + np.maximum(0, H - 5))
gully = np.maximum(0, 1 - np.abs(value_noise(Y + 0.35 * H, H * 0.25, 31, 3)) * 4)
fold = 3.4 * value_noise(Y, H * 0.45, 19, 1) + 1.2 * value_noise(Y + 0.3 * H, H * 0.4, 7, 2) - 3.0 * gully ** 1.5
base = -61.5 - 0.10 * away - 9.0 * ease(0, 40, away) * (0.6 + value_noise(Y, H * 0 + 3, 37, 4)) - 0.42 * high - 0.0022 * high ** 2 + (fold - 2.0) * calm
through = H - 0.17 * Y + 1.6 * value_noise(Y, H, 24, 5) + 0.7 * value_noise(Y, H, 7, 6) + 0.22 * value_noise(Y, H, 2.2, 12)  # Up through the beds, which dip along the gorge.
lean = Y + 0.12 * H + 0.5 * value_noise(Y, H, 4, 13)
large, tone = beds(lean, through, (1.0, 5.2), (1.6, 9.0), 0.46, rng)
small, small_tone = beds(lean + 0.4 * value_noise(Y, H, 3, 7), through + 0.15 * value_noise(Y, H, 2.5, 8), (0.35, 1.3), (0.45, 3.0), 0.3, rng)
fade = 0.5 + 0.75 * value_noise(Y, H, 13, 9)  # Beds show more in some places than in others.
grain = 0.07 * value_noise(Y, H, 0.9, 10) + 0.04 * value_noise(Y, H, 0.35, 11)
broken = large * np.clip(fade + 0.35, 0.12, 1.15) + 0.55 * small * np.clip(1.2 - fade, 0.3, 1.0) + grain
# Along the terrace the foot keeps to its collision, and nothing makes a ledge that one could jump to.
apart = ease(FOOT_Y, FOOT_Y + 9, np.abs(Y))
shown = np.maximum(ease(7.0, 11.5, H), apart)
free = np.maximum(ease(FOOT_Z, 7.0, H), apart)
rise = np.arange(-1.0, 7.3, 0.25)
reach = np.arange(-FOOT_Y - 9.5, FOOT_Y + 9.6, 0.25)
known = np.array([[foot_x(y, z) for z in rise] for y in reach])
plain = blur(sample(known, (Y - reach[0]) / 0.25, (H - rise[0]) / 0.25), 3)
SURFACE = np.where(free < 1, plain, 0) * (1 - free) + base * free + broken * shown + np.clip(0.55 * small + 0.3 * large + 0.8 * grain - 0.05, -0.2, 0.03) * (1 - shown)
bulge = SURFACE - blur(SURFACE, 5)
levels = [(0.0, blur(SURFACE, 0.6)), (0.5, blur(SURFACE, 1.8)), (1.2, blur(SURFACE, 4))]
del Y, H, away, high, calm, gully, fold, base, through, lean, large, small, fade, grain, broken, apart, shown, free, plain


def spread(fine, start, end, first, growth, most):
    """Points from start to end, first apart, and further apart by growth up to most beyond the fine part."""
    result, step = [start], first
    while result[-1] < end:
        if result[-1] >= fine:
            step = min(most, step * growth)
        result.append(result[-1] + step)
    return result


def rock_grid(ys, hs):
    """The rock's points at these places, taking no more detail than they can hold."""
    ys, hs = np.array(ys), np.array(hs)
    gap = np.maximum(np.gradient(ys)[:, None], np.gradient(hs)[None, :] * 0.8)
    i, j = np.meshgrid((ys - Y0_R) / CELL, (hs - H0_R) / CELL, indexing="ij")
    x = sample(levels[0][1], i, j)
    for (a, _), (b, field) in zip(levels, levels[1:]):
        t = np.clip((gap - max(a, 0.22)) / (b - max(a, 0.22)), 0, 1)
        x = np.where(t > 0, x * (1 - t) + sample(field, i, j) * t, x)
    return np.stack([x, np.broadcast_to(ys[:, None], x.shape), np.broadcast_to(hs[None, :], x.shape)], -1), i, j


def grid_faces(points):
    """Two triangles for each cell of a grid of points, split along its shorter diagonal."""
    n, m = points.shape[:2]
    a = (np.arange(n - 1)[:, None] * m + np.arange(m - 1)[None, :])
    b, c, d = a + m, a + m + 1, a + 1
    flat = points.reshape(-1, 3)
    cut = (np.linalg.norm(flat[a] - flat[c], axis=-1) <= np.linalg.norm(flat[b] - flat[d], axis=-1))[..., None, None]
    return np.where(cut, np.stack([np.stack([a, b, c], -1), np.stack([a, c, d], -1)], 2), np.stack([np.stack([a, b, d], -1), np.stack([b, c, d], -1)], 2))


half = [0.1 * k for k in range(270)] + spread(44, 27.0, 330.0, 0.2, 1.02, 1.2)  # Finest where one can stand beside it.
ys = [-y for y in reversed(half[1:])] + half
hs = [-17.0, -13.0, -10.5] + [-9.2 + 0.2 * k for k in range(46)] + [0.1 * k for k in range(60)] + spread(27, 6.0, 75.0, 0.2, 1.05, 0.9)
points, at_i, at_j = rock_grid(ys, hs)
CLIFF = {"points": points, "faces": grid_faces(points),
         "colors": np.stack([np.clip(sample(bulge, at_i, at_j) * 2.6, 0, 1), sample(tone, np.round(at_i), np.round(at_j)) * 0.6 + sample(small_tone, np.round(at_i), np.round(at_j)) * 0.4,
                             np.clip(sample(bulge, at_i, at_j) * -2.6, 0, 1)], -1)}

# The gorge's side, in pieces no bigger than the engine lights well: (from y, to y, whether it's the part below 30 m). They're drawn
# from CLIFF, at the end. Only what one can reach collides: bots map all of it.
cuts = [-330.0, -200.0, -120.0, -75.0, -44.0, -22.0, 0.0, 22.0, 44.0, 75.0, 120.0, 200.0, 330.0]
PIECES = {f"Cliff{i}{'Low' if low else 'High'}": (a, b, low) for i, (a, b) in enumerate(zip(cuts, cuts[1:])) for low in (True, False)}
solid_verts, solid_faces = [], []
near_y, near_h = np.arange(-40.0, 40.01, 0.4), np.arange(-9.2, 30.01, 0.4)
points, _, _ = rock_grid(near_y, near_h)
inner = np.abs(near_y) < FOOT_Y - 0.5
skip = (inner[1:] & inner[:-1])[:, None] & (near_h[1:] < FOOT_Z - 0.05)[None, :]
faces = grid_faces(points)[~skip].reshape(-1, 3)
used, faces = np.unique(faces, return_inverse=True)
solid_verts += points.reshape(-1, 3)[used].tolist()
solid_faces += faces.reshape(-1, 3).tolist()
mesh = bmesh.new()
for v in old:
    mesh.verts.new(v)
mesh.verts.ensure_lookup_table()
for f in old_faces:
    mesh.faces.new([mesh.verts[k] for k in f])
for at, out in (((0, 0, FOOT_Z), (0, 0, 1)), ((0, FOOT_Y, 0), (0, 1, 0)), ((0, -FOOT_Y, 0), (0, -1, 0))):
    bmesh.ops.bisect_plane(mesh, geom=mesh.verts[:] + mesh.edges[:] + mesh.faces[:], plane_co=at, plane_no=out, clear_outer=True)
bmesh.ops.triangulate(mesh, faces=mesh.faces[:])
mesh.verts.index_update()
solid_faces += [tuple(len(solid_verts) + v.index for v in f.verts) for f in mesh.faces]
solid_verts += [v.co[:] for v in mesh.verts]
mesh.free()
for name, (a, b, low) in PIECES.items():
    module(name)
    chosen = [f for f in solid_faces if low and a <= sum(solid_verts[k][1] for k in f) / 3 < b]
    used = {k: i for i, k in enumerate(sorted({k for f in chosen for k in f}))}
    collide([solid_verts[k] for k in used], [tuple(used[k] for k in f) for f in chosen])

module("Rubble")  # What has fallen from it, along the terrace. In place, west. Nothing collides: it's small.
rng = np.random.default_rng(12)
for k in range(230):
    y = rng.uniform(-23.4, 25.2)
    size = 0.05 + 0.24 * rng.random() ** 2.6
    x = foot_x(y, 0.1) + rng.uniform(-0.1, 0.12) + abs(rng.normal(0, 0.28)) * (1.2 - size * 2)
    shape, faces = stone(size * rng.uniform((0.8, 0.7, 0.45), (1.25, 1.1, 0.8)), rng, 7, 2 if size < 0.16 else 3)
    turn = rot(rng.uniform(0, 360), (x, y, size * 0.22))
    emit([turn @ v for v in shape], faces, "Rock")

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
emit(verts, faces, "Rock", vary=False)

# ---------------------------------------------------------------- Water
module("Water")
steps = np.sinh(np.linspace(-4.0, 4.0, 161)) / math.sinh(4.0) * 1100.0
xs = ys = steps.tolist()
n = len(xs)
in_drain = lambda x, y, r: min(math.hypot(x - DRAIN[0], y - DRAIN[1]), math.hypot(x + DRAIN[0], y + DRAIN[1])) < r
emit([(x, y, WATER_Z) for x in xs for y in ys], [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)
     if not in_drain((xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2, 12.0)], "Water", vary=False)
near = np.arange(-120.0, 120.1, 2.0).tolist()  # Bodies float in it, a little under.
n = len(near)
collide([(x, y, WATER_Z - 0.3) for x in near for y in near], [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)
        if not in_drain(near[i] + 1, near[j] + 1, 9.5)])

module("Falls")  # The water bending over the rim and down the shaft. Origin at the drain's middle.
profile = [(13.2, WATER_Z - 0.02), (12.2, WATER_Z + 0.03), (10.6, WATER_Z), (9.6, WATER_Z - 0.25), (8.8, WATER_Z - 0.9), (8.1, WATER_Z - 2.1), (7.4, WATER_Z - 4.2),
           (6.8, WATER_Z - 7.5), (6.4, WATER_Z - 12.0), (6.2, WATER_Z - 20.0), (6.2, WATER_Z - 34.0), (0.02, WATER_Z - 34.5)]
sides = 144
emit([polar(r, 360 * k / sides, z=z) for r, z in profile for k in range(sides)],
     [(i * sides + k, i * sides + (k + 1) % sides, (i + 1) * sides + (k + 1) % sides, (i + 1) * sides + k) for i in range(len(profile) - 1) for k in range(sides)], "Falls", vary=False)

# ---------------------------------------------------------------- Shore (in place, west)
module("Shore")
for x0, x1, y0, y1 in ((-64, -41, -24, 26), (-41, -36, -10, 26), (-41, -36, -24, -16)):
    box(x0, x1, y0, y1, DEEP_Z, 0.0, "Concrete", show=False)
for x0, x1, y0, y1, nx, ny in ((-64, -43.2, -24, 26, 5, 12), (-42.8, -41, -24, 26, 1, 12), (-41, -36, -10, 26, 1, 9), (-41, -36, -24, -16, 1, 2)):
    for i in range(nx):
        for j in range(ny):
            box(x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx, y0 + (y1 - y0) * j / ny, y0 + (y1 - y0) * (j + 1) / ny, -0.5, 0.0, "Concrete", 0.02, col=False)
box(-43.2, -42.8, -24, 26, -0.5, -0.09, "Black", 0, col=False)  # A drain along it: cover plates with a slot between.
for i in range(50):
    for x in (-43.2, -42.985):
        box(x + 0.004, x + 0.181, -24 + i + 0.004, -23 + i - 0.004, -0.05, 0.004, "SteelDark", 0.004, col=False)
for x, y in ((-47.0, 5.0), (-52.5, 21.5), (-46.0, -13.5)):  # Manholes.
    lathe((x, y, -0.02), UP, [(0, 0.42), (0.024, 0.42), (0.027, 0.415)], "SteelDark", 40, caps=(False, True))
    for k in range(-3, 4):
        w = math.sqrt(0.34 ** 2 - (0.09 * k) ** 2)
        box(x - w, x + w, y + 0.09 * k - 0.018, y + 0.09 * k + 0.018, 0.0, 0.012, "SteelDark", 0.004, col=False)
for a, b in ((-24, -16), (-10, 26)):  # The sea wall: two lifts of board-marked pours over a skirt.
    n = round((b - a) / 3.0)
    for i in range(n):
        p, q = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
        for z0, z1 in ((-4.3, -0.45), (SUNK_Z, -4.3)):
            box(-36.5, -36.0, p, q, z0, z1, "Board", 0.02, col=False)
        for z in (-1.3, -5.0):  # Weep holes.
            lathe((-36.03, (p + q) / 2, z), (1, 0, 0), [(0, 0.05), (0.07, 0.055), (0.075, 0.05), (0.075, 0.04), (0.03, 0.036)], "SteelDark", 16, caps=(False, False))
            lathe((-36.02, (p + q) / 2, z), (1, 0, 0), [(0, 0.04), (0.03, 0.04)], "Black", 16)
    box(-36.6, -35.96, a - 0.02, b + 0.02, -0.42, -0.02, "Concrete", 0.03, col=False)
for y0, y1 in ((-16.4, -15.985), (-10.015, -9.6)):  # The notch for the ramp.
    for x0, x1 in ((-41.0, -38.5), (-38.5, -36.0)):
        box(x0, x1, y0, y1, SUNK_Z, -0.45, "Board", 0.02, col=False)
box(-41.4, -40.985, -16, -10, SUNK_Z, -0.45, "Board", 0.02, col=False)
for y0, y1 in ((-24.0, -23.6), (25.6, 26.0)):
    for i in range(9):
        box(-64 + 3.11 * i, -60.89 + 3.11 * i, y0, y1, SUNK_Z, -0.45, "Board", 0.02, col=False)
# The ramp down to the walkway: grooved for grip, between plain margins.
A, B = Vector((-30.6, -13, LOW_Z)), Vector((-41, -13, 0.0))
way = (B - A).normalized()
normal = way.cross(UP.cross(way).normalized())
slope = beam(A - normal * 0.25, B - normal * 0.25, 4.0, 0.5, "ConcreteDark", show=False)
length = (B - A).length
for i in range(4):
    middle = -length / 2 + length * (i + 0.5) / 4
    solid(slope @ Matrix.Translation((middle, 0, 0)), (length / 4, 4.0, 0.5), "ConcreteDark", 0.02, col=False)
grooves(slope @ Matrix.Translation((0.1, 0, 0.25)), length - 0.6, 3.2, 0.32, "ConcreteDark")
for end in (-1, 1):
    solid(slope @ Matrix.Translation((end * (length / 2 - 0.12), 0, 0.237)), (0.2, 3.9, 0.04), "SteelDark", 0.006, col=False)
    for k in range(6):
        bolt(slope @ Vector((end * (length / 2 - 0.12), (k - 2.5) * 0.66, 0.257)), normal, 0.014)
box(-37, -35.8, -15, -11, DEEP_Z, -2.7, "Concrete", show=False)
box(-37, -35.8, -15, -11, SUNK_Z, -2.95, "BoardDark", 0.03, col=False)
box(-37.08, -35.72, -15.08, -10.92, -2.95, -2.7, "Concrete", 0.03, col=False)
for y0, y1 in ((-23.5, -17.5), (-9.0, -4.5), (-1.5, 3.5), (13.0, 19.5)):  # Parapets over the water.
    wall(-36.5, -36.0, y0, y1, 0.0, 1.05, "Board", 2.2)
    box(-36.6, -35.9, y0 - 0.1, y1 + 0.1, 1.05, 1.17, "ConcreteDark", show=False)
    coping(-36.6, -35.9, y0 - 0.1, y1 + 0.1, 1.05, 1.17, "Concrete", 1.5)
for y in (-23.8, 25.6):
    wall(-60, -36, y - 0.2, y + 0.2, 0.0, 1.05, "Board", 2.6)
    coping(-60.0, -35.95, y - 0.24, y + 0.24, 0.99, 1.06, "Concrete", 1.6)
for s, way in ((-15.9, -1), (-10.1, 1)):  # Beside the ramp.
    railing((-40.8, s, 0.0), (-36.2, s, 0.0), "Iron", (0, way, 0))
for y in (-20, -4, 10, 22):  # Buttresses down into the water.
    top = [(-36, y - 0.8, -1.2), (-35.7, y - 0.8, -1.2), (-35.7, y + 0.8, -1.2), (-36, y + 0.8, -1.2)]
    corners = [(-36, y - 0.8, DEEP_Z), (-33, y - 0.8, DEEP_Z), (-33, y + 0.8, DEEP_Z), (-36, y + 0.8, DEEP_Z)]
    block(corners, top, "ConcreteDark", show=False)
    t = (SUNK_Z - DEEP_Z) / (-1.2 - DEEP_Z)
    block([Vector(p).lerp(Vector(q), t) for p, q in zip(corners, top)], top, "BoardDark", 0.035, col=False)
rungs(-36.0, 24.3, -8.6, -0.45, (1, 0, 0))
rungs(-36.0, -23.0, -8.6, -0.45, (1, 0, 0))
for y in (-7.0, 1.6, 15.5):  # Mooring rings.
    box(-36.02, -35.965, y - 0.12, y + 0.12, -2.65, -2.35, "SteelDark", 0.008, col=False)
    sweep(arc((-35.93, y, -2.63), (0, 1, 0), (0, 0, 1), 0.13, 0, 345, 23), 0.018, "SteelBare", closed=True)
# A board that shows how high the water is.
box(-36.01, -35.955, -2.95, -2.55, -8.6, -0.8, "PaintWhite", 0.006, col=False)
for i in range(38):
    z = -8.4 + 0.2 * i
    box(-35.96, -35.951, -2.93, -2.8 if i % 5 else -2.62, z - 0.03, z + 0.03, "Black", 0, col=False)
for x, y, z in ((-36.0, 17.2, -2.6), (-36.0, -21.5, -2.9)):  # Outfalls.
    lathe((x - 0.02, y, z), (1, 0, 0), [(0, 0.42), (0.1, 0.42), (0.14, 0.38), (0.14, 0.31), (0.12, 0.3), (0.0, 0.3)], "Concrete", 40, caps=(False, False), edges=(1, 2))
    lathe((x - 0.01, y, z), (1, 0, 0), [(0, 0.3), (0.03, 0.3)], "Black", 40)
    for k in range(-1, 2):
        bar([(x + 0.09, y + 0.15 * k, z - 0.27), (x + 0.09, y + 0.15 * k, z + 0.27)], 0.016, "SteelDark")

# ---------------------------------------------------------------- The walkway round the drain (in place, west)
module("Walkway")
arc_solid(DRAIN, DRAIN_R, WALK_R, 0, 360, LOW_Z - 0.5, LOW_Z, 5.0)
arc_solid(DRAIN, DRAIN_R - 0.12, DRAIN_R + 0.12, 0, 360, LOW_Z - 0.7, LOW_Z + 0.12, 5.0)
pours(DRAIN, DRAIN_R + 0.02, WALK_R, 0, 360, LOW_Z - 0.5, LOW_Z, "Concrete", 18)
pours(DRAIN, DRAIN_R - 0.12, DRAIN_R + 0.12, 7.5, 367.5, LOW_Z - 0.7, LOW_Z + 0.12, "Iron", 24, 0.02, 1.5)
for a in range(0, 360, 15):  # Splice plates over the rim's joints.
    turn = rot(a + 7.5, (*DRAIN, 0))
    r = DRAIN_R - 0.12
    solid(turn @ Matrix.Translation((r - 0.008, 0, LOW_Z - 0.29)), (0.024, 0.44, 0.56), "Iron", 0.005, col=False)
    for u in (-0.15, 0.15):
        for z in (-0.48, -0.29, -0.1):
            bolt(turn @ Vector((r - 0.02, u, LOW_Z + z)), turn.to_3x3() @ Vector((-1, 0, 0)), 0.018)
for a in range(0, 360, 30):
    p = polar(10.9, a + 15, DRAIN)
    column((p.x, p.y, DEEP_Z), (p.x, p.y, LOW_Z - 0.45), 0.55, 0.45, None, 12)
    column((p.x, p.y, SUNK_Z), (p.x, p.y, LOW_Z - 0.72), 0.505, 0.455, "BoardDark", col=False)
    lathe((p.x, p.y, LOW_Z - 0.85), UP, [(0, 0.46), (0.1, 0.5), (0.2, 0.66), (0.24, 0.68), (0.36, 0.68)], "Concrete", 40, edges=(2,))
    q = polar(9.1, a + 15, DRAIN)
    girder((p.x, p.y, LOW_Z - 1.6), (q.x, q.y, LOW_Z - 0.62), 0.24, "Iron", col=False)
    turn = rot(a + 15, (*DRAIN, 0))
    lathe((p.x, p.y, LOW_Z - 1.78), UP, [(0, 0.475), (0.0, 0.5), (0.34, 0.497), (0.34, 0.47)], "Iron", 40, caps=(False, False))
    solid(turn @ Matrix.Translation((9.16, 0, LOW_Z - 0.6)), (0.3, 0.34, 0.2), "Iron", 0.01, col=False)
for a0, a1 in ((66, 98), (112, 150), (196, 226), (240, 282), (296, 318)):  # Cover on the outer edge, open between.
    arc_solid(DRAIN, WALK_R - 0.35, WALK_R, a0, a1, LOW_Z, LOW_Z + 1.05)
    n = round((a1 - a0) / 11)
    pours(DRAIN, WALK_R - 0.345, WALK_R - 0.005, a0, a1, LOW_Z - 0.01, LOW_Z + 0.97, "Board", n, 0.015, 1.5)
    pours(DRAIN, WALK_R - 0.375, WALK_R + 0.025, a0 - 0.1, a1 + 0.1, LOW_Z + 0.96, LOW_Z + 1.06, "Concrete", n, 0.025, 1.5)
for a0, a1 in ((60, 120), (150, 210), (240, 300)):  # A rail over the drain, broken where the pump stands are.
    ring = [polar(DRAIN_R + 0.1, a0 + (a1 - a0) * i / 10, DRAIN, LOW_Z) for i in range(11)]
    for p, q in zip(ring, ring[1:]):
        beam(p, p + UP, 0.06, 0.06, "Iron", show=False)
        beam(p + UP, q + UP, 0.06, 0.06, "Iron", show=False)
        beam(p + UP * 0.5, q + UP * 0.5, 0.05, 0.05, "Iron", show=False)
        post(p + UP * 0.115, 0.885)
    fine = [polar(DRAIN_R + 0.1, a0 + (a1 - a0) * i / 40, DRAIN, LOW_Z) for i in range(41)]
    out = [(fine[0] - fine[1]).normalized(), (fine[-1] - fine[-2]).normalized()]
    turns = [[p + UP * 0.75 + (way * math.cos(t) + UP * math.sin(t)) * 0.25 for t in (math.radians(90 - 180 * k / 12) for k in range(13))] for p, way in zip((fine[0], fine[-1]), out)]
    sweep([p + UP for p in fine] + turns[1][1:-1] + [p + UP * 0.5 for p in reversed(fine)] + list(reversed(turns[0][1:-1])), 0.028, "Iron", 12, closed=True)
TOWARD = math.degrees(math.atan2(-DRAIN[1], -DRAIN[0]))
c, d = polar(WALK_R - 1.0, TOWARD, DRAIN), polar(DECK_R - 2.0, TOWARD + 180)
beam((c.x, c.y, LOW_Z - 0.27), (d.x, d.y, LOW_Z - 0.27), 4.0, 0.5, "Concrete", 0.03)  # To the gallery under the tower.

# ---------------------------------------------------------------- Crest road (in place, west)
module("Road")
knots = [Vector(p) for p in ((-37.5, 7.8, 0), (-36, 8, 0), (-29, 9.6, 0), (-21, 9.2, 0), (-14, 6.2, 0), (-8.5, 3.2, 0), (-6, 2.2, 0))]


def curve(t):
    t = min(max(t, 0.0), 0.9999) * (len(knots) - 3)
    i, t = int(t), t - int(t)
    a, b, c, d = knots[i:i + 4]
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)


def road(t0, t1, o0, o1, z0, z1, slot, bevel=0.02):
    """A strip of the road, in steps of a 28th of it."""
    n = max(2, round((t1 - t0) * 4))
    line = [curve((t0 + (t1 - t0) * i / n) / 28) for i in range(n + 1)]
    ribbon(line, o0, o1, z0, z1, slot, bevel, [curve(t / 28 + 0.002) - curve(t / 28 - 0.002) for t in (t0, t1)])


line = [curve(i / 28) for i in range(29)]
line_solid(line, 3.5, -0.7, -0.01)
for s in (2.4, -2.4):
    line_solid(line, 0.9, -1.9, -0.7, s)
for i in range(7):  # One span at a time: slab, surface, and a girder under each side with a flange at its foot.
    a, b = 4 * i, 4 * i + 4
    road(a, b, -3.5, 3.5, -0.7, -0.06, "Board", 0.03)
    road(a, b, -3.08, 3.08, -0.1, -0.01, "Asphalt", 0.012)
    for s in (2.4, -2.4):
        road(a, b, s - 0.62, s + 0.62, -1.7, -0.68, "Board", 0.02)
        road(a, b, s - 0.9, s + 0.9, -1.9, -1.62, "Board", 0.05)
for i in range(14):  # The line down its middle.
    if i % 2 == 0:
        road(2 * i + 0.3, 2 * i + 1.7, -0.06, 0.06, -0.03, -0.006, "Marking", 0)
for side, i0, i1 in ((1, 2, 8), (1, 12, 17), (-1, 5, 11), (-1, 15, 20)):  # Parapets on one side and then the other.
    line_solid(line[i0:i1 + 1], 0.2, -0.05, 1.05, side * 3.3)
    line_solid(line[i0:i1 + 1], 0.28, 1.05, 1.17, side * 3.3)
    for i in range(i0, i1):
        road(i, i + 1, side * 3.3 - 0.2, side * 3.3 + 0.2, -0.05, 1.06, "Board", 0.015)
        road(i, i + 1, side * 3.3 - 0.28, side * 3.3 + 0.28, 1.05, 1.17, "PaintWhite", 0.02)
for side in (1, -1):
    line_solid(line, 0.2, -0.05, 0.16, side * 3.3)
    for i in range(0, 28, 2):
        road(i, i + 2, side * 3.3 - 0.2, side * 3.3 + 0.2, -0.05, 0.16, "Concrete", 0.035)
    for t in (3, 10, 18, 24):  # Scuppers through the kerb, and the spouts under them.
        p, way = curve(t / 28), (curve(t / 28 + 0.01) - curve(t / 28 - 0.01)).normalized()
        out = Vector((-way.y, way.x, 0)) * side
        turn = rot(math.degrees(math.atan2(way.y, way.x)), p + out * 3.0)
        solid(turn @ Matrix.Translation((0, 0, -0.03)), (0.5, 0.18, 0.05), "SteelDark", 0.006, col=False)
        solid(turn @ Matrix.Translation((0, 0, -0.008)), (0.4, 0.05, 0.01), "Black", 0, col=False)
        sweep(bend(p + out * 3.42 - UP * 0.5, p + out * 3.72 - UP * 0.5, p + out * 3.72 - UP * 1.2, 0.12), 0.055, "SteelDark")
for t in (0.2, 0.52, 0.8):
    p = curve(t)
    box(p.x - 0.9, p.x + 0.9, p.y - 2.9, p.y + 2.9, DEEP_Z, -1.8, "Concrete", show=False)
    box(p.x - 1.1, p.x + 1.1, p.y - 3.1, p.y + 3.1, -2.4, -1.85, "ConcreteDark", 0.05)
    for z0, z1 in ((SUNK_Z, -5.6), (-5.6, -2.4)):
        box(p.x - 0.9, p.x + 0.9, p.y - 2.9, p.y + 2.9, z0, z1, "BoardDark", 0.06, col=False)
    way = (curve(t + 0.01) - curve(t - 0.01)).normalized()
    for s in (2.4, -2.4):  # Bearings.
        q = p + Vector((-way.y, way.x, 0)) * s
        solid(rot(math.degrees(math.atan2(way.y, way.x)), (q.x, q.y, -1.875)), (0.7, 1.1, 0.07), "Black", 0.01, col=False)
curved((0, 0), DECK_R, DECK_R + 0.32, 139, 179, -0.03, 0.006, "SteelDark", 0.006)  # The joint where it meets the tower's deck.

# ---------------------------------------------------------------- Intake tower (whole, in place)
module("Tower")
arc_solid((0, 0), 0, DECK_R, 0, 360, -0.5, 0.0, 7.5)
arc_solid((0, 0), DECK_R - 0.1, DECK_R + 0.15, 0, 360, -0.75, -0.02, 7.5)
arc_solid((0, 0), 0, DECK_R - 1.0, 0, 360, LOW_Z - 0.6, LOW_Z, 7.5)
for r0, r1, z0, z1, count, slot in ((8.3, DECK_R, -0.5, 0.0, 24, "Concrete"), (5.35, 8.3, -0.5, 0.0, 16, "Concrete"),
                                    (6.4, DECK_R - 1.0, LOW_Z - 0.6, LOW_Z, 20, "ConcreteDark"), (2.8, 6.4, LOW_Z - 0.6, LOW_Z, 12, "ConcreteDark")):
    pours((0, 0), r0, r1, 0, 360, z0, z1, slot, count)
lathe((0, 0, -0.5), UP, [(0, 5.36), (0.499, 5.36)], "ConcreteDark", 96)
pours((0, 0), DECK_R - 0.1, DECK_R + 0.15, 0, 360, -0.75, -0.02, "Board", 16, 0.03)
column((0, 0, DEEP_Z), (0, 0, LOW_Z - 0.55), 7.6, 6.6, None, 32)
column((0, 0, SUNK_Z), (0, 0, LOW_Z - 0.55), 7.02, 6.6, "Board", col=False)
curved((0, 0), 6.5, 7.0, 0, 360, LOW_Z - 1.1, LOW_Z - 0.6, "Concrete", 0.06)
column((0, 0, LOW_Z), (0, 0, -0.5), 2.9, 2.9, None, 24)
ring = [polar(2.9, 360 * i / 96) for i in range(97)]  # Brickwork round the shaft, whose courses meet: 81 bricks round.
emit([p + UP * z for z in (LOW_Z, -0.5) for p in ring], [(i, i + 1, 98 + i, 97 + i) for i in range(96)], "Brick",
     [[(81 * 0.225 * i / 96, LOW_Z), (81 * 0.225 * (i + 1) / 96, LOW_Z), (81 * 0.225 * (i + 1) / 96, -0.5), (81 * 0.225 * i / 96, -0.5)] for i in range(96)], vary=False)
curved((0, 0), 2.86, 3.02, 0, 360, LOW_Z, LOW_Z + 0.3, "ConcreteDark", 0.03)
curved((0, 0), 2.86, 3.02, 0, 360, -0.72, -0.5, "ConcreteDark", 0.03)
lathe((0, 0, LOW_Z + 1.1), UP, [(0, 2.88), (0, 3.02), (0.02, 3.04), (0.23, 3.04), (0.25, 3.02), (0.25, 2.88)], "Brass", 96, caps=(False, False), edges=(1, 3))
for a in range(0, 360, 15):
    bolt(polar(3.035, a, z=LOW_Z + 1.225), polar(1, a), 0.03, "Brass")
for a in (30, 38, 210, 218):  # Pipes up the shaft.
    p, q = polar(3.12, a, z=LOW_Z), polar(3.12, a, z=-0.5)
    pipe_run([p, q], 0.07, "Iron", [(p + UP * 0.6, UP), (p + UP * 2.6, UP)], [(p + UP * 1.85, UP)])
    lathe(p, UP, [(0, 0.12), (0.02, 0.12), (0.03, 0.08)], "SteelDark", 24, caps=(False, True))
for a in range(0, 360, 45):
    p = polar(8.9, a + 12)
    column((p.x, p.y, LOW_Z), (p.x, p.y, -0.5), 0.36, 0.36, None, 12)
    lathe((p.x, p.y, LOW_Z), UP, [(0, 0.40), (0.12, 0.40), (0.16, 0.36), (2.45, 0.36), (2.62, 0.40), (3.05, 0.47)], "Concrete", 40, edges=(1,))
    box(p.x - 0.5, p.x + 0.5, p.y - 0.5, p.y + 0.5, -0.95, -0.5, "Concrete", 0.04)
    turn = rot(a + 12)  # A rib under the deck from the shaft out over each column.
    solid(turn @ Matrix.Translation((6.9, 0, -0.62)), (8.0, 0.3, 0.26), "Board", 0.02, col=False)
APOTHEM, WALL = 5.0, 0.4
HALF = APOTHEM * math.tan(math.radians(22.5))


def panel(side, u0, u1, z0, z1, slot, out=0.0, thick=WALL, apothem=APOTHEM, bevel=0.02, col=True):
    """A piece of one of the eight walls: u along it, z up it."""
    matrix = rot(45 * side) @ Matrix.Translation((apothem - thick / 2 + out, (u0 + u1) / 2, (z0 + z1) / 2))
    size = (thick, u1 - u0, z1 - z0)
    if slot == "Brick":  # Its courses line up along the wall.
        verts, faces = box_mesh(size, 0)
        middle = Vector((0, (u0 + u1) / 2, (z0 + z1) / 2))
        emit([matrix @ Vector(v) for v in verts], faces, slot, [planar([Vector(verts[i]) + middle for i in f]) for f in faces], vary=False)
        solid(matrix, size, slot, col=col, show=False)
    else:
        solid(matrix, size, slot, bevel, col)


for side in range(8):
    turn = rot(45 * side)
    way = turn.to_3x3() @ Vector((1, 0, 0))
    if side % 2:  # A doorway.
        panel(side, -HALF, -1.0, 0, 4.5, "Brick")
        panel(side, 1.0, HALF, 0, 4.5, "Brick")
        panel(side, -1.0, 1.0, 2.6, 4.5, "Brick")
        panel(side, -1.25, 1.25, 2.6, 2.85, "Concrete", 0.08)
        panel(side, -1.22, 1.22, 2.6, 2.83, "Concrete", 0.0, 0.44, col=False)
        opening = (1.0, 0.0, 2.6)
        panel(side, -1.0, 1.0, 0.0, 0.012, "SteelDark", 0.05, 0.5, bevel=0.005, col=False)  # Threshold.
        p = turn @ Vector((APOTHEM, 1.42, 2.25))
        bulkhead(p, way)
    else:  # A window.
        panel(side, -HALF, HALF, 0, 1.1, "Brick")
        panel(side, -HALF, HALF, 2.3, 4.5, "Brick")
        panel(side, -HALF, -1.3, 1.1, 2.3, "Brick")
        panel(side, 1.3, HALF, 1.1, 2.3, "Brick")
        panel(side, -1.45, 1.45, 0.98, 1.1, "Concrete", 0.1)
        panel(side, -1.55, 1.55, 2.3, 2.52, "Concrete", 0.03, 0.46, col=False)
        opening = (1.3, 1.1, 2.3)
        panel(side, -HALF, HALF, ROOF_Z, ROOF_Z + 1.0, "Brick", 0.55, 0.35)  # The roof's parapet, open over the doors.
        panel(side, -HALF, HALF, ROOF_Z + 1.0, ROOF_Z + 1.12, "Concrete", 0.6, 0.45, col=True)
        for s in (-1, 1):  # Shutters folded back against the wall.
            for z in (1.25, 2.15):
                bar([turn @ Vector((APOTHEM + 0.03, s * 1.3, z - 0.05)), turn @ Vector((APOTHEM + 0.03, s * 1.3, z + 0.05))], 0.018, "SteelDark")
            panel(side, *sorted((s * 1.33, s * (HALF - 0.05))), 1.12, 2.28, "Iron", 0.05, 0.035, bevel=0.006, col=False)
            for z in (1.2, 1.7, 2.2):
                panel(side, *sorted((s * 1.33, s * (HALF - 0.05))), z - 0.03, z + 0.03, "Iron", 0.062, 0.02, bevel=0.005, col=False)
    w, sill, head = opening
    for s in (-1, 1):
        panel(side, *sorted((s * (w + 0.01), s * (w - 0.05))), sill + 0.004, head, "Iron", 0.02, WALL + 0.04, bevel=0.01, col=False)
    panel(side, -w, w, head - 0.05, head + 0.005, "Iron", 0.02, WALL + 0.04, bevel=0.01, col=False)
    k = 1 / math.cos(math.radians(22.5))
    for z0, z1, out, slot in ((0.0, 0.22, 0.06, "ConcreteDark"), (4.2, 4.32, 0.05, "Concrete"), (4.32, 4.5, 0.12, "Concrete")):  # Plinth and cornice.
        r0, r1 = (APOTHEM - 0.05) * k, (APOTHEM + out) * k
        ends = [(turn @ Vector((r * math.cos(math.radians(22.5)), r * s * math.sin(math.radians(22.5)), 0))) for r, s in ((r0, -1), (r1, -1), (r1, 1), (r0, 1))]
        if sill or z0:
            block([p + UP * z0 for p in ends], [p + UP * z1 for p in ends], slot, 0.015, col=False)
        else:
            for s in (-1, 1):
                panel(side, *sorted((s * 1.02, s * (HALF + 0.02))), z0, z1, slot, out, 0.1, bevel=0.015, col=False)
    a, b = polar(5.65 * k, 45 * side - 22.5), polar(5.65 * k, 45 * side + 22.5)
    verts = [Vector((0, 0, 4.5)), a + UP * 4.5, b + UP * 4.5, Vector((0, 0, ROOF_Z)), a + UP * ROOF_Z, b + UP * ROOF_Z]
    collide(verts, [(0, 2, 1), (3, 4, 5), (1, 2, 5, 4)])
    for f, g in ((0.062, 0.52), (0.52, 1.0)):  # The roof: sheets of lead with a roll between them, and its edge.
        block([a * f + UP * 4.7, a * g + UP * 4.7, b * g + UP * 4.7, b * f + UP * 4.7], [a * f + UP * ROOF_Z, a * g + UP * ROOF_Z, b * g + UP * ROOF_Z, b * f + UP * ROOF_Z], "Slate", 0.012, col=False)
    block([a * 0.8 + UP * 4.5, a * 0.985 + UP * 4.5, b * 0.985 + UP * 4.5, b * 0.8 + UP * 4.5], [a * 0.8 + UP * 4.75, a * 0.985 + UP * 4.75, b * 0.985 + UP * 4.75, b * 0.8 + UP * 4.75], "Concrete", 0.02, col=False)
    gutter = [p * (1 + 0.075 / 5.65) + UP * 4.78 for p in (a, b)]
    bar(gutter, 0.07, "SteelDark")
    if side % 2:
        down = turn @ Vector((APOTHEM + 0.09, HALF - 0.12, 0))
        top = Vector((*(gutter[1] * 0.94 + gutter[0] * 0.06).xy, 4.72))
        pipe_run([top, top - UP * 0.25] + bend(top - UP * 0.25, down + UP * 4.1, down + UP * 3.0, 0.1)[1:] + [down + UP * 0.05], 0.045, "SteelDark", (), [(down + UP * z, UP) for z in (0.6, 1.9, 3.2)])
lathe((0, 0, 4.7), UP, [(0, 0.4), (0.3, 0.4), (0.304, 0.39)], "SteelDark", 48)
column((0, 0, 0), (0, 0, 1.0), 1.0, 1.0, None, 20)  # The intake valve, and its wheel.
lathe((0, 0, 0), UP, [(0, 1.0), (0.06, 1.0), (0.07, 0.99), (0.075, 0.9), (0.1, 0.88), (0.74, 0.88), (0.80, 0.9), (0.82, 0.99), (0.83, 1.0), (0.89, 1.0), (0.9, 0.99), (0.905, 0.99),
                      (0.915, 1.0), (0.96, 1.0), (0.97, 0.98), (0.975, 0.62), (1.0, 0.58), (1.03, 0.4)], "Iron", 72, edges=(1, 7, 8, 12, 13))
for k in range(16):
    bolt(polar(0.945, 22.5 * k, z=0.07), UP, 0.024)
    bolt(polar(0.945, 22.5 * k + 11, z=0.968), UP, 0.024)
    if k % 2 == 0:
        solid(rot(22.5 * k + 11) @ Matrix.Translation((0.92, 0, 0.44)), (0.11, 0.035, 0.72), "Iron", 0.008, col=False)
column((0, 0, 1.0), (0, 0, 1.35), 0.14, 0.14, None, 10)
lathe((0, 0, 1.0), UP, [(0, 0.22), (0.05, 0.22), (0.06, 0.13), (0.27, 0.12), (0.28, 0.15), (0.41, 0.15), (0.43, 0.13), (0.43, 0.06), (0.5, 0.05), (0.52, 0.03)], "Brass", 32, edges=(0, 4, 5))
sweep([polar(0.85, 360 * i / 72, z=1.35) for i in range(72)], 0.048, "Brass", 16, closed=True)
for k in range(6):
    a, b = polar(0.12, 60 * k, z=1.35), polar(0.83, 60 * k, z=1.35)
    sweep([a, a.lerp(b, 0.3) - UP * 0.03, a.lerp(b, 0.7) - UP * 0.03, b], [0.045, 0.03, 0.028, 0.036], "Brass", 14)
pendant((-2.6, 0.0, 3.6), 4.5)
for at in ((-6.0, -3.0, -1.1), (3.0, -6.0, -1.1), (6.0, 3.0, -1.1), (-3.0, 6.0, -1.1)):
    bulkhead((at[0], at[1], -0.5), (0, 0, -1))
pendant((2.6, 0.0, 3.6), 4.5)
for a in range(4):  # Steel beams under the roof.
    p = polar(4.7, 45 * a + 22.5, z=4.4)
    girder(p, (-p.x, -p.y, 4.4), 0.18, "Iron", col=False)

# ---------------------------------------------------------------- Between gallery, deck and valve platform (in place, west)
module("Links")


def tread(low, high, width, slot, thickness):
    """A ramp of concrete with a grooved face, or of steel plates between channels. The collision is a plain slab."""
    low, high = Vector(low), Vector(high)
    x = (high - low).normalized()
    normal = x.cross(UP.cross(x).normalized())
    matrix = beam(low - normal * thickness / 2, high - normal * thickness / 2, width, thickness, slot, show=False)
    length = (high - low).length
    count = max(1, round(length / 2.4))
    if slot == "Iron":
        for i in range(count):
            middle = -length / 2 + length * (i + 0.5) / count
            solid(matrix @ Matrix.Translation((middle, 0, thickness / 2 - 0.02)), (length / count - 0.006, width - 0.05, 0.04), slot, 0.005, col=False)
            for k in range(int(length / count / 0.4)):
                solid(matrix @ Matrix.Translation((middle + (k - (int(length / count / 0.4) - 1) / 2) * 0.4, 0, thickness / 2)), (0.04, width - 0.4, 0.014), "SteelDark", 0.004, col=False)
        for s in (-1, 1):
            channel = [(0, 0), (0, thickness), (-s * 0.08, thickness), (-s * 0.08, thickness - 0.015), (-s * 0.015, thickness - 0.02), (-s * 0.015, 0.02), (-s * 0.08, 0.015), (-s * 0.08, 0)]
            extrude([(p + s * width / 2, q - thickness / 2) for p, q in channel], matrix, length, slot)
        for i in range(1, round(length / 1.2)):
            solid(matrix @ Matrix.Translation((-length / 2 + 1.2 * i, 0, -0.03)), (0.06, width - 0.1, thickness - 0.08), slot, 0.005, col=False)
    else:
        for i in range(count):
            solid(matrix @ Matrix.Translation((-length / 2 + length * (i + 0.5) / count, 0, 0)), (length / count, width, thickness), slot, 0.02, col=False)
        grooves(matrix @ Matrix.Translation((0, 0, thickness / 2)), length - 0.5, width - 0.5, 0.32, slot)
        for end in (-1, 1):
            solid(matrix @ Matrix.Translation((end * (length / 2 - 0.1), 0, thickness / 2 - 0.013)), (0.18, width - 0.06, 0.04), "SteelDark", 0.006, col=False)
    return matrix


box(-7.0, -3.9, 8.0, 13.5, -0.5, -0.01, "Concrete", 0.03)
box(3.7, 8.0, 8.0, 13.5, LOW_Z - 0.5, LOW_Z - 0.01, "Concrete", 0.03)
tread((5.0, 12.2, LOW_Z), (-4.0, 12.2, 0.0), 2.6, "ConcreteDark", 0.35)
railing((4.4, 13.45, LOW_Z + 0.27), (-3.9, 13.45, 0.0), "Iron")
for x0, x1, top in ((-6.6, -4.4, -0.5), (5.5, 7.6, LOW_Z - 0.5)):
    box(x0, x1, 11.5, 13.2, DEEP_Z, top, "Concrete", show=False)
    box(x0, x1, 11.5, 13.2, SUNK_Z, top - 0.3, "BoardDark", 0.05, col=False)
    box(x0 - 0.1, x1 + 0.1, 11.4, 13.3, top - 0.32, top, "Concrete", 0.04, col=False)
tread((-5.9, 12.9, 0.0), (-10.4, 18.6, PLATFORM_Z), 2.4, "Iron", 0.2)

module("Platform")
box(-20, -9, 18, 26, PLATFORM_Z - 0.5, PLATFORM_Z, "Concrete", show=False)
for i in range(3):
    for j in range(2):
        box(-20 + 11 / 3 * i, -20 + 11 / 3 * (i + 1), 18 + 4 * j, 22 + 4 * j, PLATFORM_Z - 0.5, PLATFORM_Z, "Concrete", 0.02, col=False)
box(-20.15, -8.85, 17.85, 26.15, PLATFORM_Z - 0.75, PLATFORM_Z - 0.45, "Board", 0.04)
for y in (19.6, 24.4):  # Beams under it, over the columns.
    box(-19.9, -9.1, y - 0.35, y + 0.35, PLATFORM_Z - 1.1, PLATFORM_Z - 0.74, "Board", 0.03, col=False)
for x in (-18.4, -10.6):
    box(x - 0.3, x + 0.3, 18.2, 25.8, PLATFORM_Z - 1.0, PLATFORM_Z - 0.74, "Board", 0.03, col=False)
    for y in (19.6, 24.4):
        column((x, y, DEEP_Z), (x, y, PLATFORM_Z - 0.6), 0.7, 0.6, None, 14)
        column((x, y, SUNK_Z), (x, y, PLATFORM_Z - 1.2), 0.665, 0.602, "Board", col=False)
        lathe((x, y, PLATFORM_Z - 1.45), UP, [(0, 0.6), (0.2, 0.74), (0.25, 0.76), (0.36, 0.76)], "Concrete", 40, edges=(1,))
        curved((x, y), 0.55, 0.69, 0, 360, -4.1, -3.9, "Concrete", 0.02, 6)
    for p, q in (((x, 20.1, -3.4), (x, 23.9, 0.8)), ((x, 23.9, -3.4), (x, 20.1, 0.8))):  # Crossed braces between them.
        off = Vector((0.07 if p[1] < 22 else -0.07, 0, 0))
        girder(Vector(p) + off, Vector(q) + off, 0.14, "Iron", col=False)
for x0, x1, y0, y1 in ((-18.2, -15.4, 17.95, 18.35), (-20, -9, 25.6, 26.0), (-9.4, -9.0, 20.6, 25.6)):
    box(x0, x1, y0, y1, PLATFORM_Z, PLATFORM_Z + 1.05, "Concrete", show=False)
    coping(x0, x1, y0, y1, PLATFORM_Z, PLATFORM_Z + 0.96, "Board", 2.4)
    coping(x0 - 0.03, x1 + 0.03, y0 - 0.03, y1 + 0.03, PLATFORM_Z + 0.95, PLATFORM_Z + 1.06, "Concrete", 1.4)
railing((-20, 18.1, PLATFORM_Z), (-20, 20.5, PLATFORM_Z), "Iron")
railing((-20, 23.5, PLATFORM_Z), (-20, 25.6, PLATFORM_Z), "Iron")
# The valve, its pipe and the vessel at its end.
Z = PLATFORM_Z
box(-18.6, -16.8, 23.2, 25.2, Z, Z + 1.5, "Iron", show=False)
box(-18.6, -16.8, 23.2, 25.2, Z, Z + 0.12, "ConcreteDark", 0.02, col=False)
extrude(rounded(23.26, 25.14, Z + 0.1, Z + 1.42, 0.16), Matrix.Translation((-17.7, 0, 0)), 1.68, "Iron", 0.03, edges=(0, 2))
for x in (-18.5, -17.7, -16.9):
    extrude(rounded(23.22, 25.18, Z + 0.1, Z + 1.46, 0.18), Matrix.Translation((x, 0, 0)), 0.09, "Iron", 0.01, edges=(0, 2))
lathe((-17.7, 24.2, Z + 1.41), UP, [(0, 0.34), (0.05, 0.34), (0.06, 0.12), (0.09, 0.1)], "SteelDark", 40)
for k in range(8):
    bolt(polar(0.28, 45 * k, (-17.7, 24.2), Z + 1.46), UP, 0.02)
box(-18.35, -17.95, 23.2, 23.25, Z + 0.55, Z + 1.05, "PaintWhite", 0.008, col=False)
lathe((-17.3, 23.25, Z + 0.85), (0, -1, 0), [(0, 0.13), (0.04, 0.13), (0.045, 0.115)], "Brass", 32)
lathe((-17.3, 23.21, Z + 0.85), (0, -1, 0), [(0, 0.112), (0.007, 0.112)], "PaintWhite", 32)
bar([(-17.3, 23.2, Z + 0.85), (-17.24, 23.2, Z + 0.93)], 0.006, "Black")
column((-16.8, 24.4, Z + 0.75), (-11.8, 24.4, Z + 0.75), 0.5, 0.5, None, 16)
pipe_run([(-16.85, 24.4, Z + 0.75), (-11.7, 24.4, Z + 0.75)], 0.44, "Iron")
for x in (-16.7, -14.3, -12.55):
    lathe((x - 0.07, 24.4, Z + 0.75), (1, 0, 0), [(0, 0.5), (0.01, 0.52), (0.055, 0.52), (0.06, 0.5), (0.08, 0.5), (0.085, 0.52), (0.13, 0.52), (0.14, 0.5)], "Iron", 48, edges=(0, 2, 4, 6))
    for k in range(12):
        for s in (-1, 1):
            bolt((x + 0.07 * s, 24.4 + 0.48 * math.cos(math.radians(30 * k)), Z + 0.75 + 0.48 * math.sin(math.radians(30 * k))), (s, 0, 0), 0.018)
for x in (-15.5, -13.4):  # Saddles.
    box(x - 0.14, x + 0.14, 24.0, 24.8, Z, Z + 0.36, "Concrete", 0.02, col=False)
column((-11.8, 24.4, Z), (-11.8, 24.4, Z + 1.6), 0.62, 0.62, None, 16)
lathe((-11.8, 24.4, Z), UP, [(0, 0.66), (0.05, 0.66), (0.06, 0.6), (0.2, 0.58), (1.2, 0.58), (1.22, 0.64), (1.27, 0.64), (1.28, 0.62), (1.29, 0.64), (1.34, 0.64), (1.36, 0.58), (1.45, 0.52), (1.54, 0.36), (1.58, 0.14),
                             (1.62, 0.12), (1.7, 0.12), (1.71, 0.1)], "Brass", 56, edges=(0, 4, 5, 8, 9))
for k in range(16):
    bolt(polar(0.61, 22.5 * k, (-11.8, 24.4), Z + 1.34), UP, 0.017)
A, B = Vector((-36.4, 22, 0.0)), Vector((-19.9, 22, PLATFORM_Z))
tread(A, B, 2.6, "Iron", 0.2)
for s in (1, -1):
    off = Vector((0, s * 1.3, 0))
    railing(A + off, B + off, "Iron")
    girder(A + off - UP * 0.3, B + off - UP * 0.3, 0.5, "PaintWhite", col=False, stiff=1.65)
    beam(A + off - UP * 0.3, B + off - UP * 0.3, 0.18, 0.5, "PaintWhite", show=False)
for i in range(1, 9):
    p = A.lerp(B, i / 9) - UP * 0.4
    girder(p - Vector((0, 1.2, 0)), p + Vector((0, 1.2, 0)), 0.2, "PaintWhite", col=False)
middle = (A + B) / 2
box(middle.x - 0.4, middle.x + 0.4, 20.9, 23.1, DEEP_Z, middle.z - 0.45, "Concrete", show=False)
box(middle.x - 0.4, middle.x + 0.4, 20.9, 23.1, SUNK_Z, middle.z - 1.0, "Board", 0.05, col=False)
box(middle.x - 0.55, middle.x + 0.55, 20.45, 23.55, middle.z - 1.05, middle.z - 0.63, "Concrete", 0.05, col=False)
for s in (1, -1):
    box(middle.x - 0.25, middle.x + 0.25, 22 + s * 1.3 - 0.2, 22 + s * 1.3 + 0.2, middle.z - 0.64, middle.z - 0.55, "Black", 0.01, col=False)
for y, s in ((20.7, -1), (23.3, 1)):  # Screens half-way, framed and bolted to the girders.
    box(middle.x - 1.6, middle.x + 1.6, y - 0.04, y + 0.04, middle.z - 0.4, middle.z + 1.45, "Slate", show=False)
    for i in range(2):
        box(middle.x - 1.55 + 1.55 * i, middle.x + 1.55 * i, y - 0.012, y + 0.012, middle.z - 0.35, middle.z + 1.4, "SteelDark", 0.004, col=False)
    for x in (-1.57, 0, 1.57):
        box(middle.x + x - 0.03, middle.x + x + 0.03, y - 0.04, y + 0.04, middle.z - 0.5, middle.z + 1.45, "Iron", 0.008, col=False)
    for z in (-0.37, 0.5, 1.42):
        box(middle.x - 1.6, middle.x + 1.6, y - 0.036, y + 0.036, middle.z + z - 0.03, middle.z + z + 0.03, "Iron", 0.008, col=False)
    for x in (-1.3, -0.3, 0.3, 1.3):
        for z in (-0.25, 0.4, 0.6, 1.3):
            bolt((middle.x + x, y - s * 0.012, middle.z + z), (0, -s, 0), 0.012)

# ---------------------------------------------------------------- Gatehouse (in place, west)
module("Gatehouse")
X0, X1, Y0, Y1, TALL = -54.5, -45.5, -10.0, 2.0, 4.0
T = 0.45
box(X0 - 0.2, X1 + 0.2, Y0 - 0.2, Y1 + 0.2, -0.5, 0.06, "ConcreteDark", show=False)
for i in range(3):
    for j in range(4):
        box(X0 - 0.2 + 9.4 / 3 * i, X0 - 0.2 + 9.4 / 3 * (i + 1), Y0 - 0.2 + 3.1 * j, Y0 - 0.2 + 3.1 * (j + 1), -0.5, 0.06, "ConcreteDark", 0.02, col=False)
brick(X0, X0 + T, Y0, Y1, 0, TALL)
for y0, y1 in ((Y0, -8.2), (-6.0, -2.0), (0.2, Y1)):
    brick(X1 - T, X1, y0, y1, 0, TALL)
for y0, y1 in ((-8.2, -6.0), (-2.0, 0.2)):
    brick(X1 - T, X1, y0, y1, 2.7, TALL)
    box(X1 - T - 0.05, X1 + 0.12, y0 - 0.2, y1 + 0.2, 2.7, 2.95, "Concrete", 0.02)
    surround(X1 - T / 2, T / 2, y0, y1, 0, 2.7, False)
    bulkhead((X1, (y0 + y1) / 2 + 1.55, 2.2), (1, 0, 0))
for y in (Y0, Y1 - T):
    brick(X0, -52.0, y, y + T, 0, TALL)
    brick(-49.8, X1, y, y + T, 0, 1.1)
    brick(-49.8, X1, y, y + T, 2.3, TALL)
    brick(-49.8, -48.8, y, y + T, 1.1, 2.3)
    brick(-46.6, X1, y, y + T, 1.1, 2.3)
    brick(-52.0, -49.8, y, y + T, 2.6, TALL)
    surround(y + T / 2, T / 2, -52.0, -49.8, 0, 2.6, True)
    surround(y + T / 2, T / 2, -48.8, -46.6, 1.1, 2.3, True)
    s = -1 if y == Y0 else 1
    face = Y0 if y == Y0 else Y1
    for x0, x1 in ((-49.72, -48.84), (-46.56, -45.68)):  # Shutters folded back.
        box(x0, x1, *sorted((face, face + s * 0.045)), 1.12, 2.28, "Iron", 0.006, col=False)
        for z in (1.2, 1.7, 2.2):
            box(x0, x1, *sorted((face + s * 0.03, face + s * 0.065)), z - 0.03, z + 0.03, "Iron", 0.005, col=False)
# Plinth, cornice and a course of bricks on end under it.
for z0, z1, out, slot in ((0.06, 0.3, 0.05, "ConcreteDark"), (3.72, 3.84, 0.05, "Concrete"), (3.84, 4.0, 0.12, "Concrete")):
    for x0, x1, y0, y1, gaps in ((X1 - 0.05, X1 + out, Y0 - out, Y1 + out, ((-8.2, -6.0), (-2.0, 0.2))), (X0 - out, X0 + 0.05, Y0 - out, Y1 + out, ()),
                                 (X0, X1, Y0 - out, Y0 + 0.05, ((-52.0, -49.8),)), (X0, X1, Y1 - 0.05, Y1 + out, ((-52.0, -49.8),))):
        flat = x1 - x0 > y1 - y0
        a, b = (x0, x1) if flat else (y0, y1)
        for p, q in (gaps if z0 < 1 else ()):
            coping(*((a, p - 0.01, y0, y1) if flat else (x0, x1, a, p - 0.01)), z0, z1, slot, 3)
            a = q + 0.01
        coping(*((a, b, y0, y1) if flat else (x0, x1, a, b)), z0, z1, slot, 3)
TOP = TALL + 0.3
box(X0 - 0.3, X1 + 0.5, Y0 - 0.3, Y1 + 0.3, TALL, TOP, "Slate", show=False)
for i in range(3):  # The roof's sheets.
    for j in range(4):
        box(X0 - 0.3 + 9.8 / 3 * i, X0 - 0.3 + 9.8 / 3 * (i + 1), Y0 - 0.3 + 3.15 * j, Y0 - 0.3 + 3.15 * (j + 1), TALL + 0.1, TOP, "Slate", 0.012, col=False)
box(X0 - 0.28, X1 + 0.48, Y0 - 0.28, Y1 + 0.28, TALL, TALL + 0.14, "Concrete", 0.02, col=False)
for y in (Y0 - 0.37, Y1 + 0.37):  # Gutters and the pipes down from them.
    s = -1 if y < 0 else 1
    bar([(X0 - 0.3, y, TALL + 0.12), (X1 + 0.5, y, TALL + 0.12)], 0.07, "SteelDark")
    wall_y = (Y0 if s < 0 else Y1) + s * 0.07
    x = X1 - 0.09
    pipe_run([(x, y, TALL + 0.08), (x, y, TALL - 0.12)] + bend((x, y, TALL - 0.12), (x, wall_y + s * 0.03, TALL - 0.42), (x, wall_y + s * 0.03, TALL - 0.9), 0.08)[1:] + [(x, wall_y + s * 0.03, 0.12)], 0.045, "SteelDark", (),
             [((x, wall_y + s * 0.03, z), UP) for z in (0.7, 1.9, 3.1)])
for y0, y1 in ((Y0 - 0.3, -6.4), (-4.6, -1.4), (0.2, Y1 + 0.3)):
    brick(X1 + 0.1, X1 + 0.5, y0, y1, TOP, TOP + 1.05)
    coping(X1 + 0.06, X1 + 0.54, y0 - 0.03, y1 + 0.03, TOP + 0.98, TOP + 1.07, "Concrete", 1.5)
for y0, y1 in ((Y0 - 0.3, Y0 + 0.1), (Y1 - 0.1, Y1 + 0.3)):
    brick(-50.5, X1 + 0.1, y0, y1, TOP, TOP + 1.05)
    coping(-50.53, X1 + 0.06, y0 - 0.04, y1 + 0.04, TOP + 0.98, TOP + 1.07, "Concrete", 1.5)
box(-52.4, -50.6, -5.6, -3.4, TOP, TOP + 1.2, "Iron", show=False)  # A fan's housing: louvres in a frame, and a lid.
box(-52.4, -50.6, -5.6, -3.4, TOP, TOP + 0.14, "ConcreteDark", 0.02, col=False)
box(-52.3, -50.7, -5.5, -3.5, TOP + 0.1, TOP + 1.06, "SteelDark", 0.01, col=False)
box(-52.42, -50.58, -5.62, -3.38, TOP + 1.05, TOP + 1.2, "Iron", 0.03, col=False)
for x in (-52.36, -50.64):
    for y in (-5.56, -4.5, -3.44):
        box(x - 0.04, x + 0.04, y - 0.04, y + 0.04, TOP + 0.13, TOP + 1.06, "Iron", 0.008, col=False)
for y in (-5.56, -3.44):
    box(-51.54, -51.46, y - 0.04, y + 0.04, TOP + 0.13, TOP + 1.06, "Iron", 0.008, col=False)
for k in range(6):
    z = TOP + 0.24 + 0.145 * k
    for x, s in ((-52.36, -1), (-50.64, 1)):
        beam((x, -5.52, z), (x, -3.48, z), 0.09, 0.022, "Iron", 0.004, col=False)
    for y in (-5.56, -3.44):
        beam((-52.32, y, z), (-50.68, y, z), 0.09, 0.022, "Iron", 0.004, col=False)
# The ramp up the back, and the landing.
block([(-57.4, 2.0, -0.5), (-54.8, 2.0, -0.5), (-54.8, 13.0, -0.5), (-57.4, 13.0, -0.5)], [(-57.4, 2.0, TOP), (-54.8, 2.0, TOP), (-54.8, 13.0, 0.0), (-57.4, 13.0, 0.0)], "Concrete", show=False)
box(-57.4, -54.8, -1.0, 2.0, -0.5, TOP, "Concrete", show=False)
rise = lambda y: TOP * (13.0 - y) / 11.0
for i in range(4):
    a, b = 2.0 + 2.75 * i, 2.0 + 2.75 * (i + 1)
    block([(-57.4, a, -0.5), (-54.8, a, -0.5), (-54.8, b, -0.5), (-57.4, b, -0.5)],
          [(-57.4, a, rise(a)), (-54.8, a, rise(a)), (-54.8, b, rise(b)), (-57.4, b, rise(b))], "Board", 0.015, col=False)
box(-57.4, -54.8, -1.0, 2.0, -0.5, TOP - 0.2, "Board", 0.02, col=False)
box(-57.4, -54.8, -1.0, 2.0, TOP - 0.2, TOP, "Concrete", 0.02, col=False)
slope = along((-56.1, 2.0, TOP), (-56.1, 13.0, 0.0))
grooves(slope, math.hypot(11.0, TOP) - 0.4, 2.0, 0.32, "Concrete")
railing((-57.3, 13.0, 0.0), (-57.3, 2.0, TOP), "Iron")
railing((-57.3, 2.0, TOP), (-57.3, -1.0, TOP), "Iron")
railing((-57.3, -1.0, TOP), (-54.8, -1.0, TOP), "Iron")
# The gate engine inside: a motor and its gears on a bed, and the drive up from them.
box(-51.6, -48.4, -5.0, -3.0, 0.06, 1.0, "Iron", show=False)
box(-51.6, -48.4, -5.0, -3.0, 0.06, 0.2, "ConcreteDark", 0.02, col=False)
extrude(rounded(-4.92, -3.08, 0.18, 0.97, 0.14), Matrix.Translation((-50.0, 0, 0)), 1.3, "Iron", 0.025, edges=(0, 2))
for x in (-50.62, -49.38):
    extrude(rounded(-4.97, -3.03, 0.18, 1.0, 0.16), Matrix.Translation((x, 0, 0)), 0.07, "Iron", 0.01, edges=(0, 2))
for s in (-1, 1):  # The motors, one each side: ribbed drums with a cap.
    x = -50.0 + s * 0.66
    lathe((x, -4.0, 0.57), (s, 0, 0), [(0, 0.3), (0.08, 0.3), (0.09, 0.38), (0.78, 0.38), (0.79, 0.4), (0.86, 0.4), (0.9, 0.34), (0.92, 0.2)], "PaintWhite", 48, edges=(4, 5))
    for k in range(20):
        t = math.radians(18 * k)
        o = Vector((x + s * 0.44, -4.0 + 0.395 * math.cos(t), 0.57 + 0.395 * math.sin(t)))
        solid(Matrix.Translation(o) @ Matrix.Rotation(t, 4, "X"), (0.6, 0.05, 0.02), "PaintWhite", 0.004, col=False)
    for y in (-4.72, -3.28):
        box(x + 0.1 if s > 0 else x - 0.85, x + 0.85 if s > 0 else x - 0.1, y - 0.14, y + 0.14, 0.18, 0.5, "Iron", 0.02, col=False)
        for q in (0.2, 0.75):
            bolt((x + s * q, y, 0.5), UP, 0.024)
column((-50.0, -4.6, 1.0), (-50.0, -4.6, 2.0), 0.5, 0.35, None, 14)
lathe((-50.0, -4.6, 0.96), UP, [(0, 0.52), (0.06, 0.52), (0.07, 0.47), (0.14, 0.45), (0.5, 0.41), (0.52, 0.45), (0.58, 0.45), (0.6, 0.4), (0.85, 0.36), (0.95, 0.3), (1.02, 0.18), (1.04, 0.09)], "Brass", 48, edges=(0, 4, 5))
for k in range(12):
    bolt(polar(0.49, 30 * k, (-50.0, -4.6), 1.02), UP, 0.016)
pipe_run([(-50.0, -4.6, 1.98), (-50.0, -4.6, 4.0)], 0.07, "SteelBare")
lathe((-50.0, -4.6, 4.0), (0, 0, -1), [(0, 0.2), (0.03, 0.2), (0.05, 0.1)], "SteelDark", 32)
# The switchboard.
box(-54.0, -53.2, -9.0, -5.0, 0.06, 1.9, "PaintWhite", show=False)
box(-54.0, -53.2, -9.0, -5.0, 0.06, 0.16, "SteelDark", 0.01, col=False)
for i in range(4):
    y = -9.0 + i
    box(-54.0, -53.22, y + 0.004, y + 0.996, 0.16, 1.9, "PaintWhite", 0.015, col=False)
    box(-53.23, -53.2, y + 0.05, y + 0.95, 0.22, 1.84, "PaintWhite", 0.008, col=False)
    bar([(-53.17, y + 0.86, 0.95), (-53.17, y + 0.86, 1.12)], 0.012, "SteelBare")
    for k in range(2):
        lathe((-53.205, y + 0.3 + 0.3 * k, 1.58), (1, 0, 0), [(0, 0.09), (0.02, 0.09), (0.025, 0.08)], "SteelDark", 24)
        lathe((-53.182, y + 0.3 + 0.3 * k, 1.58), (1, 0, 0), [(0, 0.078), (0.004, 0.078)], "Marking", 24)
    for k in range(3):
        lathe((-53.205, y + 0.25 + 0.18 * k, 1.3), (1, 0, 0), [(0, 0.03), (0.02, 0.03), (0.03, 0.02)], ("PaintPlum", "LampWarm", "Brass")[(i + k) % 3], 16)
    for k in range(5):
        box(-53.205, -53.192, y + 0.25, y + 0.75, 0.34 + 0.06 * k, 0.36 + 0.06 * k, "Black", 0, col=False)
for x in (-52.9, -51.4, -48.6, -47.1):  # Beams under the ceiling.
    girder((x, Y0 + T - 0.05, 3.88), (x, Y1 - T + 0.05, 3.88), 0.24, "Iron", col=False)
for y in (-7.5, -0.5):
    pendant((-50.0, y, 3.3), 4.0)

for name, slot, word in (("MarkPlum", "PaintPlum", "WEST"), ("MarkLime", "PaintLime", "EAST")):  # Which side you're on. In place, west.
    module(name)
    for i in range(3):
        box(X1 - 0.02, X1 + 0.06, Y0 + 4 * i + 0.004, Y0 + 4 * i + 3.996, 3.1, 3.7, slot, 0.008, col=False)
        for y in (0.12, 3.88):
            for z in (3.18, 3.62):
                bolt((X1 + 0.06, Y0 + 4 * i + y, z), (1, 0, 0), 0.012)
    text(word, 0.52, facing((X1 + 0.061, -4.0, 3.4), 180), "PaintWhite" if name == "MarkPlum" else "Black", 0.004)
    box(X1 + 0.48, X1 + 0.56, -4.6, -1.4, TOP + 0.2, TOP + 0.85, slot, 0.008, col=False)
    box(-9.02, -8.94, 20.7, 25.5, PLATFORM_Z + 0.3, PLATFORM_Z + 0.8, slot, 0.008, col=False)
    box(-36.02, -35.94, -8.8, -4.7, 0.3, 0.8, slot, 0.008, col=False)
    box(-36.02, -35.94, 13.2, 19.3, 0.3, 0.8, slot, 0.008, col=False)

# ---------------------------------------------------------------- Things standing about
module("Grate")  # A vent. Origin in its middle, on the walkway.
arc_solid((0, 0), 1.05, 1.35, 0, 360, -0.05, 0.05, 15)
arc_solid((0, 0), 0, 1.06, 0, 360, -0.05, 0.015, 30)
lathe((0, 0, -0.05), UP, [(0, 1.35), (0.08, 1.35), (0.1, 1.33), (0.1, 1.08), (0.085, 1.05), (0.0, 1.05)], "Brass", 72, caps=(False, False), edges=(1, 3))
lathe((0, 0, -0.05), UP, [(0, 1.07), (0.055, 1.07)], "Black", 72)
for k in range(12):
    bolt(polar(1.21, 30 * k + 15, z=0.05), UP, 0.03, "Brass")
for i in range(-4, 5):
    w = math.sqrt(1.07 ** 2 - (i * 0.22) ** 2)
    box(-w, w, i * 0.22 - 0.035, i * 0.22 + 0.035, 0.0, 0.045, "Iron", 0.01, col=False)
for x in (-0.45, 0.45):
    box(x - 0.03, x + 0.03, -0.96, 0.96, 0.0, 0.035, "Iron", 0.008, col=False)

module("Jet")
emit([polar(r, 360 * k / 48, z=z) for r, z in ((0.75, 0.05), (0.85, 1.0), (1.05, 2.4), (1.3, 4.0)) for k in range(48)],
     [(i * 48 + k, i * 48 + (k + 1) % 48, (i + 1) * 48 + (k + 1) % 48, (i + 1) * 48 + k) for i in range(3) for k in range(48)], "Jet", vary=False)

module("Hoist")  # The gear that lifts a sluice gate. Origin on the ground.
box(-0.7, 0.7, -0.9, 0.9, -0.3, 1.2, "Board", 0.04)
box(-0.62, 0.62, -0.82, 0.82, 1.19, 1.222, "SteelDark", 0.006, col=False)
for y in (-0.6, 0.6):
    box(-0.12, 0.12, y - 0.12, y + 0.12, 1.2, 2.5, "Iron", show=False)
    girder((0, y, 1.21), (0, y, 2.52), 0.23, "Iron", col=False)
    box(-0.2, 0.2, y - 0.18, y + 0.18, 1.21, 1.24, "Iron", 0.006, col=False)
    for a in (-0.16, 0.16):
        for b in (-0.14, 0.14):
            bolt((a, y + b, 1.24), UP, 0.018)
box(-0.35, 0.35, -0.95, 0.95, 2.5, 2.8, "Iron", show=False)
extrude(rounded(-0.95, 0.95, 2.5, 2.8, 0.07), Matrix(), 0.7, "Iron", 0.02, edges=(0, 2))
for x in (-0.36, 0.36):  # Cover plates.
    s = 1 if x > 0 else -1
    box(x - 0.012, x + 0.012, -0.5, 0.5, 2.55, 2.75, "Iron", 0.006, col=False)
    for y in (-0.44, 0, 0.44):
        for z in (2.58, 2.72):
            bolt((x + s * 0.012, y, z), (s, 0, 0), 0.01)
column((0, 0, 0.9), (0, 0, 3.7), 0.09, 0.09, None, 10)
thread = [(0, 0.075)]
for k in range(56):
    thread += [(0.03 + 0.05 * k, 0.075), (0.042 + 0.05 * k, 0.09), (0.055 + 0.05 * k, 0.09), (0.067 + 0.05 * k, 0.075)]
lathe((0, 0, 0.9), UP, thread + [(2.8, 0.07)], "Brass", 20)
lathe((0, 0, 2.79), UP, [(0, 0.2), (0.05, 0.2), (0.06, 0.15), (0.16, 0.13), (0.17, 0.1)], "SteelDark", 32)
column((-0.45, 0, 1.75), (0.45, 0, 1.75), 0.42, 0.42, None, 18)  # The gear case across it, its cover plates and the crank.
lathe((-0.45, 0, 1.75), (1, 0, 0), [(0, 0.3), (0.02, 0.36), (0.1, 0.38), (0.36, 0.38), (0.37, 0.42), (0.44, 0.42), (0.445, 0.4), (0.455, 0.4), (0.46, 0.42), (0.53, 0.42), (0.54, 0.38), (0.8, 0.38), (0.88, 0.36), (0.9, 0.3)],
      "PaintWhite", 48, edges=(4, 5, 8, 9))
for k in range(12):
    for s in (-1, 1):
        bolt((s * 0.08, 0.4 * math.cos(math.radians(30 * k)), 1.75 + 0.4 * math.sin(math.radians(30 * k))), (s, 0, 0), 0.012)
for s in (-1, 1):
    lathe((s * 0.44, 0, 1.75), (s, 0, 0), [(0, 0.12), (0.03, 0.12), (0.04, 0.05), (0.1, 0.045)], "SteelBare", 24)
    box(-0.14, 0.14, *sorted((s * 0.36, s * 0.52)), 1.69, 1.81, "Iron", 0.01, col=False)
for k in range(3):
    t = math.radians(120 * k + 20)
    bar([(0.52, 0, 1.75), (0.52, 0.29 * math.cos(t), 1.75 + 0.29 * math.sin(t))], 0.016, "Brass")
sweep(arc((0.52, 0, 1.75), (0, 1, 0), (0, 0, 1), 0.3, 0, 350, 35), 0.02, "Brass", 12, closed=True)

module("Pipes")  # A stack of spare pipe.
for i, (y, z) in enumerate(((-0.62, 0.3), (0.0, 0.3), (0.62, 0.3), (-0.31, 0.84), (0.31, 0.84))):
    column((-1.7, y, z), (1.7, y, z), 0.31, 0.31, None, 14)
    tube((-1.7, y, z), (1.7, y, z), 0.275, "Iron", inner=0.235, col=False)
    s = 1 if i % 2 else -1
    tube((s * 1.7, y, z), (s * 1.42, y, z), 0.312, "Iron", inner=0.236, col=False, bevel=0.012)  # Its socket.
    tube((-s * 1.7, y, z), (-s * 1.63, y, z), 0.29, "Iron", inner=0.236, col=False)
    lathe((-0.03, y, z), (1, 0, 0), [(0, 0.235), (0.02, 0.235)], "Black", 32)  # Too dark inside to see through: they stop shots.
for x in (-1.2, 1.2):
    box(x - 0.08, x + 0.08, -1.0, 1.0, -0.2, 0.06, "Brass", show=False)
    box(x - 0.08, x + 0.08, -1.0, 1.0, -0.05, 0.045, "Timber", 0.008, col=False)
    box(x - 0.05, x + 0.05, -0.72, 0.72, 0.55, 0.59, "Timber", 0.006, col=False)
    for y, s in ((-0.95, 1), (0.95, -1)):  # Chocks.
        verts = [(x - 0.07, y, 0.04), (x - 0.07, y + s * 0.13, 0.04), (x - 0.07, y, 0.19), (x + 0.07, y, 0.04), (x + 0.07, y + s * 0.13, 0.04), (x + 0.07, y, 0.19)]
        faces = [(0, 2, 1), (3, 4, 5), (0, 3, 5, 2), (1, 2, 5, 4), (0, 1, 4, 3)]
        emit(verts, faces if s > 0 else [tuple(reversed(f)) for f in faces], "Timber")

module("Chest")  # Tools, under a lid.
box(-0.75, 0.75, -0.5, 0.5, -0.1, 1.05, "PaintWhite", show=False)
box(-0.8, 0.8, -0.55, 0.55, 1.05, 1.15, "Slate", show=False)
box(-0.75, 0.75, -0.5, 0.5, -0.1, 0.09, "SteelDark", 0.012, col=False)
box(-0.745, 0.745, -0.495, 0.495, 0.08, 1.06, "PaintWhite", 0.02, col=False)
box(-0.8, 0.8, -0.55, 0.55, 1.05, 1.15, "Iron", 0.025, col=False)
box(-0.6, 0.6, -0.4, 0.4, 1.145, 1.158, "Iron", 0.006, col=False)
for s in (-1, 1):
    for x0, x1 in ((-0.7, -0.012), (0.012, 0.7)):
        box(x0, x1, *sorted((s * 0.49, s * 0.512)), 0.14, 1.0, "PaintWhite", 0.008, col=False)
        side = -1 if x0 < 0 else 1
        for z in (0.28, 0.86):
            bar([(side * 0.7, s * 0.515, z - 0.05), (side * 0.7, s * 0.515, z + 0.05)], 0.014, "SteelDark")
        for k in range(4):
            box(side * 0.35 - 0.14, side * 0.35 + 0.14, *sorted((s * 0.51, s * 0.522)), 0.24 + 0.05 * k, 0.262 + 0.05 * k, "PaintWhite", 0.004, col=False)
    sweep([(0.06, s * 0.51, 0.56), (0.06, s * 0.55, 0.57), (0.06, s * 0.55, 0.71), (0.06, s * 0.51, 0.72)], 0.01, "SteelBare")
    box(*sorted((s * 0.73, s * 0.752)), -0.4, 0.4, 0.14, 1.0, "PaintWhite", 0.008, col=False)
    sweep([(s * 0.75, -0.14, 0.72), (s * 0.79, -0.13, 0.72), (s * 0.79, 0.13, 0.72), (s * 0.75, 0.14, 0.72)], 0.012, "SteelBare")

module("Block")  # A concrete barrier: a foot, sloped sides, slots for a fork and loops to lift it by.
bottom, top = [(-1.5, -0.55, -0.2), (1.5, -0.55, -0.2), (1.5, 0.55, -0.2), (-1.5, 0.55, -0.2)], [(-1.4, -0.35, 1.1), (1.4, -0.35, 1.1), (1.4, 0.35, 1.1), (-1.4, 0.35, 1.1)]
block(bottom, top, "Concrete", show=False)
level = lambda z: [Vector(p).lerp(Vector(q), (z + 0.2) / 1.3) for p, q in zip(bottom, top)]
block(level(-0.2), level(0.16), "ConcreteDark", 0.03, col=False)
grow = lambda ring, k: [Vector((p.x * (1 - k / 1.45), p.y * (1 - k / 0.45), p.z)) for p in ring]
block(grow(level(0.15), 0.02), grow(level(1.1), 0.02), "Concrete", 0.045, col=False)
for x in (-0.6, 0.6):
    for s in (-1, 1):
        box(x - 0.17, x + 0.17, *sorted((s * 0.4, s * 0.548)), -0.02, 0.105, "Black", 0, col=False)
    sweep([(x - 0.09, 0, 1.06)] + arc((x, 0, 1.1), (1, 0, 0), (0, 0, 1), 0.07, 180, 0, 10) + [(x + 0.09, 0, 1.06)], 0.013, "SteelDark")
for x in (-1.0, 0.0, 1.0):  # Joints from the mould.
    for s in (-1, 1):
        beam((x, s * 0.472, 0.2), (x, s * 0.346, 1.02), 0.03, 0.014, "Concrete", 0.005, col=False)

module("Lamp")
column((0, 0, -0.1), (0, 0, 3.6), 0.09, 0.06, None, 8)
lathe((0, 0, 0), UP, [(0, 0.16), (0.02, 0.16), (0.03, 0.1), (0.5, 0.095), (0.54, 0.07), (3.55, 0.05), (3.62, 0.045), (3.66, 0.02)], "Iron", 24, edges=(0, 3))
for k in range(4):
    bolt(polar(0.13, 45 + 90 * k, z=0.02), UP, 0.014)
box(0.085, 0.105, -0.05, 0.05, 0.14, 0.42, "Iron", 0.005, col=False)
sweep(bend((0, 0, 3.3), (0.15, 0, 3.78), (0.85, 0, 3.74), 0.25), 0.028, "Iron")
lathe((0.86, 0, 3.80), (0, 0, -1), [(0, 0.05), (0.05, 0.06), (0.08, 0.1), (0.15, 0.21), (0.19, 0.235), (0.2, 0.23), (0.16, 0.19), (0.12, 0.1)], "PaintWhite", 32)
lathe((0.86, 0, 3.70), (0, 0, -1), [(0, 0.05), (0.05, 0.07), (0.1, 0.055), (0.125, 0.02)], "LampWarm", 20)

module("Boulder")
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1)
ico = bpy.context.object


def boulder(p):
    k = 0.85 + 0.25 * mnoise.noise(p * 1.3 + Vector((4, 1, 8))) + 0.1 * mnoise.noise(p * 3.1)
    return Vector((p.x * 1.9 * k, p.y * 1.4 * k, p.z * 1.4 * k + 0.4))


collide([boulder(v.co) for v in ico.data.vertices], [tuple(f.vertices) for f in ico.data.polygons])
bpy.data.objects.remove(ico)
shape, faces = stone((1, 1, 1), np.random.default_rng(8), 0, 6, 0.0)  # What's drawn is chipped a little into that.
rng = np.random.default_rng(23)
middle_up = Vector((0, 0, 0.4))
rock = [boulder(p.normalized()) - middle_up for p in shape]
cuts = []
for _ in range(30):
    n = Vector(rng.normal(size=3)).normalized()
    cuts.append((n, max(q.dot(n) for q in rock) * rng.uniform(0.86, 0.96)))
verts = []
for q in rock:
    k = min([1.0] + [reach / q.dot(n) for n, reach in cuts if q.dot(n) > 0.05])
    d = q.normalized()
    verts.append(q * (k + 0.012 * mnoise.noise(d * 6) + 0.006 * mnoise.noise(d * 17)) + middle_up)
emit(verts, faces, "Rock")

# ---------------------------------------------------------------- Layout
places = []


def put(name, x, y, z=0.0, yaw=0.0):
    places.append({"module": name, "at": [round(x, 3), round(y, 3), round(z, 3)], "yaw": round(yaw, 2)})


def both(name, x, y, z=0.0, yaw=0.0):
    """One on the west side and its match, turned 180 degrees, on the east."""
    put(name, x, y, z, yaw)
    put(name, -x, -y, z, yaw + 180)


for name in (*PIECES, "Shore", "Walkway", "Road", "Links", "Platform", "Gatehouse", "Hills", "Rubble"):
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


# ---------------------------------------------------------------- Textures
def make_textures():
    """Mask: R tone, G how readily this spot wears (or mortar, in brick), B roughness. Normal: OpenGL (+Y up). Concrete, steel and
    wood are Drydock's."""
    rng = np.random.default_rng(29)

    def keep(kind, tone, wear, rough, height, strength):
        save(OUT, f"T_Spillway_{kind}_Mask", np.stack([tone, wear, rough], -1))
        save(OUT, f"T_Spillway_{kind}_Normal", normal_map(height, strength * tone.shape[0] / 1024))

    # Concrete cast against planks, 4 m across: 20 boards lying along u, their ends staggered, with the ties' holes.
    size = 2048
    v, u = np.mgrid[0:size, 0:size] / size
    row = np.floor(v * 20).astype(int)
    across = v * 20 - row
    slide = rng.random(20)[row]
    piece = np.floor((u + slide) % 1.0 * 2).astype(int)
    along_board = (u + slide) % 1.0 * 2 - piece
    lift, shade_of = rng.uniform(-1, 1, (20, 2))[row, piece], rng.uniform(-1, 1, (20, 2))[row, piece]
    joint = np.minimum(across, 1 - across) * 0.2  # Metres to a board's edge, and to its end.
    end = np.minimum(along_board, 1 - along_board) * 2.0
    fin = np.exp(-(joint / 0.004) ** 2) * step(0.35, 0.6, noise(rng, size, 1.4, 6)) + 0.6 * np.exp(-(end / 0.004) ** 2)
    spectrum = np.fft.rfft2(rng.standard_normal((size, size)))  # The planks' grain.
    fu, fv = np.fft.rfftfreq(size)[None, :] * size, np.abs(np.fft.fftfreq(size)[:, None] * size)
    streaks = np.fft.irfft2(spectrum * np.exp(-(fu / 7) ** 2) * np.where(fv > 12, np.maximum(fv, 1) ** -0.35, 0), s=(size, size))
    streaks = np.clip(streaks / streaks.std() * 0.18 + 0.5, 0, 1)
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.1, 8), noise(rng, size, 0.3, 80)
    pits = step(0.77, 0.87, noise(rng, size, 0.7, 50))
    holes = np.zeros((size, size))
    for i in range(4):
        for j in range(4):
            holes = np.maximum(holes, step(0.028, 0.02, 4 * np.hypot(u - (i + 0.5) / 4, v - (j + 0.5) / 4)))
    tone = 0.36 + 0.4 * broad + 0.12 * fine + 0.10 * shade_of + 0.12 * (streaks - 0.5) + 0.05 * fin - 0.14 * pits - 0.35 * holes
    wear = 0.15 + 0.35 * noise(rng, size, 1.2, 10) + 0.2 * fine
    keep("Board", tone, wear, 0.45 + 0.3 * fine + 0.15 * grain, 0.10 * lift + 0.18 * fin + 0.10 * streaks + 0.05 * grain - 0.14 * pits - 0.5 * holes, 2.2)

    # Brick, 1.8 m across: 8 stretchers by 24 courses. Mortar is where G is 1.
    size = 1024
    v, u = np.mgrid[0:size, 0:size] / size
    wobble_u, wobble_v = 0.004 * (noise(rng, size, 1.2, 12) - 0.5), 0.004 * (noise(rng, size, 1.2, 12) - 0.5)
    course = np.floor((v + wobble_v) * 24)
    x = ((u + wobble_u) * 8 + 0.5 * (course % 2)) % 8
    y = ((v + wobble_v) * 24) % 24
    i, j = np.floor(x).astype(int) % 8, np.floor(y).astype(int) % 24
    edge = np.minimum(np.minimum(x % 1, 1 - x % 1) * 0.225, np.minimum(y % 1, 1 - y % 1) * 0.075)  # Metres.
    edge = edge + 0.003 * (noise(rng, size, 0.9, 30) - 0.5)
    face = step(0.0045, 0.0085, edge)
    own, burnt = rng.uniform(-1, 1, (8, 24))[i, j], (rng.random((8, 24)) < 0.10)[i, j]
    tilt = (rng.uniform(-1, 1, (8, 24))[i, j] * (x % 1 - 0.5) + rng.uniform(-1, 1, (8, 24))[i, j] * (y % 1 - 0.5))
    fine, grain = noise(rng, size, 1.1, 8), noise(rng, size, 0.3, 80)
    chips = step(0.70, 0.78, noise(rng, size, 1.0, 14)) * face
    tone = 0.42 + 0.17 * own - 0.24 * burnt + 0.25 * (fine - 0.5) + 0.18 * (grain - 0.5) - 0.1 * chips
    keep("Brick", np.where(face > 0.5, tone, 0.45 + 0.3 * (fine - 0.5)), np.maximum(1 - face, 0.1 + 0.25 * fine), 0.5 + 0.2 * grain + 0.15 * own * face,
         0.42 * face + 0.05 * tilt + 0.05 * own * face - 0.10 * chips + 0.05 * grain, 2.2)

    # Rock, 3 m across: broken faces of two sizes, each with a slope of its own, and the cracks between them.
    size = 2048
    v, u = np.mgrid[0:size, 0:size].astype(np.float32) / size
    warp_u, warp_v = 0.05 * (noise(rng, size, 1.8, 2) - 0.5), 0.05 * (noise(rng, size, 1.8, 2) - 0.5)

    def cells(count, stretch):
        """Tileable cells: how far from the nearest edge, a slope of each one's own, and a tone of its own."""
        first, second = np.full((size, size), 9.0, np.float32), np.full((size, size), 9.0, np.float32)
        height, own = np.zeros((size, size), np.float32), np.zeros((size, size), np.float32)
        reach = min(size // 2, int(size * 3.2 / math.sqrt(count)))  # No cell is bigger than this.
        for cu, cv in rng.random((count, 2)):
            at = np.ix_((int(cv * size) + np.arange(-reach, reach)) % size, (int(cu * size) + np.arange(-reach, reach)) % size)
            du, dv = (u[at] + warp_u[at] - cu + 0.5) % 1 - 0.5, (v[at] + warp_v[at] - cv + 0.5) % 1 - 0.5
            d = np.hypot(du, dv * stretch).astype(np.float32)
            slope = rng.normal(0, 1, 2)
            nearer = d < first[at]
            second[at] = np.where(nearer, first[at], np.minimum(second[at], d))
            height[at] = np.where(nearer, du * slope[0] + dv * slope[1], height[at])
            own[at] = np.where(nearer, rng.random(), own[at])
            first[at] = np.where(nearer, d, first[at])
        return second - first, height, own

    gap, slope, own = cells(70, 1.9)
    gap2, slope2, own2 = cells(420, 1.6)
    crack = np.exp(-(gap / 0.0035) ** 2) * step(0.3, 0.5, noise(rng, size, 1.5, 3))
    crack2 = np.exp(-(gap2 / 0.002) ** 2) * step(0.45, 0.6, noise(rng, size, 1.5, 4))
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.15, 8), noise(rng, size, 0.45, 60)
    height = 1.5 * slope + 1.1 * slope2 + 0.10 * own + 0.05 * own2 + 0.35 * fine + 0.09 * grain - 0.22 * crack - 0.10 * crack2
    tone = 0.30 + 0.28 * broad + 0.22 * fine + 0.12 * (own - 0.5) + 0.10 * (own2 - 0.5) + 0.16 * grain - 0.35 * crack - 0.2 * crack2
    keep("Rock", tone, np.clip(0.9 * crack + 0.6 * crack2 + 0.3 * (1 - fine), 0, 1), 0.4 + 0.3 * fine + 0.25 * grain, height, 2.6)

    # Where the water foams: against whatever stands in it. 128 m x 64 m about the middle. R how near, 1.6 m to nothing.
    y, x = np.mgrid[0:512, 0:1024]
    x, y = (x + 0.5) / 8 - 64, 32 - (y + 0.5) / 8  # Down the image is Unreal's +Y.
    away = np.full(x.shape, 9.0)
    for s in (1, -1):
        p, q = s * x, s * y
        rect = lambda x0, x1, y0, y1: np.hypot(np.maximum(np.maximum(x0 - p, p - x1), 0), np.maximum(np.maximum(y0 - q, q - y1), 0))
        shapes = [rect(-70, -41, -24, 26), rect(-41, -36, -10, 26), rect(-41, -36, -24, -16), rect(-37, -35.8, -15, -11), rect(-6.6, -4.4, 11.5, 13.2), rect(5.5, 7.6, 11.5, 13.2),
                  rect(middle.x - 0.4, middle.x + 0.4, 20.9, 23.1), np.hypot(p, q) - 7.0]
        shapes += [rect(-36, -34.4, c - 0.8, c + 0.8) for c in (-20, -4, 10, 22)]
        shapes += [rect(curve(t).x - 0.9, curve(t).x + 0.9, curve(t).y - 2.9, curve(t).y + 2.9) for t in (0.2, 0.52, 0.8)]
        shapes += [np.hypot(p - a, q - b) - 0.66 for a in (-18.4, -10.6) for b in (19.6, 24.4)]
        away = np.minimum(away, np.min(shapes, axis=0))
    foam = np.clip(1 - away / 1.6, 0, 1)
    image = bpy.data.images.new("T_Spillway_Foam", 1024, 512)
    image.colorspace_settings.name = "Non-Color"
    pixels = np.ones((512, 1024, 4), dtype=np.float32)
    pixels[..., :3] = foam[::-1, :, None]  # Blender's images start at the bottom.
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = os.path.join(OUT, "T_Spillway_Foam.png")
    image.file_format = "PNG"
    image.save()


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


def cliff_meshes():
    """The gorge's side, shaded as one."""
    points = CLIFF["points"].reshape(-1, 3)
    colors = CLIFF["colors"].reshape(-1, 3)
    faces = CLIFF["faces"].reshape(-1, 3)
    whole = bpy.data.meshes.new("Whole")
    whole.from_pydata(points.tolist(), [], faces.tolist())
    whole.update()
    normals = corner_normals(whole, np.full(len(faces), 3), 32).reshape(-1, 3, 3)
    bpy.data.meshes.remove(whole)
    middles = points[faces].mean(1)
    result = {}
    for name, (a, b, low) in PIECES.items():
        # Each laps over the next, or the sky shows between them from afar.
        chosen = (middles[:, 1] >= a - 1.5) & (middles[:, 1] < b + 1.5) & (middles[:, 2] < 31 if low else middles[:, 2] > 29)
        used, index = np.unique(faces[chosen], return_inverse=True)
        mesh = bpy.data.meshes.new(f"SM_Spillway_{name}")
        mesh.from_pydata(points[used].tolist(), [], index.reshape(-1, 3).tolist())
        mesh.materials.append(materials["Rock"])
        corners = faces[chosen].ravel()
        mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", points[corners][:, 1:].astype(np.float32).ravel())
        color = np.ones((len(corners), 4), dtype=np.float32)
        color[:, :3] = colors[corners]
        mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", color.ravel())
        mesh.color_attributes.active_color_index = 0
        mesh.update()
        shade(mesh, normals[chosen].reshape(-1, 3))
        mesh.update()
        result[name] = mesh
    return result


meshes = {n: make_mesh(f"SM_Spillway_{n}", m.verts, m.faces, m.slots, materials, m) for n, m in modules.items() if m.faces}
meshes.update(cliff_meshes())
collision = {n: make_mesh(f"SM_Spillway_{n}_Collision", m.cverts, m.cfaces) for n, m in modules.items() if m.cfaces}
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

triangles = {n: len(mesh.loops) - 2 * len(mesh.polygons) for n, mesh in meshes.items()}
print("SPILLWAY:", len(places), "placed,", sum(triangles[p["module"]] for p in places), "triangles;", triangles)
