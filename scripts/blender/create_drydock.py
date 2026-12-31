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
import random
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
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel", 0),
    "Cladding": ((0.33, 0.37, 0.36), 0.1, 0.6, "Steel", 0),
    "HullRed": ((0.30, 0.045, 0.025), 0.1, 0.62, "Steel", 0),
    "HullWhite": ((0.58, 0.57, 0.52), 0.1, 0.5, "Steel", 0),
    "Plaster": ((0.50, 0.49, 0.44), 0.0, 0.8, "Concrete", 0),
    "Orange": ((0.72, 0.17, 0.02), 0.1, 0.45, "Steel", 0),
    "HazardPaint": ((0.72, 0.17, 0.02), 0.0, 0.6, "Concrete", 0),
    "Bronze": ((0.55, 0.30, 0.10), 1.0, 0.32, "Steel", 0),
    "Wood": ((0.34, 0.205, 0.105), 0.0, 0.75, "Wood", 0),
    "WoodDark": ((0.07, 0.045, 0.028), 0.0, 0.85, "Wood", 0),
    "Rubber": ((0.018, 0.018, 0.019), 0.0, 0.8, "Concrete", 0),
    "Glass": ((0.012, 0.018, 0.02), 0.0, 0.08, "Steel", 0),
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
        self.uvs, self.edges, self.tones = [], [], []  # Per face: its corners' UVs, how worn (0..1) and the piece's own tone.
        self.cverts, self.cfaces = [], []
        self.rng = random.Random(name)


def module(name):
    global current
    current = modules[name] = Module(name)


def planar(points):
    """UVs in metres, projected along the face's main axis."""
    n = Vector()
    for i, p in enumerate(points):
        n += Vector(p).cross(Vector(points[(i + 1) % len(points)]))
    axis = max(range(3), key=lambda k: abs(n[k]))
    return [(p[1] if axis == 0 else p[0], p[1] if axis == 2 else p[2]) for p in points]


def emit(verts, faces, slot, uvs=None, edges=None, vary=True):
    """Adds faces. slot is one name or one per face. Each call is a piece: with vary, it has its own tone and its own part of the texture."""
    base = len(current.verts)
    verts = [tuple(v) for v in verts]
    du, dv = (current.rng.uniform(0, 32), current.rng.uniform(0, 32)) if vary else (0, 0)
    tone = current.rng.random() if vary else 0.5
    current.verts += verts
    current.faces += [tuple(base + i for i in f) for f in faces]
    current.slots += [SLOTS.index(slot)] * len(faces) if isinstance(slot, str) else [SLOTS.index(s) for s in slot]
    uvs = uvs or [planar([verts[i] for i in f]) for f in faces]
    current.uvs += [[(u + du, v + dv) for u, v in face] for face in uvs]
    current.edges += edges or [0] * len(faces)
    current.tones += [tone] * len(faces)


def collide(verts, faces):
    base = len(current.cverts)
    current.cverts += [tuple(v) for v in verts]
    current.cfaces += [tuple(base + i for i in f) for f in faces]


HEX = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]


def box_mesh(size, bevel):
    """A box centred on the origin with chamfered edges, as (verts, faces). The six sides come first within each axis's six."""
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


def box_uvs(size, verts, faces):
    """UVs with u along the box's longest side that each face has, so that grain runs along planks and beams."""
    result = []
    for f in faces:
        n = Vector()
        for i in range(len(f)):
            n += Vector(verts[f[i]]).cross(Vector(verts[f[(i + 1) % len(f)]]))
        axis = max(range(3), key=lambda k: abs(n[k]))
        u, v = sorted((k for k in range(3) if k != axis), key=lambda k: -size[k])
        result.append([(verts[i][u], verts[i][v] + axis * 0.37) for i in f])
    return result


def solid(matrix, size, slot, bevel=0.02, col=True, show=True, vary=True):
    if show:
        verts, faces = box_mesh(size, bevel)
        moved = [matrix @ Vector(v) for v in verts]
        edges = [0 if i < 18 and i % 6 < 2 else 1 for i in range(26)] if len(faces) == 26 else None
        emit(moved, faces, slot, box_uvs(size, verts, faces) if vary else None, edges, vary)
    if col:
        verts, faces = box_mesh(size, 0)
        collide([matrix @ Vector(v) for v in verts], faces)


def box(x0, x1, y0, y1, z0, z1, slot, bevel=0.02, col=True, show=True, vary=True):
    center = Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    solid(Matrix.Translation(center), (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), slot, bevel, col, show, vary)


def tiles(x0, x1, y0, y1, z0, z1, slot, step, bevel=0.025):
    """A slab shown as separate pours with joints between them, over one collision box."""
    nx, ny = max(1, round((x1 - x0) / step)), max(1, round((y1 - y0) / step))
    for i in range(nx):
        for j in range(ny):
            box(x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx, y0 + (y1 - y0) * j / ny,
                y0 + (y1 - y0) * (j + 1) / ny, z0, z1, slot, bevel, col=False)
    box(x0, x1, y0, y1, z0, z1, slot, show=False)


def along(a, b):
    """A matrix half-way from a to b, with its x that way and its z as near up as can be."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.99 else Vector((0, 1, 0))
    y = up.cross(x).normalized()
    matrix = Matrix((x, y, x.cross(y))).transposed().to_4x4()
    matrix.translation = (a + b) / 2
    return matrix


def beam(a, b, width, depth, slot, bevel=0.012, col=True, show=True):
    """A box running from a to b. depth is its size across the upward direction."""
    matrix = along(a, b)
    solid(matrix, ((Vector(b) - Vector(a)).length, width, depth), slot, bevel, col, show)
    return matrix


def loft(rings, slot, caps=(True, True), edges=(), slots=None):
    """Joins closed rings of points into a surface, whichever way round they are. edges: the gaps between rings that are worn.
    slots: a slot per gap, in place of slot."""
    n, count = len(rings[0]), len(rings)
    verts = [Vector(p) for ring in rings for p in ring]
    around = [0.0]
    widest = max(rings, key=lambda ring: sum((Vector(ring[i]) - Vector(ring[i - 1])).length for i in range(n)))
    for i in range(n):
        around.append(around[-1] + (Vector(widest[(i + 1) % n]) - Vector(widest[i])).length)
    down = [0.0]
    for a, b in zip(rings, rings[1:]):
        down.append(down[-1] + max((Vector(q) - Vector(p)).length for p, q in zip(a, b)))
    faces, uvs, worn, names = [], [], [], []
    for r in range(count - 1):
        for i in range(n):
            j = (i + 1) % n
            faces.append((r * n + i, r * n + j, (r + 1) * n + j, (r + 1) * n + i))
            uvs.append([(down[r], around[i]), (down[r], around[i + 1]), (down[r + 1], around[i + 1]), (down[r + 1], around[i])])
            worn.append(1 if r in edges else 0)
            names.append(slots[r] if slots else slot)
    for wanted, r, turn in ((caps[0], 0, True), (caps[1], count - 1, False)):
        if wanted:
            f = tuple(range(r * n, r * n + n))
            f = tuple(reversed(f)) if turn else f
            faces.append(f)
            uvs.append(planar([verts[i] for i in f]))
            worn.append(0)
            names.append((slots[0] if turn else slots[-1]) if slots else slot)
    middle = sum(verts, Vector()) / len(verts)
    volume = 0.0
    for f in faces:
        for i in range(1, len(f) - 1):
            volume += (verts[f[0]] - middle).dot((verts[f[i]] - middle).cross(verts[f[i + 1]] - middle))
    if volume < 0:
        faces = [tuple(reversed(f)) for f in faces]
        uvs = [list(reversed(f)) for f in uvs]
    emit(verts, faces, names, uvs, worn)


def frame(direction):
    x = Vector(direction).normalized()
    u = x.orthogonal().normalized()
    return x, u, x.cross(u)


def sides_for(radius):
    return 8 if radius < 0.03 else 14 if radius < 0.07 else 24 if radius < 0.2 else 40 if radius < 0.5 else 64


def lathe(base, direction, profile, slot, sides=0, caps=(True, True), edges=(), slots=None, half=None):
    """Turns a profile of (distance along, radius) about an axis from base. half: only the side this way from the axis."""
    x, u, v = frame(direction)
    base = Vector(base)
    sides = sides or sides_for(max(r for _, r in profile))
    if half:
        u = Vector(half).normalized()
        v = x.cross(u)
        turns = [math.pi * (i / sides - 0.5) for i in range(sides + 1)]
    else:
        turns = [2 * math.pi * i / sides for i in range(sides)]
    rings = [[base + x * d + (u * math.cos(t) + v * math.sin(t)) * r for t in turns] for d, r in profile]
    loft(rings, slot, caps, edges, slots)


def tube(a, b, radius, slot, sides=12, inner=0.0, col=True, bevel=None):
    """A cylinder (or, with inner, a pipe) from a to b. sides is only the collision's: what's drawn is round."""
    a, b = Vector(a), Vector(b)
    x, u, v = frame(b - a)
    length = (b - a).length
    c = min(0.012, radius * 0.18, length * 0.2) if bevel is None else bevel
    if inner > 0:
        c = min(c, (radius - inner) * 0.4)
        shown = sides_for(radius)
        ring = [(a, 0, radius - c), (a, c, radius), (a, length - c, radius), (a, length, radius - c),
                (a, length, inner + c), (a, length - c, inner), (a, c, inner), (a, 0, inner + c), (a, 0, radius - c)]
        rings = [[o + x * d + (u * math.cos(2 * math.pi * i / shown) + v * math.sin(2 * math.pi * i / shown)) * r for i in range(shown)] for o, d, r in ring]
        loft(rings, slot, (False, False), (0, 2, 3, 4, 6, 7))
    else:
        lathe(a, x, [(0, radius - c), (c, radius), (length - c, radius), (length, radius - c)], slot, edges=(0, 2))
    if col:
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
        collide(verts, faces)


def cylinder(a, b, radius, sides):
    a, b = Vector(a), Vector(b)
    _, u, v = frame(b - a)
    ring = [(u * math.cos(2 * math.pi * i / sides) + v * math.sin(2 * math.pi * i / sides)) * radius for i in range(sides)]
    return ([a + p for p in ring] + [b + p for p in ring],
            [(i, (i + 1) % sides, sides + (i + 1) % sides, sides + i) for i in range(sides)] + [tuple(reversed(range(sides))), tuple(range(sides, 2 * sides))])


def sweep(points, radius, slot, sides=0, closed=False):
    """A round bar bent through points: cables, hooks, handles, pipes. radius may be one per point. No collision."""
    points = [Vector(p) for p in points]
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(points)
    sides = sides or sides_for(max(radii))
    n = len(points)
    ways = []
    for i in range(n):
        before = points[i - 1] if i or closed else points[i]
        after = points[(i + 1) % n] if i < n - 1 or closed else points[i]
        ways.append((after - before).normalized())
    u = ways[0].orthogonal().normalized()
    rings = []
    for p, way, r in zip(points, ways, radii):
        u = (u - way * u.dot(way)).normalized()
        v = way.cross(u)
        rings.append([p + (u * math.cos(2 * math.pi * i / sides) + v * math.sin(2 * math.pi * i / sides)) * r for i in range(sides)])
    if closed:
        shift = min(range(sides), key=lambda s: (rings[0][s] - rings[-1][0]).length)
        rings.append([rings[0][(i + shift) % sides] for i in range(sides)])
    loft(rings, slot, (not closed, not closed))


def arc(center, u, v, radius, start, end, steps):
    """Points on part of a circle, from start to end in degrees from u toward v."""
    center, u, v = Vector(center), Vector(u), Vector(v)
    return [center + (u * math.cos(math.radians(start + (end - start) * i / steps)) + v * math.sin(math.radians(start + (end - start) * i / steps))) * radius
            for i in range(steps + 1)]


def extrude(profile, matrix, length, slot, bevel=0.0, edges=()):
    """A profile of (y, z) drawn along the matrix's x, centred. bevel narrows the ends toward the profile's middle."""
    cy, cz = (sum(p[i] for p in profile) / len(profile) for i in (0, 1))

    def ring(x, inset):
        points = []
        for y, z in profile:
            d = math.hypot(y - cy, z - cz) or 1
            k = 1 - inset / d
            points.append(matrix @ Vector((x, cy + (y - cy) * k, cz + (z - cz) * k)))
        return points

    h = length / 2
    if bevel:
        loft([ring(-h, bevel), ring(-h + bevel, 0), ring(h - bevel, 0), ring(h, bevel)], slot, edges=(0, 2))
    else:
        loft([ring(-h, 0), ring(h, 0)], slot)


def rounded(y0, y1, z0, z1, radius, steps=6):
    """A rectangle with round corners, as a profile."""
    points = []
    for cy, cz, start in ((y1 - radius, z1 - radius, 0), (y0 + radius, z1 - radius, 90), (y0 + radius, z0 + radius, 180), (y1 - radius, z0 + radius, 270)):
        for i in range(steps + 1):
            t = math.radians(start + 90 * i / steps)
            points.append((cy + radius * math.cos(t), cz + radius * math.sin(t)))
    return points


def i_profile(width, depth, thick=None):
    """An I-beam's outline, with the fillets where its web meets its flanges."""
    t = thick or depth * 0.12
    w, d, web, f = width / 2, depth / 2, t * 0.4, t * 0.6
    c = t * 0.18
    quarter = [(w - c, d), (w, d - c), (w, d - t + c), (w - c, d - t), (web + f, d - t), (web + f * 0.3, d - t - f * 0.3), (web, d - t - f)]
    right = quarter + [(y, -z) for y, z in reversed(quarter)]
    return right + [(-y, -z) for y, z in right]


def girder(a, b, size, slot, col=True, stiff=0.0):
    """An I-beam from a to b, with web stiffeners every stiff metres."""
    matrix, length = along(a, b), (Vector(b) - Vector(a)).length
    extrude(i_profile(size * 0.8, size), matrix, length, slot)
    if stiff:
        count = max(1, round(length / stiff))
        for i in range(count + 1):
            x = -length / 2 + 0.03 + (length - 0.06) * i / count
            for side in (-1, 1):
                solid(matrix @ Matrix.Translation((x, side * size * 0.21, 0)), (size * 0.05, size * 0.34, size * 0.76), slot, size * 0.01, col=False)
    if col:
        solid(matrix, (length, size * 0.8, size), slot, show=False)


def bolt(at, direction, size=0.022, slot="SteelBare"):
    """A hex nut on its washer."""
    lathe(at, direction, [(0, size * 1.6), (size * 0.25, size * 1.6)], slot, 12, caps=(False, True))
    lathe(at, direction, [(size * 0.2, size), (size * 0.95, size), (size * 1.15, size * 0.8)], slot, 6, caps=(False, True))


def plate(corners, thickness, slot, bevel_in=0.0, col=True, show=True):
    """A flat-ish slab from four corners (counter-clockwise seen from outside), growing inward."""
    p = [Vector(c) for c in corners]
    n = (p[2] - p[0]).cross(p[3] - p[1]).normalized()
    if bevel_in:
        mid = sum(p, Vector()) / 4
        p = [c + (mid - c).normalized() * bevel_in for c in p]
    if show:
        emit([c - n * thickness for c in p] + p, HEX, slot)
    if col:
        full = [Vector(c) for c in corners]
        collide([c - n * thickness for c in full] + full, HEX)


def corrugated(origin, u, v, width, height, slot, pitch=0.3, depth=0.05, fold=0.012):
    """A sheet of trapezoid ribs, folded over a small radius. Its front faces u x v; the ribs run along v. No collision: put a
    box behind it."""
    origin, u, v = Vector(origin), Vector(u).normalized(), Vector(v).normalized()
    n = u.cross(v)
    count = max(1, round(width / pitch))
    p = width / count
    corners = []
    for i in range(count):
        corners += [(i * p, 0), (i * p + p * 0.3, 0), (i * p + p * 0.5, depth), (i * p + p * 0.8, depth)]
    corners.append((width, 0))
    if fold:
        profile = [corners[0]]
        for a, b, c in zip(corners, corners[1:], corners[2:]):
            for other in (a, c):
                k = fold / math.dist(b, other)
                profile.append((b[0] + (other[0] - b[0]) * k, b[1] + (other[1] - b[1]) * k))
        profile.append(corners[-1])
    else:
        profile = corners
    verts = [origin + u * s + n * d for s, d in profile] + [origin + u * s + n * d + v * height for s, d in profile]
    k = len(profile)
    run = [0.0]
    for a, b in zip(profile, profile[1:]):
        run.append(run[-1] + math.dist(a, b))
    emit(verts, [(i, i + 1, k + i + 1, k + i) for i in range(k - 1)], slot,
         [[(run[i], 0), (run[i + 1], 0), (run[i + 1], height), (run[i], height)] for i in range(k - 1)])


def planks(matrix, size, slot, count, gap=0.008, bevel=0.006, uneven=0.004):
    """Boards along the matrix's x, side by side in its y. No collision."""
    pitch = size[1] / count
    for i in range(count):
        at = Matrix.Translation((current.rng.uniform(-uneven, uneven), -size[1] / 2 + pitch * (i + 0.5), current.rng.uniform(-uneven, 0)))
        solid(matrix @ at, (size[0], pitch - gap, size[2]), slot, bevel, col=False)


def ramp(low, high, width, slot, thickness=0.25, ribs=True):
    """A walkable slab whose top runs from low to high: concrete, boards or steel plate between channels."""
    low, high = Vector(low), Vector(high)
    x = (high - low).normalized()
    y = Vector((0, 0, 1)).cross(x).normalized()
    z = x.cross(y)
    drop = z * thickness / 2
    length = (high - low).length
    matrix = beam(low - drop, high - drop, width, thickness, slot, show=slot == "Orange")
    if slot == "Concrete":  # Pours with a grooved face for grip between plain margins, and steel at both ends.
        count = max(1, round(length / 2.5))
        for i in range(count):
            middle = -length / 2 + length * (i + 0.5) / count
            solid(matrix @ Matrix.Translation((middle, 0, 0)), (length / count, width, thickness), slot, 0.015, col=False)
            ridges = int((length / count - 0.3) / 0.16)
            for k in range(ridges):
                at = middle + (k - (ridges - 1) / 2) * 0.16
                solid(matrix @ Matrix.Translation((at, 0, thickness / 2)), (0.1, width - 0.75, 0.016), slot, 0.007, col=False, vary=False)
        for end in (-1, 1):
            solid(matrix @ Matrix.Translation((end * (length / 2 - 0.09), 0, thickness / 2 - 0.02)), (0.18, width - 0.02, 0.05), "SteelDark", 0.008, col=False)
            for k in range(6):
                bolt(matrix @ Vector((end * (length / 2 - 0.09), (k - 2.5) * (width - 0.6) / 5, thickness / 2 + 0.004)), z, 0.014)
    elif slot == "Wood":
        planks(matrix @ Matrix.Translation((0, 0, thickness / 2 - 0.025)), (length, width, 0.05), "Wood", round(width / 0.225))
        for s in (-1, 1):
            solid(matrix @ Matrix.Translation((0, s * (width / 2 - 0.2), -0.025)), (length, 0.05, thickness - 0.05), "SteelBare", 0.006, col=False)
    elif slot == "SteelDark":
        count = max(1, round(length / 2.4))
        for i in range(count):
            solid(matrix @ Matrix.Translation((-length / 2 + length * (i + 0.5) / count, 0, thickness / 2 - 0.02)),
                  (length / count - 0.006, width - 0.06, 0.04), slot, 0.005, col=False)
        for s in (-1, 1):
            channel = [(0, 0), (0, thickness), (-s * 0.08, thickness), (-s * 0.08, thickness - 0.015), (-s * 0.015, thickness - 0.02),
                       (-s * 0.015, 0.02), (-s * 0.08, 0.015), (-s * 0.08, 0)]
            extrude([(p + s * width / 2, q - thickness / 2) for p, q in channel], matrix, length, "SteelTeal")
        for i in range(1, round(length / 1.2)):
            solid(matrix @ Matrix.Translation((-length / 2 + 1.2 * i, 0, -0.03)), (0.05, width - 0.1, thickness - 0.08), "SteelTeal", 0.005, col=False)
    if ribs:
        steps = int(length / 0.5)
        for i in range(1, steps):
            c = low + (high - low) * i / steps
            beam(c - y * (width / 2 - 0.15), c + y * (width / 2 - 0.15), 0.05, 0.03, "Wood" if slot == "Wood" else "SteelBare", bevel=0.006, col=False)


def railing(a, b, slot="Orange", panel=False):
    """Welded tube on flanged feet. The collision is square bars of the same thickness."""
    a, b = Vector(a), Vector(b)
    count = max(1, round((b - a).length / 2.0))
    up = Vector((0, 0, 1))
    way = (b - a).normalized()
    side = up.cross(way).normalized()
    for i in range(count + 1):
        p = a + (b - a) * i / count
        beam(p, p + up * 1.1, 0.06, 0.06, slot, show=False)
        lathe(p, up, [(0, 0.03), (1.1, 0.03)], slot, 14, caps=(False, False))
        lathe(p, up, [(0, 0.065), (0.008, 0.065), (0.012, 0.06)], slot, 16, caps=(False, True))
        for h in (0.55, 1.1):  # The welded joints.
            lathe(p + up * (h - 0.034), up, [(0, 0.031), (0.012, 0.035), (0.056, 0.035), (0.068, 0.031)], slot, 14, caps=(False, h > 1))
    for h in (0.55, 1.1):
        beam(a + up * h, b + up * h, 0.06, 0.06, slot, show=False)
        sweep([a + up * h - way * 0.03, a + up * h, b + up * h, b + up * h + way * 0.03], [0.02, 0.03, 0.03, 0.02], slot, 14)
    beam(a + up * 0.08, b + up * 0.08, 0.03, 0.16, "SteelDark", bevel=0.004)
    if panel:
        beam(a + up * 0.6, b + up * 0.6, 0.05, 0.9, "SteelTeal", show=False)
        for i in range(count):  # A sheet in a frame between each pair of posts.
            p, q = a + (b - a) * i / count + way * 0.05, a + (b - a) * (i + 1) / count - way * 0.05
            beam(p + up * 0.6, q + up * 0.6, 0.02, 0.88, "SteelTeal", bevel=0.003, col=False)
            for h in (0.18, 1.02):
                beam(p + up * h, q + up * h, 0.05, 0.05, "SteelTeal", bevel=0.006, col=False)
            for r in (p, q):
                beam(r + up * 0.17, r + up * 1.03, 0.05, 0.05, "SteelTeal", bevel=0.006, col=False)
                for h in (0.3, 0.6, 0.9):
                    for s in (-1, 1):
                        bolt(r + up * h + side * s * 0.025, side * s, 0.009)


def column(x, y, z0, z1, size, slot="SteelTeal"):
    girder((x, y, z0), (x, y, z1), size, slot)
    w = size * 0.8
    box(x - w, x + w, y - w, y + w, z0, z0 + 0.06, "SteelDark", col=False)
    r = min(0.026, size * 0.06)
    for sx in (-1, 1):
        for sy in (-1, 1):
            bolt((x + sx * w * 0.78, y + sy * w * 0.78, z0 + 0.06), (0, 0, 1), r)
    for s in (-1, 1):  # Gussets from the base plate to the web.
        h, d = size * 0.7, w * 0.9
        verts = [(x + s * size * 0.05, y - 0.008, z0 + 0.05), (x + s * d, y - 0.008, z0 + 0.05), (x + s * size * 0.05, y - 0.008, z0 + 0.06 + h)]
        verts += [(p, q + 0.016, r2) for p, q, r2 in verts]
        faces = [(0, 1, 2), (5, 4, 3), (1, 0, 3, 4), (2, 1, 4, 5)]
        emit(verts, faces if s > 0 else [tuple(reversed(f)) for f in faces], slot)


def text(string, size, matrix, slot, depth=0.02):
    curve = bpy.data.curves.new("text", "FONT")
    curve.body, curve.size, curve.extrude = string, size, depth
    curve.align_x, curve.align_y = "CENTER", "CENTER"
    curve.resolution_u = 6
    obj = bpy.data.objects.new("text", curve)
    mesh = bpy.data.meshes.new_from_object(obj)
    emit([matrix @ v.co for v in mesh.vertices], [tuple(p.vertices) for p in mesh.polygons], slot)
    bpy.data.objects.remove(obj)
    bpy.data.curves.remove(curve)
    bpy.data.meshes.remove(mesh)


def grooves(matrix, length, width, pitch=0.16, slot="Concrete"):
    """Low ridges across a slope, for grip. The matrix is at the middle of its face, x downhill and z out of it. No collision."""
    count = int((length - 0.3) / pitch)
    for i in range(count):
        solid(matrix @ Matrix.Translation(((i - (count - 1) / 2) * pitch, 0, 0)), (0.1, width, 0.016), slot, 0.007, col=False, vary=False)


def facing(position, yaw):
    """A matrix for upright text that is read by someone looking along yaw (degrees)."""
    return Matrix.Translation(position) @ Matrix.Rotation(math.radians(yaw - 90), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X")


def hidden(shape, *args):
    """A shape's collision without its looks, which something finer has."""
    kept = [list(k) for k in (current.verts, current.faces, current.slots, current.uvs, current.edges, current.tones)]
    shape(*args)
    current.verts, current.faces, current.slots, current.uvs, current.edges, current.tones = kept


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
for s in (-1, 1):  # The slopes at the slip's ends: grooved, with a steel strip where they meet the floors.
    a, b = Vector((s * SLIP_X, SLIP_Y / 2, 0)), Vector((s * 28, SLIP_Y / 2, SLIP_Z))
    slope = along(a, b)
    grooves(slope, (b - a).length - 0.5, SLIP_Y - 0.5)
    for end in (-1, 1):
        solid(slope @ Matrix.Translation((end * ((b - a).length / 2 - 0.1), 0, -0.012)), (0.2, SLIP_Y - 0.02, 0.03), "SteelDark", 0.006, col=False)
for x0, x1 in ((-SLIP_X, 9.5), (18.5, SLIP_X)):  # Steel edge, bolted down, and paint along the slip.
    count = round((x1 - x0) / 3)
    for i in range(count):
        a, b = x0 + (x1 - x0) * i / count, x0 + (x1 - x0) * (i + 1) / count
        box(a + 0.004, b - 0.004, SLIP_Y - 0.02, SLIP_Y + 0.25, -0.3, 0.015, "SteelDark", 0.012, col=False)
        for x in (a + 0.3, (a + b) / 2, b - 0.3):
            bolt((x, SLIP_Y + 0.17, 0.012), (0, 0, 1), 0.016)
    for i in range(int((x1 - x0) / 1.2)):
        x = x0 + 0.3 + i * 1.2
        plate([(x, 5.35, 0.004), (x + 0.55, 5.35, 0.004), (x + 0.95, 5.8, 0.004), (x + 0.4, 5.8, 0.004)], 0.01, "HazardPaint", col=False)
rail = [(0.07, 0), (0.07, 0.012), (0.012, 0.028), (0.012, 0.066), (0.034, 0.074), (0.036, 0.094), (0.028, 0.1)]
rail += [(-y, z) for y, z in reversed(rail)]
extrude(rail, along((-28, 1.4, SLIP_Z), (28, 1.4, SLIP_Z)), 56, "SteelBare")  # Cradle rail along the slip floor.
for i in range(47):  # Its sole plates and clips.
    x = -27.6 + 1.2 * i
    box(x - 0.09, x + 0.09, 1.22, 1.58, SLIP_Z, SLIP_Z + 0.016, "SteelDark", 0.004, col=False)
    for s in (-1, 1):
        bolt((x, 1.4 + s * 0.12, SLIP_Z + 0.016), (0, 0, 1), 0.014)
for x in range(-26, 27, 4):  # Ribs down the slip wall.
    if not 8 < x < 20:
        box(x - 0.2, x + 0.2, SLIP_Y - 0.12, SLIP_Y + 0.1, SLIP_Z, -0.3, "Concrete", 0.035, col=False)
for x in (-20, 24):  # Rungs up it, and mooring rings.
    for s in (-1, 1):
        sweep([(x + s * 0.21, SLIP_Y - 0.06, SLIP_Z + 0.1), (x + s * 0.21, SLIP_Y - 0.06, -0.32)], 0.018, "SteelBare")
        for z in (SLIP_Z + 0.35, -1.35, -0.45):
            box(x + s * 0.21 - 0.02, x + s * 0.21 + 0.02, SLIP_Y - 0.065, SLIP_Y + 0.02, z - 0.03, z + 0.03, "SteelBare", 0.004, col=False)
    for i in range(7):
        sweep([(x - 0.21, SLIP_Y - 0.06, SLIP_Z + 0.25 + 0.3 * i), (x + 0.21, SLIP_Y - 0.06, SLIP_Z + 0.25 + 0.3 * i)], 0.014, "SteelBare")
for x in (-24, -16, -8, 28):
    box(x - 0.1, x + 0.1, SLIP_Y - 0.03, SLIP_Y + 0.02, -0.95, -0.7, "SteelDark", 0.006, col=False)
    sweep(arc((x, SLIP_Y - 0.05, -0.92), (1, 0, 0), (0, 0, 1), 0.11, 0, 345, 23), 0.016, "SteelBare", closed=True)
box(-33, 33, 8.05, 8.35, -0.02, 0.002, "Rubber", 0, col=False)  # A drain along the slip: cover plates with a slot between. A
for i in range(44):  # grating's bars would shimmer from afar.
    for y in (8.05, 8.215):
        box(-33 + 1.5 * i + 0.004, -31.5 + 1.5 * i - 0.004, y, y + 0.135, -0.02, 0.006, "SteelDark", 0.003, col=False)
FLAT = 0.004  # How far paint stands off the floor, so that the two don't flicker.


def stripe(x0, x1, y0, y1, slot="Marking"):
    box(x0, x1, y0, y1, -0.01, FLAT, slot, 0, col=False)


def bay(x, y, wide, deep, yaw, name):
    """A painted place for a container: corners, and its number at the end."""
    turn = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    for a in (-1, 1):
        for b in (-1, 1):
            solid(turn @ Matrix.Translation((a * (wide / 2 - 0.4), b * deep / 2, FLAT / 2 - 0.003)), (0.9, 0.1, FLAT + 0.006), "Marking", 0, col=False)
            solid(turn @ Matrix.Translation((a * wide / 2, b * (deep / 2 - 0.35), FLAT / 2 - 0.003)), (0.1, 0.8, FLAT + 0.006), "Marking", 0, col=False)
    text(name, 0.75, turn @ Matrix.Translation((0, -deep / 2 - 0.6, FLAT - 0.001)), "Marking", 0.001)


def hatched(x0, x1, y0, y1):
    """Keep clear: a box of slanted stripes."""
    for a, b, c, d in ((x0, x1, y0, y0 + 0.1), (x0, x1, y1 - 0.1, y1), (x0, x0 + 0.1, y0, y1), (x1 - 0.1, x1, y0, y1)):
        stripe(a, b, c, d, "HazardPaint")
    tall = y1 - y0 - 0.2
    for i in range(int((x1 - x0 - 0.2 - tall) / 0.6) + 1):
        x = x0 + 0.1 + 0.6 * i
        plate([(x, y0 + 0.1, FLAT), (x + 0.2, y0 + 0.1, FLAT), (x + 0.2 + tall, y1 - 0.1, FLAT), (x + tall, y1 - 0.1, FLAT)], 0.01, "HazardPaint", col=False)


for x0, x1 in ((-42, -9), (9, 42)):  # Lines along the walkways.
    stripe(x0, x1, 18.4, 18.52)
    stripe(x0, x1, 9.0, 9.12)
bay(-25, 11.2, 7.0, 3.3, 14, "BAY 1")
bay(17.5, 11.5, 7.0, 3.3, 270, "BAY 2")
bay(-34, 22, 7.0, 3.3, 2, "BAY 3")
hatched(3.8, 6.6, 27.5, 30.2)  # At the feet of the catwalk's ramp and the quay's.
hatched(-35.7, -33.4, 9.3, 12.7)
hatched(33.4, 35.7, 9.3, 12.7)
for x, y in ((-5.5, 20.5), (36.5, 15.5), (-39.5, 16.2), (6.5, 22.5)):  # Manholes: a cast ring, and a cover with a tread.
    lathe((x, y, -0.02), (0, 0, 1), [(0, 0.47), (0.026, 0.47), (0.028, 0.46), (0.028, 0.405), (0.0, 0.4)], "SteelBare", 48, caps=(False, False), edges=(1,))
    lathe((x, y, -0.02), (0, 0, 1), [(0, 0.394), (0.022, 0.394), (0.025, 0.388)], "SteelDark", 48, caps=(False, True), edges=(1,))
    for i in range(-5, 6):
        for j in range(-5, 6):
            if math.hypot(i, j) * 0.066 < 0.35:
                solid(Matrix.Translation((x + i * 0.066, y + j * 0.066, 0.005)) @ Matrix.Rotation(math.radians(45 if (i + j) % 2 else -45), 4, "Z"), (0.045, 0.014, 0.006), "SteelDark", 0.002, col=False)
for x, y in ((-3.0, 24.0), (24.5, 9.9), (-45.5, 14.5)):  # Steel plates over a cable pit.
    for i in range(3):
        box(x + i * 1.0 + 0.004, x + i * 1.0 + 0.996, y, y + 1.3, -0.02, 0.008, "SteelDark", 0.004, col=False)
        for u in (0.08, 0.92):
            for v in (0.08, 1.22):
                lathe((x + i + u, y + v, 0.008), (0, 0, 1), [(0, 0.018), (0.003, 0.015)], "SteelBare", 14, caps=(False, True))
for i in range(12):  # Tie-down pots: a ring lying in a cup.
    x, y = -48.4 + 8.8 * i, 13.2 if i % 2 else 22.0
    lathe((x, y, -0.02), (0, 0, 1), [(0, 0.1), (0.024, 0.1), (0.026, 0.094), (0.026, 0.078), (0.021, 0.075)], "SteelBare", 32, caps=(False, False), edges=(1,))
    lathe((x, y, 0), (0, 0, 1), [(0, 0.077), (0.002, 0.077)], "Rubber", 28, caps=(False, True))
    sweep(arc((x, y, 0.004), (1, 0, 0), (0, 1, 0), 0.052, 0, 345, 23), 0.007, "SteelBare", closed=True)

module("WallLong")  # North wall, facing south.
box(-57, 57, HALF_Y, HALF_Y + 0.6, 0, 9, "ConcreteDark")
box(-57, 57, HALF_Y, HALF_Y + 0.6, 13, EAVES + 0.6, "SteelDark")
box(-57, 57, HALF_Y + 0.25, HALF_Y + 0.35, 9, 13, "SteelDark", show=False)  # The windows still stop bullets.
for i in range(14):  # Two sheets high, lapped at each column.
    for z, height in ((2.4, 3.25), (5.62, 3.2)):
        corrugated((-57 + 114 / 14 * i, HALF_Y - (0.02 if z > 5 else 0.008), z), (1, 0, 0), (0, 0, 1), 114 / 14, height, "Cladding", 0.42, 0.07)
tiles(-57, 57, HALF_Y - 0.18, HALF_Y, 0, 2.4, "Concrete", 4.07)
box(-57, 57, HALF_Y - 0.21, HALF_Y, 2.36, 2.46, "SteelBare", 0.01, col=False)  # Flashing over the plinth.
for i in range(15):
    x = -56 + i * 8
    column(x, HALF_Y - 0.42, 0, EAVES, 0.55)
    for k in range(1, 5):
        if i < 14:
            box(x + k * 1.6 - 0.04, x + k * 1.6 + 0.04, HALF_Y + 0.2, HALF_Y + 0.4, 9, 13, "SteelDark", 0.01, col=False)
    box(x - 0.24, x + 0.24, HALF_Y - 1.4, HALF_Y - 0.68, 10.0, 10.24, "SteelTeal", 0.015, col=False)  # The crane rail's bracket.
    beam((x, HALF_Y - 0.72, 9.2), (x, HALF_Y - 1.3, 10.05), 0.1, 0.14, "SteelTeal", col=False)
    box(x - 0.05, x + 0.05, HALF_Y - 0.55, HALF_Y - 0.26, 7.02, 8.2, "SteelBare", 0.008, col=False)  # The pipes' hanger.
    for z in (7.2, 7.6, 8.0):
        tube((x - 0.03, HALF_Y - 0.4, z), (x + 0.03, HALF_Y - 0.4, z), 0.125, "SteelBare", col=False)
for z in (9.0, 11.0, 12.95):
    box(-57, 57, HALF_Y - 0.05, HALF_Y + 0.4, z - 0.07, z + 0.07, "SteelTeal", col=False)
girder((-56, HALF_Y - 1.1, 10.6), (56, HALF_Y - 1.1, 10.6), 0.7, "Orange", stiff=2)  # Travelling-crane rail.
extrude(rail, along((-56, HALF_Y - 1.1, 10.95), (56, HALF_Y - 1.1, 10.95)), 112, "SteelBare")
for i in range(3):  # Service pipes, with a flanged joint every so often.
    z, slot = 7.2 + 0.4 * i, "SteelDark" if i else "HullRed"
    sweep([(-56, HALF_Y - 0.4, z), (56, HALF_Y - 0.4, z)], 0.1, slot)
    for k in range(9):
        x = -50 + 12.4 * k + 1.1 * i
        for d in (-0.024, 0.004):
            tube((x + d, HALF_Y - 0.4, z), (x + d + 0.02, HALF_Y - 0.4, z), 0.165, slot, col=False, bevel=0.003)
        for k2 in range(6):
            t = math.radians(60 * k2)
            bolt((x + 0.024, HALF_Y - 0.4 + 0.135 * math.cos(t), z + 0.135 * math.sin(t)), (1, 0, 0), 0.011)
for i in (1, 4, 6, 9, 11, 13):  # Between the columns: junction boxes with conduit up to the pipes.
    x = -56 + i * 8 + 0.9
    box(x - 0.2, x + 0.2, HALF_Y - 0.3, HALF_Y - 0.17, 1.35, 1.95, "SteelBare", 0.02, col=False)
    box(x - 0.17, x + 0.17, HALF_Y - 0.312, HALF_Y - 0.29, 1.38, 1.92, "SteelBare", 0.01, col=False)
    box(x + 0.1, x + 0.13, HALF_Y - 0.33, HALF_Y - 0.3, 1.6, 1.7, "SteelDark", 0.006, col=False)
    sweep([(x, HALF_Y - 0.23, 1.95), (x, HALF_Y - 0.23, 6.7), (x, HALF_Y - 0.27, 6.85), (x, HALF_Y - 0.36, 6.95), (x, HALF_Y - 0.4, 7.1)], 0.022, "SteelBare")
    for z in (2.7, 4.0, 5.3, 6.4):
        box(x - 0.05, x + 0.05, HALF_Y - 0.235, HALF_Y - 0.05, z - 0.012, z + 0.012, "SteelBare", 0.003, col=False)

module("WallEnd")  # West wall, facing east: the shut dock door.
box(-HALF_X - 0.6, -HALF_X, -33, 33, 0, 19, "SteelDark")
for y in (-HALF_Y, 12):
    for i in range(4):
        top = RIDGE + 0.3 - min(abs(y + 5 * i), abs(y + 5 * i + 5)) / 8  # Up into the roof.
        for z, height in ((0, 7.3), (7.25, top - 7.25)):
            corrugated((-HALF_X + (0.02 if z else 0.008), y + 5 * i, z), (0, 1, 0), (0, 0, 1), 5, height, "Cladding", 0.42, 0.07)
for i in range(16):
    z = 0.05 + i * 0.75
    box(-HALF_X, -HALF_X + 0.18, -11.6, 11.6, z, z + 0.7, "SteelTeal", 0.05, col=False)
    box(-HALF_X, -HALF_X + 0.135, -11.6, 11.6, z + 0.66, z + 0.79, "SteelDark", 0.01, col=False)
    for y in range(-10, 11, 5):  # Hinges between the slats.
        box(-HALF_X + 0.12, -HALF_X + 0.2, y - 0.14, y + 0.14, z - 0.12, z + 0.1, "SteelDark", 0.01, col=False)
        for s in (-1, 1):
            bolt((-HALF_X + 0.198, y + s * 0.09, z + 0.05), (1, 0, 0), 0.014)
for y in (-12, 12):
    column(-HALF_X + 0.4, y, 0, 14, 0.8, "Orange")
girder((-HALF_X + 0.4, -12.4, 12.6), (-HALF_X + 0.4, 12.4, 12.6), 1.0, "Orange", stiff=2)
for y in (-26, -19, 19, 26):
    column(-HALF_X + 0.35, y, 0, 15, 0.5)
text("DRYDOCK", 2.6, facing((-HALF_X + 0.2, 0, 9.4), 180), "Marking")
corrugated((-HALF_X + 0.008, -12, 14), (0, 1, 0), (0, 0, 1), 24, 4.6, "Cladding", 0.42, 0.07)

module("Truss")  # Spans the hall across y; placed along x.
girder((0, -HALF_Y, EAVES), (0, HALF_Y, EAVES), 0.35, "SteelTeal")


def gusset(y, z, w, h):
    """The plate where a truss's members meet, with its bolts."""
    for s in (-1, 1):
        box(s * 0.085 - 0.008, s * 0.085 + 0.008, y - w / 2, y + w / 2, z - h / 2, z + h / 2, "SteelTeal", 0.004, col=False)
        for dy in (-0.32, 0, 0.32):
            for dz in (-0.28, 0.28):
                bolt((s * 0.093, y + dy * w, z + dz * h), (s, 0, 0), 0.02)


for side in (-1, 1):
    girder((0, side * HALF_Y, EAVES + 0.35), (0, 0, RIDGE), 0.35, "SteelTeal")
    for i in range(1, 8):
        y, top = side * i * 4, RIDGE - i * 0.5
        beam((0, y, EAVES), (0, y, top), 0.12, 0.12, "SteelTeal")
        beam((0, y, EAVES), (0, y - side * 4, top + 0.5), 0.1, 0.1, "SteelTeal")
        gusset(y, EAVES + 0.2, 0.62, 0.36)
        gusset(y, top - 0.2, 0.5, 0.34)
beam((0, 0, EAVES), (0, 0, RIDGE), 0.16, 0.16, "SteelTeal")
gusset(0, EAVES + 0.2, 0.7, 0.4)
gusset(0, RIDGE - 0.25, 0.8, 0.5)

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
    for j in range(5):  # Purlins: deep ones over the trusses' posts, and lighter ones between, under the sheets.
        girder((x0, 8 * j, RIDGE + 0.2 - j), (x0 + 8, 8 * j, RIDGE + 0.2 - j), 0.22, "SteelTeal", col=False)
        for k in range(1, 3):
            y = 8 * j + 8 * k / 3
            if j < 4 and not (j in (1, 2) and i % 3 != (0 if j == 1 else 2)):
                beam((x0, y, RIDGE + 0.27 - y / 8), (x0 + 8, y, RIDGE + 0.27 - y / 8), 0.07, 0.14, "SteelTeal", col=False)
    if i in (0, 4, 9, 13):  # Rods that cross in the braced bays, with a turnbuckle in each.
        for j in (0, 2):
            for a, b in ((x0, x0 + 8), (x0 + 8, x0)):
                p, q = Vector((a, 8 * j, RIDGE + 0.02 - j)), Vector((b, 8 * j + 16, RIDGE - 1.98 - j))
                sweep([p, q], 0.014, "SteelBare")
                m, way = p + (q - p) * 0.3, (q - p).normalized()
                lathe(m, way, [(0, 0.016), (0.03, 0.034), (0.27, 0.034), (0.3, 0.016)], "SteelBare", 14)
    for j in (1, 2):  # A steel kerb round each skylight.
        if i % 3 != (0 if j == 1 else 2):
            y0, y1 = 8 * j, 8 * j + 8
            for x in (x0 + 0.05, x0 + 7.95):
                beam((x, y0, RIDGE + 0.36 - y0 / 8), (x, y1, RIDGE + 0.36 - y1 / 8), 0.1, 0.26, "SteelBare", col=False)
extrude([(0.06, 0), (0.06, 0.02), (0.012, 0.024), (0.012, 0.09), (-0.012, 0.09), (-0.012, 0.024), (-0.06, 0.02), (-0.06, 0)],
        along((-56, 20, EAVES - 0.262), (56, 20, EAVES - 0.262)), 112, "SteelTeal")  # The lamps hang from this rail, under the trusses.
for x in range(-44, 45, 16):
    box(x - 0.09, x + 0.09, 19.93, 20.07, EAVES - 0.29, EAVES - 0.24, "SteelDark", 0.008, col=False)
    sweep([(x + 0.03, 20, EAVES - 0.28), (x + 0.12, 20.03, 13.2), (x + 0.1, 20.02, 12.4), (x + 0.03, 20, 11.75)], 0.009, "Rubber")
z, y0, y1, slot = EAVES - 0.262, 6.0, 6.45, "SteelBare"  # A cable tray, and the cables in it.
box(-56, 56, y0, y1, z, z + 0.012, slot, 0, col=False)
for y in (y0, y1):
    box(-56, 56, y - 0.008, y + 0.008, z, z + 0.08, slot, 0.003, col=False)
for k in range(6):
    sweep([(-56 + 4 * i, y0 + 0.06 + 0.065 * k + current.rng.uniform(-0.012, 0.012), z + 0.034) for i in range(29)], 0.02, "Orange" if k == 2 else "Rubber", 8)
DUCT_Y, DUCT_Z, DUCT = 13.0, 13.45, 0.3  # An air duct the length of the hall, strapped to the trusses, above the crane.
lathe((-56, DUCT_Y, DUCT_Z), (1, 0, 0), [(0, DUCT), (112, DUCT)], "SteelBare", 40)
for x, s in ((-56, 1), (56, -1)):  # The collars where it goes through the end walls.
    lathe((x + s * 0.06, DUCT_Y, DUCT_Z), (s, 0, 0), [(0, DUCT + 0.16), (0.05, DUCT + 0.16), (0.06, DUCT + 0.14), (0.06, DUCT)], "SteelDark", 40, edges=(1,))
collide(*cylinder((-56, DUCT_Y, DUCT_Z), (56, DUCT_Y, DUCT_Z), DUCT, 12))
for i in range(74):  # Its seams, and a flange at every fourth.
    x = -55.5 + 1.5 * i + 0.75
    big = 0.035 if i % 4 == 0 else 0.008
    lathe((x - 0.015, DUCT_Y, DUCT_Z), (1, 0, 0), [(0, DUCT), (0.004, DUCT + big), (0.026, DUCT + big), (0.03, DUCT)], "SteelBare", 40, caps=(False, False), edges=(1,) if i % 4 == 0 else ())
for i in range(1, 14):
    x = -56 + 8 * i
    band = arc((x, DUCT_Y, DUCT_Z), (0, 1, 0), (0, 0, 1), DUCT + 0.012, 160, 380, 24)
    sweep([(x, band[0].y, EAVES - 0.1)] + band + [(x, band[-1].y, EAVES - 0.1)], 0.012, "SteelBare", 8)
    if i % 2:  # Outlets, turned down along its sides.
        at = Vector((x + 4, DUCT_Y - DUCT * 0.7, DUCT_Z - DUCT * 0.7))
        way = Vector((0, -1, -1)).normalized()
        lathe(at - way * 0.06, way, [(0, 0.13), (0.14, 0.13), (0.16, 0.19), (0.19, 0.195), (0.19, 0.17), (0.12, 0.1)], "HullWhite", 32, edges=(2, 3))

# ---------------------------------------------------------------- The hull
module("Hull")  # The east side (x > 0) and half of what lies between; placed twice.
SECTION = [(2.0, 0.7), (4.3, 1.1), (5.3, 2.6), (5.7, 4.6), (6.0, 5.9)]
CUT = {(1, 9), (2, 9), (2, 5), (2, 6), (2, 7), (3, 4)}  # (strake, bay): a door, windows and the way onto the deck.
FINE = 6  # Steps per strake: the section is a curve through its points.


def section():
    points = [Vector((0.2, 0.66))] + [Vector(p) for p in SECTION] + [Vector((6.2, 7.0))]
    curve = []
    for i in range(1, 5):
        a, b, c, d = points[i - 1:i + 3]
        for k in range(FINE):
            t = k / FINE
            curve.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    curve.append(points[5])
    return curve


CURVE = section()
INWARD = []  # Unit vectors into the hull, square to the curve.
for i in range(len(CURVE)):
    way = CURVE[min(i + 1, len(CURVE) - 1)] - CURVE[max(i - 1, 0)]
    INWARD.append(Vector((-way.y, way.x)).normalized())


def hull_point(k, y, depth=0.0):
    p = CURVE[k] + INWARD[k] * depth
    return Vector((p.x, y, p.y))


def shell(bay, first, last):
    """The plating of one bay from one strake to another, dished a little between the frames as welded plate is."""
    y0, wide, across = -15 + 2.5 * bay, 2.5, 8
    ks = list(range(first * FINE, (last + 1) * FINE + 1))
    ny, nk = across + 1, len(ks)
    dish = {strake: current.rng.uniform(0.006, 0.018) for strake in range(first, last + 1)}
    verts = []
    for depth in (0.0, 0.1):
        for k in ks:
            strake = min(k // FINE, last)
            up = math.sin(math.pi * (k - strake * FINE) / FINE) ** 2
            for i in range(ny):
                verts.append(hull_point(k, y0 + wide * i / across, depth + dish[strake] * up * math.sin(math.pi * i / across) ** 2))
    n, faces, uvs, edges, slots = ny * nk, [], [], [], []
    height = [0.0]
    for a, b in zip(ks, ks[1:]):
        height.append(height[-1] + (CURVE[b] - CURVE[a]).length)
    for r in range(nk - 1):
        for i in range(across):
            q = (r * ny + i, r * ny + i + 1, (r + 1) * ny + i + 1, (r + 1) * ny + i)
            uv = [(wide * (v % ny) / across, height[v // ny]) for v in q]
            faces += [q, tuple(n + v for v in reversed(q))]
            uvs += [uv, uv[::-1]]
            edges += [0, 0]
            slots += ["HullRed" if ks[r] < 2 * FINE else "HullWhite"] * 2
    rim = [i for i in range(ny)] + [r * ny + across for r in range(1, nk)] + [(nk - 1) * ny + i for i in range(across - 1, -1, -1)] + [r * ny for r in range(nk - 2, 0, -1)]
    for a, b in zip(rim, rim[1:] + rim[:1]):
        faces.append((b, a, n + a, n + b))
        uvs.append([(0, 0), (0.3, 0), (0.3, 0.1), (0, 0.1)])
        edges.append(1)
        slots.append("SteelBare")
    emit(verts, faces, slots, uvs, edges)


def present(strake, bay):
    return 0 <= bay < 12 and (strake, bay) not in CUT


for bay in range(12):
    y0, y1 = -15 + 2.5 * bay, -12.5 + 2.5 * bay
    run = []
    for strake in range(5):
        if strake < 4 and present(strake, bay):
            run.append(strake)
        elif run:
            shell(bay, run[0], run[-1])
            run = []
    for strake in range(4):
        if not present(strake, bay):
            continue
        for k in range(strake * FINE, strake * FINE + FINE, 2):
            a, b = CURVE[k], CURVE[k + 2]
            plate([(a.x, y0, a.y), (a.x, y1, a.y), (b.x, y1, b.y), (b.x, y0, b.y)], 0.1, "HullRed", show=False)
        if strake and present(strake - 1, bay):  # Weld beads: along the strakes...
            sweep([hull_point(strake * FINE, y0, -0.001), hull_point(strake * FINE, y1, -0.001)], 0.008, "HullRed" if strake < 3 else "HullWhite", 6)
        if bay and present(strake, bay - 1):  # ... and up between the bays.
            sweep([hull_point(k, y0, -0.001) for k in range(strake * FINE, strake * FINE + FINE + 1)], 0.008, "HullRed" if strake < 2 else "HullWhite", 6)
for i in range(13):  # Frames: a web with a flange inside, along the curve.
    y, slot = -15 + 2.5 * i, "Orange" if i in (0, 12) else "SteelDark"
    for strake in range(1, 4):
        (xa, za), (xb, zb) = SECTION[strake], SECTION[strake + 1]
        beam((xa - 0.2, y, za), (xb - 0.2, y, zb), 0.12, 0.3, slot, show=False)
    outline = [(0.06, 0.06), (0.06, 0.085), (0.012, 0.09), (0.012, 0.325), (0.06, 0.33), (0.06, 0.35)]
    outline += [(-a, d) for a, d in reversed(outline)]
    loft([[hull_point(k, y + a, d) for a, d in outline] for k in range(FINE, 4 * FINE + 1)], slot)
    if i % 2 == 0:
        girder((0, y, DECK_Z - 0.32), (5.29, y, DECK_Z - 0.32), 0.24, "SteelDark", col=False)
        beam((0, y, DECK_Z - 0.32), (5.5, y, DECK_Z - 0.32), 0.16, 0.24, "SteelDark", show=False)
        knee = [(5.3, DECK_Z - 0.43), (4.86, DECK_Z - 0.43), (5.2, DECK_Z - 0.95)]  # The bracket from beam to frame.
        verts = [(a, y - 0.01, b) for a, b in knee] + [(a, y + 0.01, b) for a, b in knee]
        emit(verts, [(0, 1, 2), (5, 4, 3), (1, 0, 3, 4), (2, 1, 4, 5), (0, 2, 5, 3)], "SteelDark")
    web = [(0, 0.78), (2.0, 0.8)] + [(CURVE[k].x - 0.02, CURVE[k].y + 0.1) for k in range(1, FINE - 1)] + [(4.28, 1.205), (0, 1.205)]
    outline = [(x, y - 0.012, z) for x, z in web] + [(x, y + 0.012, z) for x, z in web]
    count = len(web)  # The floor under the deck: a web from the keel to the bilge.
    emit(outline, [tuple(range(count)), tuple(reversed(range(count, 2 * count)))] + [((j + 1) % count, j, count + j, count + (j + 1) % count) for j in range(count)], slot)
    for x in (0.9, 1.9, 2.9):  # Its lightening holes.
        for side in (-1, 1):
            lathe((x, y + side * 0.012, 1.0), (0, side, 0), [(0, 0.12), (0.006, 0.118), (0.007, 0.1), (0.002, 0.098)], "SteelDark", 28)
            lathe((x, y + side * 0.012, 1.0), (0, side, 0), [(0, 0.098), (0.002, 0.098)], "Rubber", 28, caps=(False, True))
for strake in range(1, 4):  # Stringers: flat bars along the plating between the frames.
    for bay in range(12):
        if (strake, bay) not in CUT:
            for k in ((strake * FINE + 2, strake * FINE + 4) if strake < 3 else (strake * FINE + 3,)):
                ends = [[hull_point(k, y, d) + Vector((0, 0, z)) for d, z in ((0.09, -0.008), (0.19, -0.008), (0.19, 0.008), (0.09, 0.008))]
                        for y in (-15 + 2.5 * bay, -12.5 + 2.5 * bay)]
                loft(ends, "HullRed" if strake < 2 else "HullWhite")
for y in (-9, 4):  # Work lamps, at the lights: a caged bulb on a bracket, and its cable.
    at = Vector((0, y, DECK_Z - 0.2))
    lathe(at, (0, 0, -1), [(0, 0.11), (0.05, 0.11), (0.06, 0.09), (0.14, 0.085)], "SteelDark", 28, edges=(1,))
    lathe(at + Vector((0, 0, -0.14)), (0, 0, -1), [(0, 0.07), (0.1, 0.075), (0.17, 0.055), (0.2, 0.02)], "LampWarm", 24)
    for k in range(6):
        t = math.radians(60 * k)
        d = Vector((math.cos(t), math.sin(t), 0))
        sweep([at + d * 0.095 + Vector((0, 0, -0.12)), at + d * 0.1 + Vector((0, 0, -0.25)), at + d * 0.07 + Vector((0, 0, -0.35)), at + Vector((0, 0, -0.375))], 0.005, "SteelBare", 6)
    sweep(arc(at + Vector((0, 0, -0.24)), (1, 0, 0), (0, 1, 0), 0.1, 0, 345, 23), 0.005, "SteelBare", 6, closed=True)
box(0, 2.1, -15, 15, 0.66, 0.8, "HullRed", show=False)
box(0, 2.03, -15, 15, 0.695, 0.8, "HullRed", 0.004, col=False)
box(0, 4.35, -15, 15, 1.2, 1.4, "SteelDark", show=False)  # Inner floor, in plates.
for i in range(12):
    for x0, x1 in ((0, 2.17), (2.17, 4.35)):
        box(x0, x1, -15 + 2.5 * i, -12.5 + 2.5 * i, 1.2, 1.4, "SteelDark", 0.006, col=False)
tiles(0, 5.65, -15, 15, DECK_Z - 0.2, DECK_Z, "SteelTeal", 2.5, 0.008)
for y0, y1 in ((-15, -5), (-2.5, 15)):  # Bulwark cap, and the rubbing strake under it.
    beam((6.0, y0, 5.95), (6.0, y1, 5.95), 0.26, 0.09, "HullWhite", bevel=0.035)
    k = 3 * FINE + 1
    sweep([hull_point(k, y0 + 0.02), hull_point(k, y0 + 0.06, -0.01), hull_point(k, y1 - 0.06, -0.01), hull_point(k, y1 - 0.02)], [0.02, 0.05, 0.05, 0.02], "SteelDark", 16)
ramp((2.0, 19, 0), (2.0, 15, 1.4), 4.0, "SteelDark", 0.2)
ramp((9.0, 9.0, 0), (4.4, 9.0, 1.4), 1.9, "Orange", 0.15)  # Gangway to the door, clear of the way out of the slip.
for y in (8.06, 9.94):
    beam((9.0, y, -0.04), (4.4, y, 1.36), 0.05, 0.2, "SteelDark", bevel=0.008, col=False)
for bay in (0, 1, 2, 3, 8, 9, 10, 11):  # Keel blocks: concrete, and timbers across it.
    y = -13.75 + 2.5 * bay
    box(0, 1.9, y - 0.5, y + 0.5, 0, 0.35, "Concrete", 0.03)
    box(0, 1.7, y - 0.4, y + 0.4, 0.35, 0.68, "Wood", show=False)
    for k in range(3):
        box(-0.01, 1.7 + current.rng.uniform(-0.05, 0.02), y - 0.4 + 0.27 * k, y - 0.14 + 0.27 * k, 0.35, 0.68, "Wood", 0.015, col=False)
for x, y in ((2.2, 2.6), (2.2, -2.6)):  # Props in the slip, thin enough to sweep past: screw jacks.
    tube((x, y, SLIP_Z), (x, y, 0.7), 0.18, "Orange", 12)
    for z in (SLIP_Z + 0.12, -1.0, 0.35):
        lathe((x, y, z), (0, 0, 1), [(0, 0.18), (0.01, 0.205), (0.07, 0.205), (0.08, 0.18)], "SteelBare", 40, caps=(False, False), edges=(0, 2))
    lathe((x, y, 0.58), (0, 0, 1), [(0, 0.26), (0.03, 0.28), (0.1, 0.28)], "SteelDark", 40, edges=(0,))
    box(x - 0.4, x + 0.4, y - 0.4, y + 0.4, SLIP_Z, SLIP_Z + 0.12, "SteelDark", 0.02, col=False)
    for a in (-1, 1):
        for b in (-1, 1):
            bolt((x + a * 0.31, y + b * 0.31, SLIP_Z + 0.12), (0, 0, 1), 0.03)
# Scaffold up to the deck.
ramp((7.5, -15.4, 0), (7.5, -5, DECK_Z), 2.0, "Wood", 0.12)
box(5.9, 8.5, -5, -2.5, DECK_Z - 0.12, DECK_Z, "Wood", show=False)
planks(Matrix.Translation((7.2, -3.75, DECK_Z - 0.025)), (2.6, 2.5, 0.05), "Wood", 11)
for y in (-4.85, -2.65):
    sweep([(5.95, y, DECK_Z - 0.08), (8.55, y, DECK_Z - 0.08)], 0.03, "SteelBare")


def clamp(p):
    box(p[0] - 0.06, p[0] + 0.06, p[1] - 0.06, p[1] + 0.06, p[2] - 0.045, p[2] + 0.045, "SteelDark", 0.02, col=False)
    bolt((p[0] + 0.06, p[1], p[2]), (1, 0, 0), 0.014)


for x in (6.55, 8.45):
    for y in (-12, -9, -6, -2.6):
        top = DECK_Z if y > -5 else (y + 15.4) / 10.4 * DECK_Z
        foot = 0 if y < -SLIP_Y else SLIP_Z  # The last pair stands in the slip.
        tube((x, y, foot), (x, y, top + (1.1 if x > 8 else 0)), 0.045, "SteelBare", 8)
        lathe((x, y, foot), (0, 0, 1), [(0, 0.1), (0.012, 0.1), (0.016, 0.06), (0.12, 0.055)], "SteelBare", 20, edges=(1,))
        clamp((x, y, top - 0.14))
        if top > 2.6:
            clamp((x, y, 1.3))
        if foot:  # On a timber sole, with the joint where a second length starts.
            box(x - 0.16, x + 0.16, y - 0.16, y + 0.16, foot, foot + 0.045, "Wood", 0.008, col=False)
            lathe((x, y, -0.2), (0, 0, 1), [(0, 0.046), (0.01, 0.058), (0.21, 0.058), (0.22, 0.046)], "SteelBare", 20, caps=(False, False), edges=(0, 2))
    beam((x, -12, 0.1), (x, -6, 4.1), 0.05, 0.05, "SteelBare", show=False)
    sweep([(x, -12.2, 0), (x, -5.85, 4.2)], 0.025, "SteelBare")
tube((8.45, -14.95, 0), (8.45, -14.95, 1.27), 0.03, "SteelBare", 8)  # The rail's first post, by the foot of the ramp.
lathe((8.45, -14.95, 0), (0, 0, 1), [(0, 0.1), (0.012, 0.1), (0.016, 0.05), (0.1, 0.045)], "SteelBare", 20, edges=(1,))
clamp((8.45, -14.95, 1.2))
beam((8.45, -15, 1.25), (8.45, -5, DECK_Z + 1.1), 0.06, 0.06, "SteelBare", show=False)
sweep([(8.45, -15, 1.25), (8.45, -5, DECK_Z + 1.1)], 0.03, "SteelBare")
railing((8.45, -5, DECK_Z), (8.45, -2.5, DECK_Z), "SteelBare")
railing((6.6, -2.5, DECK_Z), (8.45, -2.5, DECK_Z), "SteelBare")
# Deckhouse, vents and hatches: cover on the deck.


def house(x1, y1, z0, z1, radius, slot, col=False):
    """Half a round-cornered block: the other half is the hull turned around."""
    outline = [(0, -y1), (x1 - radius, -y1)]
    outline += [(x1 - radius + radius * math.sin(math.radians(t)), -y1 + radius - radius * math.cos(math.radians(t))) for t in range(15, 91, 15)]
    outline += [(x, -y) for x, y in reversed(outline)]
    c = min(0.02, (z1 - z0) / 4)
    loft([[(max(0, x - d), y * (1 - d / y1), z) for x, y in outline] for z, d in ((z0, c), (z0 + c, 0), (z1 - c, 0), (z1, c))], slot, edges=(0, 2))


box(0, 1.7, -3.2, 3.2, DECK_Z, DECK_Z + 2.5, "HullWhite", show=False)
house(1.7, 3.2, DECK_Z, DECK_Z + 2.5, 0.28, "HullWhite")
house(1.725, 3.225, DECK_Z, DECK_Z + 0.14, 0.3, "SteelDark")  # The coaming it stands on.
box(0, 1.9, -3.4, 3.4, DECK_Z + 2.5, DECK_Z + 2.65, "HullRed", show=False)
house(1.9, 3.4, DECK_Z + 2.5, DECK_Z + 2.65, 0.36, "HullRed")
for y in (-2, 0, 2):  # Portholes: a bolted ring round dark glass.
    at = Vector((1.7, y, DECK_Z + 1.6))
    lathe(at, (1, 0, 0), [(0, 0.27), (0.03, 0.265), (0.045, 0.25), (0.045, 0.2), (0.03, 0.185), (0.012, 0.18)], "Bronze", 40, caps=(False, False), edges=(1, 3))
    lathe(at, (1, 0, 0), [(0.0, 0.19), (0.015, 0.19)], "Glass", 40, caps=(False, True))
    for k in range(8):
        t = math.radians(45 * k + 22.5)
        bolt(at + Vector((0.043, 0.225 * math.cos(t), 0.225 * math.sin(t))), (1, 0, 0), 0.011)
    sweep(arc(at + Vector((0.01, 0, 0.02)), (0, 1, 0), (0, 0, 1), 0.32, 20, 160, 14), 0.014, "HullWhite", 8)  # The eyebrow that sheds rain.
at = Matrix.Translation((0.85, -3.2, DECK_Z + 1.12)) @ Matrix.Rotation(math.radians(-90), 4, "Z")  # A weather door: x out, y across.
extrude(rounded(-0.42, 0.42, -0.92, 0.92, 0.2), at, 0.08, "SteelDark", 0.01)
extrude(rounded(-0.36, 0.36, -0.86, 0.86, 0.16), at, 0.11, "HullWhite", 0.012)
sweep([at @ p for p in arc((0.1, 0, 0), (0, 1, 0), (0, 0, 1), 0.14, 0, 345, 23)], 0.012, "SteelBare", closed=True)
for t in (0, 60, 120):
    d = Vector((0, math.cos(math.radians(t)), math.sin(math.radians(t)))) * 0.14
    sweep([at @ (Vector((0.1, 0, 0)) - d), at @ (Vector((0.1, 0, 0)) + d)], 0.008, "SteelBare")
lathe(at @ Vector((0.05, 0, 0)), at.to_3x3() @ Vector((1, 0, 0)), [(0, 0.035), (0.05, 0.035), (0.06, 0.028)], "SteelBare")
for s in (-1, 1):
    for z in (-0.6, 0, 0.6):  # Dogs, and hinges on one side.
        solid(at @ Matrix.Translation((0.05, s * 0.38, z)), (0.05, 0.14, 0.05), "SteelDark", 0.01, col=False)
base = Vector((0, 0, DECK_Z + 2.6))  # The funnel, with a band and a rolled lip. Its collision is a plain cylinder.
ring = [Vector((math.cos(2 * math.pi * i / 20), math.sin(2 * math.pi * i / 20), 0)) * 0.8 for i in range(20)]
collide([base + r for r in ring] + [base + r + Vector((0, 0, 2.6)) for r in ring],
        [(i, (i + 1) % 20, 20 + (i + 1) % 20, 20 + i) for i in range(20)] + [tuple(reversed(range(20))), tuple(range(20, 40))])
lathe(base, (0, 0, 1), [(0, 0.86), (0.08, 0.86), (0.1, 0.8), (1.5, 0.8), (1.5, 0.808), (2.0, 0.808), (2.0, 0.8), (2.46, 0.8), (2.5, 0.83), (2.56, 0.84), (2.6, 0.82), (2.6, 0.76), (2.3, 0.75)],
      "Orange", 36, edges=(1, 9, 10), half=(1, 0, 0),
      slots=["SteelDark", "SteelDark", "Orange", "HullWhite", "HullWhite", "HullWhite", "Orange", "SteelDark", "SteelDark", "SteelDark", "SteelDark", "SteelDark"])
sweep([(0.83, 0.3, DECK_Z + 2.65), (0.83, 0.3, DECK_Z + 4.9), (0.86, 0.3, DECK_Z + 5.05), (0.95, 0.3, DECK_Z + 5.12)], 0.035, "SteelBare")
box(1.2, 3.4, 8.5, 11, DECK_Z, DECK_Z + 0.95, "HullWhite", 0.03)  # Cargo hatch.
box(1.05, 3.55, 8.35, 11.15, DECK_Z + 0.95, DECK_Z + 1.1, "Orange", show=False)
for k in range(4):  # Its cover, in sections with lifting eyes.
    y = 8.35 + 0.7 * k
    box(1.05, 3.55, y + 0.004, y + 0.696, DECK_Z + 0.95, DECK_Z + 1.1, "Orange", 0.025, col=False)
    for x in (1.45, 3.15):
        sweep(arc((x, y + 0.35, DECK_Z + 1.09), (1, 0, 0), (0, 0, 1), 0.05, 0, 180, 8), 0.01, "SteelBare")
for y in (8.9, 9.75, 10.6):
    box(1.12, 3.48, y - 0.06, y + 0.06, DECK_Z, DECK_Z + 0.95, "SteelDark", 0.01, col=False)
    for x, s in ((1.12, -1), (3.48, 1)):
        bolt((x, y, DECK_Z + 0.8), (s, 0, 0), 0.022)
box(1.1, 3.5, 8.4, 11.1, DECK_Z, DECK_Z + 0.05, "SteelDark", 0.012, col=False)
for a, b, r, inner in (((3.9, -9.5, DECK_Z), (3.9, -9.5, DECK_Z + 1.5), 0.28, 0), ((3.9, -9.5, DECK_Z + 1.5), (4.3, -9.5, DECK_Z + 1.75), 0.38, 0.3)):
    hidden(tube, a, b, r, "HullWhite", 14, inner)  # A cowl vent's collision...
bend = [Vector((3.9, -9.5, DECK_Z + 1.2))] + arc((4.2, -9.5, DECK_Z + 1.4), (-1, 0, 0), (0, 0, 1), 0.3, 0, 65, 8) + [Vector((4.3, -9.5, DECK_Z + 1.75))]
lathe((3.9, -9.5, DECK_Z), (0, 0, 1), [(0, 0.36), (0.03, 0.36), (0.035, 0.28), (1.0, 0.28), (1.0, 0.295), (1.06, 0.295), (1.06, 0.28), (1.25, 0.28)], "HullWhite", 40, caps=(False, False), edges=(1, 4))
sweep(bend, [0.28, 0.28, 0.285, 0.295, 0.305, 0.315, 0.325, 0.335, 0.345, 0.355, 0.385], "HullWhite", 40)  # ... and its bent, flared mouth.
way = (bend[-1] - bend[-2]).normalized()
lathe(bend[-1] - way * 0.02, way, [(0, 0.385), (0.02, 0.4), (0.04, 0.385), (0.035, 0.34), (0.024, 0.33)], "HullRed", 40, caps=(False, False), edges=(1,))
lathe(bend[-1] - way * 0.01, way, [(0, 0.335), (0.012, 0.335)], "Glass", 40, caps=(False, True))
for y in (-12.6, 13.2):  # Mooring bitts by the bulwark.
    box(4.55, 4.95, y - 0.4, y + 0.4, DECK_Z, DECK_Z + 0.03, "SteelDark", 0.008, col=False)
    for s in (-1, 1):
        lathe((4.75, y + s * 0.22, DECK_Z + 0.03), (0, 0, 1), [(0, 0.09), (0.24, 0.09), (0.25, 0.115), (0.29, 0.115), (0.3, 0.1)], "SteelDark", 28, edges=(2, 3))


def painted(string, size, y, z, slot):
    """Lettering on the plating's outside, bent to its curve."""
    before = len(current.verts)
    text(string, size, Matrix.Translation((0, y, z)) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X"), slot, 0.002)
    for i in range(before, len(current.verts)):
        x, along_hull, up = current.verts[i]
        k = next(k for k in range(len(CURVE) - 1) if CURVE[k + 1].y >= up)
        t = (up - CURVE[k].y) / (CURVE[k + 1].y - CURVE[k].y)
        current.verts[i] = (CURVE[k].x + (CURVE[k + 1].x - CURVE[k].x) * t + 0.004 + x, along_hull, up)


painted("K-17", 1.1, -12, 3.65, "HullRed")
for k, mark in enumerate(("28", "30", "32", "34")):  # Draft marks.
    painted(mark, 0.22, 14.3, 2.95 + 0.42 * k, "SteelDark")

# ---------------------------------------------------------------- One side's structures
module("Quay")
tiles(-HALF_X, -43, -13, 13, 0, QUAY_Z, "Concrete", 4.3, 0.04)
for y in (-11, 11):
    ramp((-36, y, 0), (-43, y, QUAY_Z), 4, "Concrete", 0.5, ribs=False)
    for s in (-1, 1):  # Kerbs, striped, with a steel guard bolted along the inside.
        a, b = Vector((-36, y + s * 1.9, 0.08)), Vector((-43, y + s * 1.9, QUAY_Z + 0.08))
        beam(a, b, 0.2, 0.2, "Orange", show=False)
        for k in range(14):
            beam(a + (b - a) * k / 14, a + (b - a) * (k + 1) / 14, 0.2, 0.2, "Concrete" if k % 2 else "HazardPaint", bevel=0.022, col=False)
        inside = Vector((0, -s * 0.103, 0))
        beam(a + inside, b + inside, 0.012, 0.1, "SteelDark", bevel=0.004, col=False)
        for k in range(15):
            bolt(a + (b - a) * (k + 0.5) / 15 + inside * 1.06, (0, -s, 0), 0.016)
for y in (-7.8, -5.3, -2.8, 2.8, 5.3, 7.8):  # Rubber fenders on chains.
    lathe((-42.84, y, 0.55), (0, 0, 1), [(0, 0.1), (0.0, 0.17), (0.05, 0.22), (1.75, 0.22), (1.8, 0.17), (1.8, 0.1)], "Rubber", 32)
    for z in (0.75, 1.45, 2.15):
        lathe((-42.84, y, z), (0, 0, 1), [(0, 0.22), (0.012, 0.232), (0.05, 0.232), (0.062, 0.22)], "Rubber", 32, caps=(False, False))
    for k in range(5):  # Links, every other one turned.
        side = (1, 0, 0) if k % 2 else (0, 1, 0)
        middle = Vector((-42.88, y, 2.37 + 0.075 * k))
        u, up = Vector(side), Vector((0, 0, 1))
        link = arc(middle + up * 0.022, u, up, 0.026, 0, 180, 6) + arc(middle - up * 0.022, u, up, 0.026, 180, 360, 6)
        sweep(link, 0.009, "SteelBare", 6, closed=True)
box(-43.05, -42.95, -8.6, 8.6, 2.55, 2.85, "Orange", col=False)
for i in range(18):
    bolt((-42.95, -8.3 + i * 16.6 / 17, 2.7), (1, 0, 0), 0.022)
text("SLIP 4", 1.1, facing((-42.93, 0, 1.4), 180), "Marking")
railing((-43.1, 4.2, QUAY_Z), (-43.1, 8.8, QUAY_Z), panel=True)
railing((-43.1, -8.8, QUAY_Z), (-43.1, -4.2, QUAY_Z), panel=True)
railing((-55.8, -12.9, QUAY_Z), (-48.8, -12.9, QUAY_Z))
railing((-45.2, -12.9, QUAY_Z), (-43.2, -12.9, QUAY_Z))
railing((-48.8, 12.9, QUAY_Z), (-43.2, 12.9, QUAY_Z))
for y0, y1 in ((-12.6, -4.0), (4.0, 12.6)):  # Painted lines round the deck, stencils, and a hatch in it.
    box(-44.6, -44.48, y0, y1, QUAY_Z - 0.01, QUAY_Z + 0.004, "HazardPaint", 0, col=False)
for y in (-12.6, 12.48):
    box(-48.4, -44.48, y, y + 0.12, QUAY_Z - 0.01, QUAY_Z + 0.004, "HazardPaint", 0, col=False)
for y in (-9.6, 9.6):
    text("KEEP CLEAR", 0.42, Matrix.Translation((-45.3, y, QUAY_Z + 0.003)) @ Matrix.Rotation(math.radians(-90), 4, "Z"), "Marking", 0.001)
for y in (-5.2, 5.2):
    box(-51.7, -50.1, y - 0.6, y + 0.6, QUAY_Z - 0.02, QUAY_Z + 0.006, "SteelBare", 0.003, col=False)
    for k in (0, 1):
        box(-51.64 + 0.75 * k, -50.91 + 0.75 * k, y - 0.54, y + 0.54, QUAY_Z - 0.02, QUAY_Z + 0.011, "SteelDark", 0.004, col=False)
        sweep(arc((-51.28 + 0.75 * k, y, QUAY_Z + 0.012), (1, 0, 0), (0, 1, 0), 0.06, 0, 345, 23), 0.007, "SteelBare", closed=True)
for x in (-55.2, -46.8):  # Rings to lash things to.
    for y in (-8.6, 8.6):
        lathe((x, y, QUAY_Z), (0, 0, 1), [(0, 0.1), (0.008, 0.1), (0.01, 0.09)], "SteelDark", 28, caps=(False, True))
        sweep(arc((x, y, QUAY_Z + 0.016), (1, 0, 0), (0, 1, 0), 0.06, 0, 345, 23), 0.009, "SteelBare", closed=True)
for x, y in ((-44, 7.2), (-44, -7.2)):  # Bollards.
    hidden(tube, (x, y, QUAY_Z), (x, y, QUAY_Z + 0.6), 0.2, "SteelDark", 14)
    hidden(tube, (x, y, QUAY_Z + 0.6), (x, y, QUAY_Z + 0.75), 0.32, "SteelDark", 14)
    lathe((x, y, QUAY_Z), (0, 0, 1), [(0, 0.34), (0.03, 0.34), (0.04, 0.325), (0.05, 0.25), (0.12, 0.205), (0.3, 0.195), (0.48, 0.205), (0.56, 0.25), (0.61, 0.305),
                                      (0.66, 0.32), (0.71, 0.3), (0.745, 0.22), (0.755, 0.1)], "SteelDark", 48, edges=(1, 9))
    for k in range(6):
        t = math.radians(60 * k)
        bolt((x + 0.29 * math.cos(t), y + 0.29 * math.sin(t), QUAY_Z + 0.03), (0, 0, 1), 0.02)

module("Catwalk")
ramp((-50.5, 13, QUAY_Z), (-50.5, 20.5, CATWALK_Z), 3, "SteelDark", 0.2)
for x0, x1, y0, y1, nx, ny in ((-55.8, -44, 20.5, 31, 5, 4), (-44, -10, 27.2, 30.6, 14, 1)):  # Plates on joists.
    box(x0, x1, y0, y1, CATWALK_Z - 0.25, CATWALK_Z, "SteelDark", show=False)
    for i in range(nx):
        for j in range(ny):
            a, b = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
            box(a, a + (x1 - x0) / nx, b, b + (y1 - y0) / ny, CATWALK_Z - 0.25, CATWALK_Z, "SteelDark", 0.006, col=False)
            for u in (0.06, (x1 - x0) / nx - 0.06):
                for v in (0.1, (y1 - y0) / ny - 0.1):
                    lathe((a + u, b + v, CATWALK_Z), (0, 0, 1), [(0, 0.022), (0.003, 0.02)], "SteelBare", 12, caps=(False, True))
        girder((x0 + (x1 - x0) * i / nx + 0.1, y0 + 0.2, CATWALK_Z - 0.34), (x0 + (x1 - x0) * i / nx + 0.1, y1 - 0.2, CATWALK_Z - 0.34), 0.18, "SteelTeal", col=False)
for y in (27.3, 30.5):
    girder((-44, y, CATWALK_Z - 0.5), (-10, y, CATWALK_Z - 0.5), 0.5, "SteelTeal", stiff=2)
girder((-55.6, 20.7, CATWALK_Z - 0.5), (-44.2, 20.7, CATWALK_Z - 0.5), 0.5, "SteelTeal", stiff=2)
girder((-44.2, 20.7, CATWALK_Z - 0.5), (-44.2, 30.6, CATWALK_Z - 0.5), 0.5, "SteelTeal", stiff=2)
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
    top = CATWALK_Z + (2.7 if y > 28 else 1.0)
    box(-54.9, -50.2, y - 0.06, y + 0.06, CATWALK_Z, top, "Orange", show=False)
    box(-54.9, -50.2, y - 0.035, y + 0.035, CATWALK_Z, top, "Orange", 0.004, col=False)
    for k in range(6):  # Pressed panels between ribs.
        x = -54.86 + 4.62 * k / 5
        box(x - 0.04, x + 0.04, y - 0.06, y + 0.06, CATWALK_Z, top, "Orange", 0.012, col=False)
    for z in (CATWALK_Z + 0.04, top - 0.04):
        box(-54.9, -50.2, y - 0.06, y + 0.06, z - 0.04, z + 0.04, "Orange", 0.014, col=False)
for x, y in ((-54.9, 26.9), (-50.2, 26.9), (-50.2, 30.5)):
    beam((x, y, CATWALK_Z), (x, y, CATWALK_Z + 2.7), 0.16, 0.16, "Orange", bevel=0.03)
box(-55.2, -49.9, 26.6, 30.7, CATWALK_Z + 2.7, CATWALK_Z + 2.85, "Orange", 0.04)
for k in range(5):  # Ribs under its roof, and over it a gutter and a beacon.
    x = -54.4 + 0.97 * k
    box(x - 0.025, x + 0.025, 26.7, 30.6, CATWALK_Z + 2.64, CATWALK_Z + 2.71, "Orange", 0.008, col=False)
for y in (26.62, 30.68):
    box(-55.2, -49.9, y - 0.03, y + 0.03, CATWALK_Z + 2.66, CATWALK_Z + 2.88, "SteelDark", 0.01, col=False)
lathe((-50.3, 30.3, CATWALK_Z + 2.84), (0, 0, 1), [(0, 0.09), (0.05, 0.09), (0.06, 0.07), (0.18, 0.07), (0.22, 0.04)], "HullRed", 28, edges=(1,))
board = CATWALK_Z + 1.25  # On its back wall: the crane's controls, a chart and a lamp.
box(-53.6, -52.5, 30.36, 30.46, board - 0.3, board + 0.35, "SteelBare", 0.015, col=False)
for i in range(4):
    for j in range(2):
        lathe((-53.4 + 0.24 * i, 30.36, board + 0.18 - 0.2 * j), (0, -1, 0), [(0, 0.045), (0.01, 0.045), (0.012, 0.032), (0.035, 0.03)],
              ("HullRed", "Orange", "SteelTeal", "SteelDark")[(i + j) % 4], 20, edges=(1,))
sweep([(-53.05, 30.42, board + 0.35), (-53.05, 30.42, CATWALK_Z + 2.68)], 0.018, "SteelBare")
box(-52.1, -51.2, 30.42, 30.46, board - 0.15, board + 0.5, "HullWhite", 0.006, col=False)
for k in range(5):
    box(-52.02, -51.4 + 0.05 * (k % 3), 30.415, 30.425, board + 0.38 - 0.11 * k, board + 0.41 - 0.11 * k, "SteelDark", 0, col=False)

module("Workshop")
X0, X1, Y0, Y1 = -38.0, -14.0, -31.4, -20.0
box(X0, X1, Y0, Y1, ROOF_Z - 0.3, ROOF_Z, "Concrete", show=False)
for i in range(6):
    box(X0 + 4 * i, X0 + 4 * i + 4, Y0, Y1, ROOF_Z - 0.3, ROOF_Z, "Concrete", 0.018, col=False)
box(X0 - 0.15, X1 + 0.15, Y1 - 0.05, Y1 + 0.2, ROOF_Z - 0.35, ROOF_Z + 0.12, "Orange", 0.03, col=False)


def windowed(at, span, openings, along_x=True, height=ROOF_Z - 0.3):
    """A 0.35 m wall with openings: (start, end, sill, head)."""
    def block(a, b, out, z0, z1, slot, bevel, col=False, vary=True):
        if along_x:
            box(a, b, at - out, at + out, z0, z1, slot, bevel, col, vary=vary)
        else:
            box(at - out, at + out, a, b, z0, z1, slot, bevel, col, vary=vary)

    def piece(a, b, z0, z1):
        if b - a > 0.01 and z1 - z0 > 0.01:
            block(a, b, 0.175, z0, z1, "Plaster", 0, True, False)
    pos = span[0]
    for a, b, sill, head in openings:
        piece(pos, a, 0, height)
        piece(a, b, 0, sill)
        piece(a, b, head, height)
        for s in (a, b):
            block(s - 0.07, s + 0.07, 0.23, sill, head, "SteelTeal", 0.015)
        block(a - 0.07, b + 0.07, 0.23, head - 0.02, head + 0.08, "SteelTeal", 0.015)
        if sill:
            block(a - 0.12, b + 0.12, 0.27, sill - 0.07, sill + 0.01, "Concrete", 0.015)
        pos = b
    piece(pos, span[1], 0, height)
    block(span[0], span[1], 0.19, 0, 0.12, "ConcreteDark", 0.01) if not any(sill == 0 for _, _, sill, _ in openings) else None


windowed(Y1 - 0.175, (X0, X1), [(-36.5, -34, 1.0, 2.3), (-32.5, -30, 1.0, 2.3), (-27.4, -24.6, 0, 2.7), (-22, -19.5, 1.0, 2.3), (-18, -15.5, 1.0, 2.3)])
windowed(X0 + 0.175, (Y0, Y1), [(-28, -25.4, 0, 2.7)], along_x=False)
windowed(X1 - 0.175, (Y0, Y1), [(-28, -25.4, 0, 2.7)], along_x=False)
for x in (-32, -26, -20):  # Posts and roof beams inside.
    column(x, -25.8, 0, ROOF_Z - 0.6, 0.3)
    girder((x, -31.8, ROOF_Z - 0.45), (x, Y1 - 0.3, ROOF_Z - 0.45), 0.3, "SteelTeal", col=False)
    for y in (-31.83, Y1 - 0.36):  # Bolted to a plate on the wall at each end.
        s = 1 if y < -25 else -1
        box(x - 0.2, x + 0.2, y - 0.012, y + 0.012, ROOF_Z - 0.72, ROOF_Z - 0.3, "SteelDark", 0.004, col=False)
        for a in (-0.16, 0.16):
            for z in (ROOF_Z - 0.66, ROOF_Z - 0.36):
                bolt((x + a, y + s * 0.012, z), (0, s, 0), 0.016)
    box(x - 0.16, x + 0.16, -25.96, -25.64, ROOF_Z - 0.63, ROOF_Z - 0.6, "SteelDark", 0.004, col=False)
for x in (-34.5, -21.0):  # Workbenches: a thick top, drawers, a vice, and tools on a board behind.
    box(x, x + 3.4, -31.3, -30.3, 0.86, 0.95, "Wood", show=False)
    planks(along((x, -30.8, 0.905), (x + 3.4, -30.8, 0.905)), (3.4, 1.0, 0.09), "Wood", 5, 0.004, 0.008, 0.002)
    box(x + 0.1, x + 3.3, -31.2, -30.4, 0, 0.86, "SteelTeal", show=False)
    box(x + 0.1, x + 3.3, -31.2, -30.43, 0.08, 0.86, "SteelTeal", 0.01, col=False)
    box(x + 0.14, x + 3.26, -31.2, -30.48, 0, 0.09, "SteelDark", 0, col=False)
    for k in range(4):
        a = x + 0.13 + 0.79 * k
        for z0, z1 in ((0.11, 0.42), (0.44, 0.64), (0.66, 0.84)):
            box(a, a + 0.77, -30.44, -30.405, z0, z1, "SteelTeal", 0.008, col=False)
            sweep([(a + 0.24, -30.41, z1 - 0.06), (a + 0.25, -30.38, z1 - 0.06), (a + 0.52, -30.38, z1 - 0.06), (a + 0.53, -30.41, z1 - 0.06)], 0.007, "SteelBare")
    vice = Vector((x + 2.95, -30.45, 0.95))
    lathe(vice, (0, 0, 1), [(0, 0.09), (0.02, 0.09), (0.03, 0.06), (0.07, 0.06)], "SteelDark", 24)
    for dy, wide in ((-0.13, 0.12), (0.06, 0.05)):
        solid(Matrix.Translation(vice + Vector((0, dy, 0.13))), (0.17, wide, 0.13), "HullRed" if x < -30 else "SteelTeal", 0.012, col=False)
        solid(Matrix.Translation(vice + Vector((0, dy + (0.05 if dy < 0 else -0.02), 0.185))), (0.18, 0.02, 0.035), "SteelBare", 0.003, col=False)
    sweep([vice + Vector((0, -0.1, 0.1)), vice + Vector((0, 0.15, 0.1))], 0.016, "SteelBare")
    sweep([vice + Vector((-0.1, 0.14, 0.1)), vice + Vector((0.1, 0.14, 0.1))], 0.008, "SteelBare")
    for k in range(3):  # Toolboxes and tins.
        a = x + 0.3 + k * 0.75
        if k == 1:
            for d, tall in ((0, 0.19), (0.17, 0.19), (0.09, 0.13)):
                lathe((a + d, -31.05 + (0.18 if d == 0.09 else 0), 0.95), (0, 0, 1), [(0, 0.07), (0.006, 0.074), (0.012, 0.07), (tall - 0.012, 0.07), (tall - 0.006, 0.074), (tall, 0.07), (tall - 0.006, 0.062)],
                      "Orange" if d else "HullWhite", 28, edges=(5,))
        else:
            box(a, a + 0.5, -31.2, -30.95, 0.95, 1.15, "HullRed" if k else "SteelTeal", 0.015, col=False)
            box(a - 0.005, a + 0.505, -31.205, -30.945, 1.09, 1.19, "HullRed" if k else "SteelTeal", 0.02, col=False)
            sweep([(a + 0.15, -31.075, 1.18), (a + 0.16, -31.075, 1.225), (a + 0.34, -31.075, 1.225), (a + 0.35, -31.075, 1.18)], 0.01, "SteelBare")
            for d in (0.12, 0.38):
                box(a + d - 0.02, a + d + 0.02, -30.95, -30.935, 1.05, 1.13, "SteelBare", 0.003, col=False)
    box(x + 0.15, x + 2.6, -31.37, -31.33, 1.35, 2.35, "Wood", 0.006, col=False)
    for k in range(7):  # Spanners, by size, and hammers.
        a, size = x + 0.35 + 0.2 * k, 0.24 + 0.05 * k
        box(a - 0.011, a + 0.011, -31.33, -31.318, 2.2 - size, 2.2, "SteelBare", 0.003, col=False)
        for z in (2.2, 2.2 - size):
            sweep(arc((a, -31.322, z), (1, 0, 0), (0, 0, 1), 0.016 + 0.002 * k, 0, 340, 14), 0.009, "SteelBare", 8, closed=True)
    for a in (x + 1.95, x + 2.25):
        sweep([(a, -31.31, 1.72), (a, -31.31, 2.1)], 0.015, "Wood")
        box(a - 0.07, a + 0.07, -31.33, -31.285, 2.08, 2.13, "SteelDark", 0.012, col=False)
for x in (-29, -23, -17, -35):  # Strip lights: a housing with two tubes.
    box(x - 0.95, x + 0.95, -23.61, -23.39, ROOF_Z - 0.385, ROOF_Z - 0.32, "HullWhite", 0.012, col=False)
    for s in (-1, 1):
        sweep([(x - 0.88, -23.5 + s * 0.055, ROOF_Z - 0.4), (x + 0.88, -23.5 + s * 0.055, ROOF_Z - 0.4)], 0.019, "LampCool", 12)
        for e in (-0.905, 0.905):
            box(x + e - 0.02, x + e + 0.02, -23.5 + s * 0.055 - 0.022, -23.5 + s * 0.055 + 0.022, ROOF_Z - 0.425, ROOF_Z - 0.38, "SteelBare", 0.004, col=False)
sweep([(X0 + 0.2, -23.5, ROOF_Z - 0.315), (X1 - 0.2, -23.5, ROOF_Z - 0.315)], 0.013, "SteelBare")  # Their conduit.
for x0, x1, y0, y1 in ((-30, -27.5, -28, -25.6), (-20.5, -18.2, -24.8, -23)):  # Air handlers: cover on the roof.
    box(x0, x1, y0, y1, ROOF_Z, ROOF_Z + 1.3, "SteelDark", show=False)
    box(x0 + 0.03, x1 - 0.03, y0 + 0.03, y1 - 0.03, ROOF_Z + 0.08, ROOF_Z + 1.27, "Cladding", 0.02, col=False)
    box(x0, x1, y0, y1, ROOF_Z + 1.2, ROOF_Z + 1.3, "Cladding", 0.02, col=False)
    box(x0, x1, y0, y1, ROOF_Z, ROOF_Z + 0.1, "SteelDark", 0.012, col=False)
    for a in (x0, x1 - 0.06):
        for b in (y0, y1 - 0.06):
            box(a, a + 0.06, b, b + 0.06, ROOF_Z, ROOF_Z + 1.3, "Cladding", 0.01, col=False)
    for k in range(11):  # Louvres on both long sides.
        z = ROOF_Z + 0.2 + 0.09 * k
        for y, s in ((y0 + 0.02, -1), (y1 - 0.02, 1)):
            beam((x0 + 0.15, y, z), (x1 - 0.15, y, z), 0.045, 0.012, "SteelBare", 0.002, col=False)
    x, y = (x0 + x1) / 2, (y0 + y1) / 2
    lathe((x, y, ROOF_Z + 1.29), (0, 0, 1), [(0, 0.72), (0.02, 0.7), (0.19, 0.7), (0.21, 0.69), (0.21, 0.66), (0.03, 0.64)], "SteelTeal", 56, edges=(2, 3), caps=(False, False))
    lathe((x, y, ROOF_Z + 1.3), (0, 0, 1), [(0, 0.65), (0.01, 0.65)], "Rubber", 48, caps=(False, True))
    for k in range(5):  # Fan blades under a wire guard.
        turn = Matrix.Translation((x, y, ROOF_Z + 1.4)) @ Matrix.Rotation(math.radians(72 * k), 4, "Z")
        solid(turn @ Matrix.Translation((0.36, 0, 0)) @ Matrix.Rotation(math.radians(28), 4, "X"), (0.46, 0.2, 0.008), "SteelBare", 0.002, col=False)
    lathe((x, y, ROOF_Z + 1.32), (0, 0, 1), [(0, 0.13), (0.13, 0.13), (0.15, 0.1)], "SteelDark", 28)
    for r in (0.16, 0.28, 0.4, 0.52, 0.64):
        sweep(arc((x, y, ROOF_Z + 1.5), (1, 0, 0), (0, 1, 0), r, 0, 352.5, 47), 0.005, "SteelBare", 6, closed=True)
    for k in range(4):
        d = Vector((math.cos(math.radians(45 * k)), math.sin(math.radians(45 * k)), 0)) * 0.66
        sweep([Vector((x, y, ROOF_Z + 1.505)) - d, Vector((x, y, ROOF_Z + 1.505)) + d], 0.007, "SteelBare", 6)
for x0, x1, y0, y1 in ((X0 + 0.3, X1 - 0.3, Y1 - 0.62, Y1 - 0.5), (X1 - 0.62, X1 - 0.5, Y0 + 0.4, Y1 - 0.62)):  # On the roof: a painted edge,
    box(x0, x1, y0, y1, ROOF_Z - 0.01, ROOF_Z + 0.004, "HazardPaint", 0, col=False)
for i in range(16):  # rubber mats to walk on,
    box(X0 + 0.5 + 1.42 * i, X0 + 1.86 + 1.42 * i, -22.9, -21.7, ROOF_Z - 0.01, ROOF_Z + 0.012, "Rubber", 0.006, col=False)
box(-35.4, -34.2, -29.6, -28.4, ROOF_Z - 0.01, ROOF_Z + 0.05, "SteelDark", 0.012, col=False)  # a hatch,
box(-35.34, -34.26, -29.54, -28.46, ROOF_Z, ROOF_Z + 0.065, "SteelTeal", 0.015, col=False)
sweep([(-34.95, -28.6, ROOF_Z + 0.06), (-34.94, -28.6, ROOF_Z + 0.095), (-34.66, -28.6, ROOF_Z + 0.095), (-34.65, -28.6, ROOF_Z + 0.06)], 0.01, "SteelBare")
for a, b in (((-30, -26.8), (-31.6, -31.2)), ((-20.5, -23.9), (-22.4, -31.2))):  # and conduit to the air handlers.
    sweep([(*a, ROOF_Z + 0.03), (b[0] + 0.05, a[1], ROOF_Z + 0.03), (b[0], a[1] - 0.05, ROOF_Z + 0.03), (b[0], b[1], ROOF_Z + 0.03)], 0.022, "SteelBare")
for x in (-29.0, -15.2):  # Inside, on the front wall: an extinguisher under its sign, a switch and a notice.
    y = Y1 - 0.35
    lathe((x, y - 0.1, 0.75), (0, 0, 1), [(0, 0.06), (0.01, 0.075), (0.42, 0.075), (0.49, 0.045), (0.52, 0.025), (0.57, 0.025)], "HullRed", 28)
    sweep([(x, y - 0.1, 1.31), (x + 0.08, y - 0.1, 1.33)], 0.012, "SteelDark")
    sweep([(x, y - 0.1, 1.29), (x - 0.1, y - 0.1, 1.24), (x - 0.11, y - 0.1, 0.95)], 0.011, "Rubber")
    box(x - 0.09, x + 0.09, y - 0.03, y + 0.005, 0.98, 1.04, "SteelBare", 0.004, col=False)
    box(x - 0.13, x + 0.13, y - 0.008, y + 0.005, 1.6, 1.86, "HullRed", 0.003, col=False)
    box(x - 0.05, x + 0.05, y - 0.012, y, 1.65, 1.79, "Marking", 0.002, col=False)
box(-28.35, -28.2, Y1 - 0.39, Y1 - 0.345, 1.3, 1.5, "SteelBare", 0.01, col=False)
sweep([(-28.275, Y1 - 0.37, 1.5), (-28.275, Y1 - 0.37, ROOF_Z - 0.31)], 0.013, "SteelBare")
box(-24.1, -22.7, Y1 - 0.375, Y1 - 0.345, 1.25, 2.15, "Wood", 0.008, col=False)
for k, (a, z, wide, tall) in enumerate(((-24.0, 1.62, 0.3, 0.42), (-23.6, 1.38, 0.42, 0.62), (-23.1, 1.7, 0.3, 0.36), (-23.08, 1.32, 0.27, 0.3))):
    box(a, a + wide, Y1 - 0.379, Y1 - 0.37, z, z + tall, "HullWhite" if k % 2 else "Marking", 0, col=False)
ramp((-47, -13, QUAY_Z), (-47, -21, ROOF_Z), 3, "SteelDark", 0.2)  # Bridge from the quay.
box(-48.5, -38, -24, -21, ROOF_Z - 0.2, ROOF_Z, "SteelDark", show=False)
for i in range(4):
    box(-48.5 + 2.625 * i, -45.875 + 2.625 * i, -24, -21, ROOF_Z - 0.2, ROOF_Z, "SteelDark", 0.006, col=False)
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
box(-L / 2 + 0.07, L / 2 - 0.07, -W / 2 + 0.07, W / 2 - 0.07, 0.05, H - 0.05, "SteelTeal", 0, col=False, vary=False)
for sx in (-1, 1):
    for sy in (-1, 1):
        cx, cy = sx * (L / 2 - 0.08), sy * (W / 2 - 0.08)
        box(cx - 0.08, cx + 0.08, cy - 0.08, cy + 0.08, 0, H, "SteelTeal", 0.018, col=False)
        for z in (0.06, H - 0.06):  # Corner castings, with their slots.
            box(cx - 0.09, cx + 0.09, cy - 0.085, cy + 0.085, z - 0.06, z + 0.06, "SteelDark", 0.016, col=False)
            for way, at in (((sx, 0, 0), (cx + sx * 0.09, cy, z)), ((0, sy, 0), (cx, cy + sy * 0.085, z))):
                lathe(Vector(at) - Vector(way) * 0.004, way, [(0, 0.034), (0.006, 0.034), (0.008, 0.028), (0.005, 0.027)], "Rubber", 20)
for z in (0.08, H - 0.08):
    for s in (-1, 1):
        box(-L / 2 + 0.1, L / 2 - 0.1, s * (W / 2 - 0.05) - 0.05, s * (W / 2 - 0.05) + 0.05, z - 0.07, z + 0.07, "SteelTeal", 0.014, col=False)
        box(s * (L / 2 - 0.05) - 0.05, s * (L / 2 - 0.05) + 0.05, -W / 2 + 0.1, W / 2 - 0.1, z - 0.07, z + 0.07, "SteelTeal", 0.014, col=False)
for s in (-1, 1):  # Forklift pockets.
    for x in (-1.0, 1.0):
        box(x - 0.18, x + 0.18, s * (W / 2 - 0.02) - 0.022, s * (W / 2 - 0.02) + 0.022, 0.025, 0.135, "Rubber", 0.004, col=False)
corrugated((-L / 2 + 0.16, -W / 2 + 0.06, 0.15), (1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((L / 2 - 0.16, W / 2 - 0.06, 0.15), (-1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((-L / 2 + 0.06, W / 2 - 0.16, 0.15), (0, -1, 0), (0, 0, 1), W - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((-L / 2 + 0.1, -W / 2 + 0.1, H - 0.045), (1, 0, 0), (0, 1, 0), L - 0.2, W - 0.2, "SteelTeal", 0.42, 0.025, 0.008)
for s in (-1, 1):  # Doors with pressed panels, seals, hinges and locking bars.
    y0, y1 = min(s * 0.012, s * 1.06), max(s * 0.012, s * 1.06)
    box(L / 2 - 0.09, L / 2 - 0.03, y0, y1, 0.16, H - 0.16, "Rubber", 0.004, col=False)
    box(L / 2 - 0.08, L / 2 - 0.02, y0 + 0.018, y1 - 0.018, 0.178, H - 0.178, "SteelTeal", 0.01, col=False)
    for z0, z1 in ((0.26, 0.85), (0.93, 1.6), (1.68, H - 0.27)):
        box(L / 2 - 0.05, L / 2 - 0.006, y0 + 0.09, y1 - 0.09, z0, z1, "SteelTeal", 0.013, col=False)
    for z in (0.4, 1.0, 1.6, 2.2):
        box(L / 2 - 0.03, L / 2 + 0.012, s * 1.1 - 0.06, s * 1.1 + 0.06, z - 0.05, z + 0.05, "SteelTeal", 0.008, col=False)
        sweep([(L / 2 + 0.008, s * 1.09, z - 0.07), (L / 2 + 0.008, s * 1.09, z + 0.07)], 0.014, "SteelBare")
    for y in (0.3, 0.8):
        sweep([(L / 2 + 0.008, s * y, 0.12), (L / 2 + 0.008, s * y, H - 0.12)], 0.019, "SteelBare")
        for z in (0.19, 0.75, 1.75, H - 0.19):
            box(L / 2 - 0.015, L / 2 + 0.032, s * y - 0.045, s * y + 0.045, z - 0.025, z + 0.025, "SteelBare", 0.008, col=False)
        for z in (0.12, H - 0.12):
            box(L / 2 - 0.01, L / 2 + 0.03, s * y - 0.035, s * y + 0.035, z - 0.035, z + 0.035, "SteelDark", 0.01, col=False)
        sweep([(L / 2 + 0.022, s * y, 1.12), (L / 2 + 0.034, s * (y - 0.05), 1.115), (L / 2 + 0.034, s * (y - 0.24), 1.08)], 0.011, "SteelBare")
        box(L / 2 - 0.01, L / 2 + 0.036, s * (y - 0.2) - 0.03, s * (y - 0.2) + 0.03, 1.05, 1.13, "SteelBare", 0.008, col=False)
for line, z in (("DDKU", 2.16), ("417 062 5", 2.05), ("45G1", 1.94)):  # Between the bars.
    text(line, 0.085, facing((L / 2 - 0.005, 0.55, z), 180), "Marking", 0.002)

module("Crate")
box(-0.6, 0.6, -0.6, 0.6, 0, 1.2, "Wood", show=False)
box(-0.53, 0.53, -0.53, 0.53, 0.05, 1.15, "WoodDark", 0, col=False)
for turn in range(4):  # Each side: boards behind a frame with a brace, nailed on.
    side = Matrix.Rotation(math.radians(90 * turn), 4, "Z")
    planks(side @ Matrix.Translation((0, -0.545, 0.6)) @ Matrix.Rotation(math.radians(90), 4, "X"), (1.08, 1.06, 0.024), "Wood", 7, 0.007, 0.004, 0.003)
    for z in (0.07, 1.13):
        solid(side @ Matrix.Translation((0, -0.576, z)), (1.194 if turn % 2 else 1.15, 0.045, 0.135), "Wood", 0.008, col=False)
    for s in (-1, 1):
        solid(side @ Matrix.Translation((s * 0.53, -0.576, 0.6)) @ Matrix.Rotation(math.radians(90), 4, "Y"), (0.92, 0.045, 0.13), "Wood", 0.008, col=False)
        for z in (0.045, 0.1, 1.1, 1.155):
            for x in (0.49, 0.56):
                lathe(side @ Vector((s * x, -0.598, z)), side @ Vector((0, -1, 0)), [(0, 0.008), (0.003, 0.006)], "SteelBare", 8, caps=(False, True))
    beam(side @ Vector((-0.44, -0.572, 0.17)), side @ Vector((0.44, -0.572, 1.03)), 0.036, 0.12, "Wood", 0.007, col=False)
    for s in (-1, 1):  # Steel straps round the corners.
        for z in (0.33, 0.87):
            solid(side @ Matrix.Translation((s * 0.52, -0.599, z)), (0.16, 0.006, 0.05), "SteelBare", 0.002, col=False)
            for x in (0.46, 0.55):
                lathe(side @ Vector((s * x, -0.602, z)), side @ Vector((0, -1, 0)), [(0, 0.011), (0.004, 0.007)], "SteelDark", 10, caps=(False, True))
planks(Matrix.Translation((0, 0, 1.168)), (1.08, 1.06, 0.024), "Wood", 7, 0.007, 0.004, 0.003)
for turn in range(4):
    side = Matrix.Rotation(math.radians(90 * turn), 4, "Z")
    solid(side @ Matrix.Translation((0, -0.54, 1.182)), (1.19 if turn % 2 else 0.95, 0.12, 0.036), "Wood", 0.008, col=False)

module("PipeStack")  # Chest-high, with pipes you can see (and shoot) through.
for row, count in enumerate((5, 4, 3)):
    for i in range(count):
        y, z, slot = (i - (count - 1) / 2) * 0.62, 0.43 + row * 0.535, "HullRed" if (row + i) % 3 else "SteelDark"
        tube((-2.6, y, z), (2.6, y, z), 0.305, slot, 18, inner=0.265)
        for s in (-1, 1):  # Bare ends, ready to weld.
            lathe((s * 2.585, y, z), (-s, 0, 0), [(0, 0.3035), (0.002, 0.3065), (0.11, 0.3065), (0.111, 0.304)], "SteelBare", 40, caps=(False, False))
        t = current.rng.uniform(0.4, 2.7)
        seam = Vector((0, math.cos(t), math.sin(t))) * 0.305
        sweep([Vector((-2.45, y, z)) + seam, Vector((2.45, y, z)) + seam], 0.004, slot, 6)
for x in (-1.7, 1.7):
    box(x - 0.1, x + 0.1, -1.7, 1.7, 0, 0.13, "Wood", 0.014)
    for s in (-1, 1):
        beam((x, s * 1.62, 0), (x, s * 1.62, 0.9), 0.08, 0.08, "SteelDark", show=False)
        girder((x, s * 1.62, 0.02), (x, s * 1.62, 0.9), 0.09, "SteelBare", col=False)
        wedge = [(-0.08, 0), (0.09, 0), (-0.08, 0.13)]  # Chocks against the bottom row.
        extrude([(s * p, q + 0.13) for p, q in wedge], Matrix.Translation((x, s * 1.5, 0)), 0.16, "Wood", 0.006)

module("Spool")
for z in (0.0, 1.1):
    hidden(tube, (0, 0, z), (0, 0, z + 0.12), 0.95, "Wood", 28)
    for k in range(9):  # Boards cut to a circle, in two crossed layers.
        for layer in (0, 1):
            a, b = -0.95 + 1.9 * k / 9 + 0.003, -0.95 + 1.9 * (k + 1) / 9 - 0.003
            xs = [a + (b - a) * i / 6 for i in range(7)]
            rim = [(x, math.sqrt(max(0, 0.95 ** 2 - x * x))) for x in xs]
            shape = [(x, y) for x, y in rim if y > 0.02] + [(x, -y) for x, y in reversed(rim) if y > 0.02]
            lift = Matrix.Translation((0, 0, z + 0.03 + 0.06 * layer)) @ Matrix.Rotation(math.radians(90 * layer), 4, "Z") @ Matrix.Rotation(math.radians(-90), 4, "Y")
            extrude([(y, -x) for x, y in shape], lift, 0.058, "Wood", 0.005)
hidden(tube, (0, 0, 0.12), (0, 0, 1.1), 0.62, "SteelDark", 24)
lathe((0, 0, 0.1), (0, 0, 1), [(0, 0.585), (1.02, 0.585)], "WoodDark", 48, caps=(False, False))
turns, steps = 8.6, 44  # The cable, wound in a helix.
for first, last, slot in ((0.0, 3.6, "Orange"), (3.6, turns, "Rubber")):
    count = round((last - first) * steps)
    sweep([Vector((0.638 * math.cos(2 * math.pi * t), 0.638 * math.sin(2 * math.pi * t), 0.176 + 0.108 * t))
           for t in (first + (last - first) * i / count for i in range(count + 1))], 0.052, slot, 12)
for z, s in ((1.22, 1),):  # Hub plate and the tie rods' ends.
    lathe((0, 0, z), (0, 0, s), [(0, 0.17), (0.006, 0.17), (0.01, 0.165), (0.01, 0.06), (0.0, 0.058)], "SteelBare", 40, edges=(1,))
    lathe((0, 0, z), (0, 0, s), [(0, 0.058), (0.003, 0.058)], "Rubber", 24)
    for k in range(6):
        t = math.radians(60 * k)
        bolt((0.48 * math.cos(t), 0.48 * math.sin(t), z), (0, 0, s), 0.02)

module("Propeller")  # Landmark, propped on a cradle.
hub = Vector((0, 0, 1.75))
hidden(tube, hub + Vector((-0.55, 0, 0)), hub + Vector((0.45, 0, 0)), 0.42, "Bronze", 24)
hidden(tube, hub + Vector((0.45, 0, 0)), hub + Vector((0.85, 0, 0)), 0.26, "Bronze", 20)
lathe(hub + Vector((-0.55, 0, 0)), (1, 0, 0), [(0.03, 0.16), (0.0, 0.17), (0.0, 0.37), (0.02, 0.395), (0.2, 0.42), (0.55, 0.42), (0.85, 0.39), (0.98, 0.35), (1.0, 0.33), (1.0, 0.27), (1.02, 0.262),
                                               (1.2, 0.25), (1.31, 0.21), (1.38, 0.13), (1.4, 0.04)], "Bronze", 64, edges=(2, 7))
lathe(hub + Vector((-0.55, 0, 0)), (1, 0, 0), [(0.0, 0.162), (0.025, 0.162)], "Rubber", 40, caps=(False, True))
for k in range(8):
    t = math.radians(45 * k)
    bolt(hub + Vector((0.45, 0.305 * math.cos(t), 0.305 * math.sin(t))), (1, 0, 0), 0.02, "Bronze")


def blade(angle, rows, across, fine):
    """One blade as (verts, faces), closed. fine rounds the tip and thins the edges; the collision keeps the plain one."""
    verts = []
    for side in (1, -1):
        for i in range(rows):
            t = i / (rows - 1)
            r = 0.35 + 1.75 * t
            chord = 0.95 * math.sin(math.pi * min(1, 0.16 + 0.8 * t)) + 0.08
            if fine and t > 0.8:
                chord *= max(0.12, math.sqrt(max(0, 1 - ((t - 0.8) / 0.2) ** 2)))
            twist = math.radians(62 - 38 * t)
            thick = 0.07 * (1 - t) + 0.018
            for k in range(across):
                s = k / (across - 1) - 0.5
                c = chord * s
                shape = max(1 - (2 * s) ** 2, 0) ** 0.6 * 0.94 + 0.06 if fine else max(1 - (2 * c / 1.03) ** 2, 0.12)
                a = angle + c * math.sin(twist) / r
                verts.append(hub + Vector((c * math.cos(twist) + side * thick * shape, r * math.cos(a), r * math.sin(a))))
    n, faces = rows * across, []
    for i in range(rows - 1):
        for k in range(across - 1):
            q = (i * across + k, i * across + k + 1, (i + 1) * across + k + 1, (i + 1) * across + k)
            faces += [q, tuple(n + v for v in reversed(q))]
        for k, flip in ((0, 0), (across - 1, 1)):
            q = (i * across + k, (i + 1) * across + k, n + (i + 1) * across + k, n + i * across + k)
            faces.append(tuple(reversed(q)) if flip else q)
    faces.append(tuple([(rows - 1) * across + k for k in range(across)] + [n + rows * across - 1 - k for k in range(across)]))
    return verts, faces


for b in range(4):
    angle = math.radians(45 + 90 * b)
    emit(*blade(angle, 33, 17, True), "Bronze")
    collide(*blade(angle, 9, 6, False))
for s in (-0.42, 0.32):
    beam((s, -1.5, 0.12), (s, 1.5, 0.12), 0.24, 0.24, "Wood", 0.015)
    for side in (-1, 1):
        beam((s, side * 1.2, 0.2), (s, side * 0.3, 1.42), 0.18, 0.18, "Wood", 0.014)
        for d, z in ((1.13, 0.3), (1.02, 0.42)):
            for f in (-1, 1):
                bolt((s + f * 0.09, side * d, z), (f, 0, 0), 0.02)
for side in (-1, 1):  # Ties between the two trestles.
    beam((-0.42, side * 0.75, 0.81), (0.32, side * 0.75, 0.81), 0.05, 0.14, "Wood", 0.008, col=False)

module("Barrier")  # Chest-high concrete cover, cast in the usual road barrier's profile.
box(-1.6, 1.6, -0.17, 0.17, 0.01, 1.16, "Concrete", show=False)
box(-1.62, 1.62, -0.36, 0.36, 0, 0.12, "Concrete", show=False)
half = [(0.33, 0), (0.355, 0.02), (0.36, 0.09), (0.34, 0.13), (0.23, 0.33), (0.205, 0.42), (0.172, 1.09), (0.155, 1.14), (0.12, 1.16)]
profile = half + [(-y, z) for y, z in reversed(half)]
extrude(profile, Matrix.Identity(4), 3.22, "Concrete", 0.025)
paint = [(0.1807, 0.93), (0.1738, 1.09), (0.1565, 1.1415), (0.12, 1.1618)]
paint += [(-y, z) for y, z in reversed(paint)]
for x in (-1.2, -0.4, 0.4, 1.2):
    extrude(paint, Matrix.Translation((x, 0, 0)), 0.4, "HazardPaint")
for x in (-0.8, 0.8):  # Lifting loops, and the slots for a forklift.
    sweep([(x - 0.07, 0, 1.14)] + arc((x, 0, 1.175), (-1, 0, 0), (0, 0, 1), 0.06, 0, 180, 10) + [(x + 0.07, 0, 1.14)], 0.01, "SteelBare")
    box(x - 0.2, x + 0.2, -0.3615, 0.3615, -0.01, 0.085, "Rubber", 0, col=False)
for s in (-1, 1):  # The steel eyes that link one to the next.
    for z in (0.35, 0.85):
        sweep([(s * 1.59, -0.05, z)] + arc((s * 1.6, 0, z), (0, -1, 0), (s, 0, 0), 0.05, 0, 180, 8) + [(s * 1.59, 0.05, z)], 0.01, "SteelBare")

module("Lamp")  # High-bay lamp on a drop rod; its origin is the light.
sweep([(0, 0, 0.45), (0, 0, 2.6)], 0.016, "SteelDark")
lathe((0, 0, 0.0), (0, 0, 1), [(0, 0.5), (0.0, 0.51), (0.012, 0.515), (0.03, 0.5), (0.1, 0.44), (0.19, 0.33), (0.25, 0.22), (0.27, 0.16)], "SteelTeal", 56, caps=(False, False), edges=(1, 2))
lathe((0, 0, 0.0), (0, 0, 1), [(0, 0.5), (0.03, 0.485), (0.1, 0.425), (0.16, 0.34)], "HullWhite", 56, caps=(False, False))
lathe((0, 0, 0.26), (0, 0, 1), [(0, 0.16), (0.02, 0.165), (0.16, 0.15), (0.2, 0.1), (0.22, 0.03)], "SteelDark", 36, edges=(0,))
for k in range(12):  # Cooling fins.
    solid(Matrix.Translation((0, 0, 0.35)) @ Matrix.Rotation(math.radians(30 * k), 4, "Z") @ Matrix.Translation((0.165, 0, 0)), (0.05, 0.008, 0.13), "SteelDark", 0.002, col=False)
tube((0, 0, 0.06), (0, 0, 0.1), 0.42, "LampWarm", 20, col=False)

module("Crane")  # Bridge crane across the hall, on the wall rails.
for x in (-0.9, 0.9):
    girder((x, -HALF_Y + 1.1, 11.5), (x, HALF_Y - 1.1, 11.5), 1.1, "Orange", stiff=2)
    extrude(rail, along((x, -HALF_Y + 1.4, 12.05), (x, HALF_Y - 1.4, 12.05)), 2 * HALF_Y - 2.8, "SteelBare")
for s in (-1, 1):
    y = s * (HALF_Y - 1.1)
    box(-1.8, 1.8, y - 0.3, y + 0.3, 10.95, 11.4, "SteelDark", show=False)
    box(-1.8, 1.8, y - 0.26, y + 0.26, 11.12, 11.4, "SteelDark", 0.03, col=False)
    for x in (-1.35, 1.35):  # Wheels in the end trucks, and buffers.
        tube((x, y - 0.05, 11.2), (x, y + 0.05, 11.2), 0.15, "SteelBare", col=False)  # On the rail, between its bearings.
        for e in (-1, 1):
            lathe((x, y + e * 0.255, 11.24), (0, e, 0), [(0, 0.11), (0.03, 0.11), (0.05, 0.08), (0.06, 0.04)], "SteelBare", 28, edges=(1,))
        lathe((x / 1.35 * 1.8, y, 11.17), (x, 0, 0), [(0, 0.09), (0.05, 0.09), (0.06, 0.12), (0.14, 0.12), (0.17, 0.09)], "Rubber", 28)
box(-1.3, 1.3, -10.2, -7.6, 12.0, 12.9, "SteelTeal", show=False)
box(-1.3, 1.3, -10.2, -7.6, 12.14, 12.34, "SteelTeal", 0.03, col=False)  # The trolley: a frame with a motor and a drum of rope.
tube((-0.75, -8.9, 12.6), (0.55, -8.9, 12.6), 0.27, "SteelDark", col=False)
for i in range(22):
    sweep(arc((-0.62 + 0.05 * i, -8.9, 12.6), (0, 1, 0), (0, 0, 1), 0.28, 0, 350, 35), 0.02, "SteelBare", 6, closed=True)
for x in (-0.85, 0.62):
    box(x - 0.07, x + 0.07, -9.25, -8.55, 12.3, 12.9, "SteelTeal", 0.03, col=False)
lathe((0.69, -8.9, 12.6), (1, 0, 0), [(0, 0.2), (0.03, 0.23), (0.4, 0.23), (0.45, 0.19), (0.5, 0.18)], "Orange", edges=(0, 2))
for y in (-9.9, -7.9):
    for x in (-0.9, 0.9):
        tube((x - 0.05, y, 12.24), (x + 0.05, y, 12.24), 0.09, "SteelBare", col=False)
for x in (-0.2, 0.2):
    for y in (-8.96, -8.84):
        sweep([(x, y, 9.35), (x, y, 12.4)], 0.012, "SteelBare")
    hidden(tube, (x, -8.9, 9.6), (x, -8.9, 12.0), 0.025, "SteelDark", 6, 0.0, False)
box(-0.35, 0.35, -9.15, -8.65, 8.9, 9.6, "Orange", show=False)
for y in (-9.13, -8.67):  # The hook block: cheek plates round two sheaves.
    extrude(rounded(-0.35, 0.35, -0.35, 0.35, 0.16), Matrix.Translation((0, y, 9.25)) @ Matrix.Rotation(math.radians(90), 4, "Z"), 0.04, "HazardPaint", 0.008)
for x in (-0.2, 0.2):
    lathe((x, -9.09, 9.3), (0, 1, 0), [(0, 0.22), (0.06, 0.22), (0.12, 0.17), (0.26, 0.17), (0.32, 0.22), (0.38, 0.22)], "SteelDark", 40, edges=(0, 4))
    for y, s in ((-9.15, -1), (-8.65, 1)):
        bolt((x, y, 9.3), (0, s, 0), 0.035)
lathe((0, -8.9, 8.98), (0, 0, -1), [(0, 0.12), (0.1, 0.12), (0.12, 0.09), (0.2, 0.075), (0.24, 0.065)], "SteelBare", 32)
curl = [Vector((0, -8.9, 8.8)), Vector((0, -8.9, 8.73))] + arc((0, -8.9, 8.5), (0, 0, 1), (1, 0, 0), 0.2, 20, 285, 26)
sweep(curl, [0.05, 0.05] + [0.055 + 0.022 * math.sin(math.pi * min(1, i / 20)) - 0.035 * max(0, (i - 18) / 8) for i in range(27)], "SteelBare", 20)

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


def make_textures(size=2048):
    """Mask: R tone, G how readily this spot wears (the material picks how much of it has), B roughness. Normal: OpenGL (+Y up)."""
    rng = np.random.default_rng(17)
    images = {}

    def keep(kind, tone, wear, rough, height, strength):
        images[kind] = (save(f"T_Drydock_{kind}_Mask", np.stack([tone, wear, rough], -1)),
                        save(f"T_Drydock_{kind}_Normal", normal_map(height, strength * size / 1024)))

    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.1, 8), noise(rng, size, 0.3, 80)
    ridge = 1 - np.abs(2 * noise(rng, size, 1.9, 3) - 1)
    crack = step(0.991, 0.9995, ridge) * step(0.5, 0.62, noise(rng, size, 1.8, 2))
    pits = step(0.76, 0.86, noise(rng, size, 0.7, 60))  # Air bubbles from the casting.
    trowel = noise(rng, size, 1.5, 4)
    tone = 0.32 + 0.45 * broad + 0.16 * fine + 0.1 * grain - 0.35 * crack - 0.12 * pits
    wear = np.maximum(0.15 + 0.35 * noise(rng, size, 1.2, 10) + 0.2 * fine, crack)
    keep("Concrete", tone, wear, 0.35 + 0.35 * trowel + 0.2 * grain, 0.10 * grain + 0.12 * trowel - 0.5 * crack - 0.22 * pits, 2.0)

    # Paint over steel: nearly flat, with a fine orange peel, chips with crisp edges, and scratches.
    broad, fine, grain = noise(rng, size, 1.8, 2), noise(rng, size, 1.2, 6), noise(rng, size, 0.4, 100)
    chips = 0.5 * noise(rng, size, 1.45, 4) + 0.35 * noise(rng, size, 1.0, 18) + 0.15 * noise(rng, size, 0.8, 60)
    chips = np.clip((chips - chips.min()) / (chips.max() - chips.min()), 0, 1)
    scratches = np.zeros((size, size))
    for _ in range(170):
        x, y, angle, length = rng.random() * size, rng.random() * size, rng.normal(0, 0.5), rng.uniform(30, 260)
        i = np.arange(int(length))
        scratches[((y + i * math.sin(angle)) % size).astype(int), ((x + i * math.cos(angle)) % size).astype(int)] = rng.uniform(0.3, 1)
    tone = 0.40 + 0.22 * broad + 0.12 * fine + 0.05 * grain + 0.12 * scratches
    chipped = step(0.735, 0.755, chips)
    keep("Steel", tone, chips, 0.3 + 0.25 * fine + 0.3 * broad + 0.2 * scratches, 0.012 * grain + 0.05 * broad - 0.10 * chipped - 0.015 * scratches, 2.0)

    # Sawn timber, its grain along u: rings pulled out of true, pores, and knots the grain runs round.
    v, u = np.mgrid[0:size, 0:size] / size
    flow = 0.05 * (noise(rng, size, 2.2, 1) - 0.5)
    knots = np.zeros((size, size))
    for _ in range(9):
        ku, kv, r = rng.random(), rng.random(), rng.uniform(0.006, 0.014)
        dx, dy = (u - ku + 0.5) % 1 - 0.5, (v - kv + 0.5) % 1 - 0.5
        d = np.hypot(dx / 2.2, dy)
        knots = np.maximum(knots, np.exp(-(d / r) ** 2))
        flow += np.sign(dy) * 0.9 * r * np.exp(-(d / (2.6 * r)) ** 2)
    stretch = noise(rng, size, 1.0, 6)
    spectrum = np.fft.rfft2(rng.standard_normal((size, size)))  # Streaks: noise smeared along the grain.
    fu, fv = np.fft.rfftfreq(size)[None, :] * size, np.abs(np.fft.fftfreq(size)[:, None] * size)
    streaks = np.fft.irfft2(spectrum * np.exp(-(fu / 5) ** 2) * np.where(fv > 3, np.maximum(fv, 1) ** -0.45, 0), s=(size, size))
    streaks = np.clip(streaks / streaks.std() * 0.18 + 0.5, 0, 1)
    phase = (v + flow) * 34 + 1.6 * stretch
    rings = (phase % 1.0) ** 2.2 * step(1.0, 0.93, phase % 1.0)
    pores = step(0.72, 0.9, streaks)
    tone = 0.62 - 0.30 * rings - 0.22 * pores + 0.28 * (streaks - 0.5) - 0.45 * knots
    keep("Wood", tone, 0.15 + 0.4 * noise(rng, size, 1.2, 8) + 0.25 * streaks, 0.45 + 0.3 * streaks, -0.10 * rings - 0.16 * pores + 0.06 * streaks - 0.1 * knots, 2.2)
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
        scale.inputs["Scale"].default_value = 0.5 if texture == "Wood" else 0.25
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
        chip = nodes.new("ShaderNodeMath")
        chip.operation, chip.inputs[1].default_value = "GREATER_THAN", 0.75
        links.new(split.outputs[1], chip.inputs[0])
        links.new(chip.outputs[0], wear.inputs[0])
        links.new(next(s for s in wear.outputs if s.type == "RGBA"), shader.inputs["Base Color"])
        links.new(normal.outputs[0], bump.inputs["Color"])
        links.new(bump.outputs[0], shader.inputs["Normal"])
    return material


def smooth(mesh, totals, limit=50):
    """Shades across edges under limit degrees, weighted by area: round things look round, and chamfers turn flat sides softly."""
    count = len(mesh.loops)
    verts, normals, areas = np.empty(count, np.int32), np.empty(len(mesh.polygons) * 3, np.float32), np.empty(len(mesh.polygons), np.float32)
    mesh.loops.foreach_get("vertex_index", verts)
    mesh.polygons.foreach_get("normal", normals)
    mesh.polygons.foreach_get("area", areas)
    face = np.repeat(np.arange(len(totals)), totals)
    order = np.argsort(verts, kind="stable")
    v, n, a = verts[order], normals.reshape(-1, 3)[face[order]], areas[face[order]][:, None]
    total, close = n * a, math.cos(math.radians(limit))
    for shift in range(1, np.bincount(verts).max()):
        same = v[shift:] == v[:-shift]
        near = (same & ((n[shift:] * n[:-shift]).sum(1) > close))[:, None]
        total[:-shift] += n[shift:] * a[shift:] * near
        total[shift:] += n[:-shift] * a[:-shift] * near
    result = np.empty_like(total)
    result[order] = total / np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-12)
    mesh.polygons.foreach_set("use_smooth", np.ones(len(totals), dtype=bool))
    mesh.normals_split_custom_set(result.tolist())


def make_mesh(name, verts, faces, slots=None, materials=(), look=None):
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
    if look:
        layer = mesh.uv_layers.new(name="UVMap")
        layer.data.foreach_set("uv", np.array([c for face in look.uvs for uv in face for c in uv], dtype=np.float32))
        totals = np.array([len(f) for f in faces])
        color = np.ones((len(mesh.loops), 4), dtype=np.float32)  # Red: a worn edge. Green: the piece's own tone.
        color[:, 0], color[:, 1], color[:, 2] = np.repeat(look.edges, totals), np.repeat(look.tones, totals), 0
        mesh.color_attributes.new(name="Color", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", color.ravel())
        mesh.color_attributes.active_color_index = 0
        mesh.update()
        smooth(mesh, totals)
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
    meshes[name] = make_mesh(f"SM_Drydock_{name}", m.verts, m.faces, m.slots, materials, m)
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
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_active_scene=True, export_materials="EXPORT", export_vertex_color="ACTIVE",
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
