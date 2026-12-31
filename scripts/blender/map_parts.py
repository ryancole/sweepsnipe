"""Shapes, textures and meshes shared by the scripts that model maps (create_spillway.py).

Call module(name) and then the shapes: each adds what's drawn to that module, with UVs in metres, worn edges and a tone of its
own, and most add a plain version for collision too. SLOTS must hold the names of the map's surfaces first.
"""

import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector

SLOTS = []
UP = Vector((0, 0, 1))
modules = {}
current = None


class Module:
    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.slots = [], [], []
        self.uvs, self.edges, self.tones = [], [], []  # Per face: its corners' UVs, how worn (0..1) and the piece's own tone.
        self.cverts, self.cfaces = [], []
        self.pieces = []  # Per emit: its first vertex, how many it has and its slot. For checks.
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
    current.pieces.append((base, len(verts), slot if isinstance(slot, str) else slot[0]))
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


def loft(rings, slot, caps=(True, True), edges=(), slots=None, strips=(), closed=False, turned=False):
    """Joins closed rings of points into a surface, whichever way round they are. edges: the gaps between rings that are worn.
    strips: the sides round each ring that are. slots: a slot per gap, in place of slot. closed: the last ring joins the first.
    turned: the texture runs along the rings rather than from one to the next."""
    n, count = len(rings[0]), len(rings)
    verts = [Vector(p) for ring in rings for p in ring]
    around = [0.0]
    widest = max(rings, key=lambda ring: sum((Vector(ring[i]) - Vector(ring[i - 1])).length for i in range(n)))
    for i in range(n):
        around.append(around[-1] + (Vector(widest[(i + 1) % n]) - Vector(widest[i])).length)
    down = [0.0]
    for a, b in zip(rings, rings[1:] + rings[:1] if closed else rings[1:]):
        down.append(down[-1] + max((Vector(q) - Vector(p)).length for p, q in zip(a, b)))
    faces, uvs, worn, names = [], [], [], []
    for r in range(count if closed else count - 1):
        for i in range(n):
            j, q = (i + 1) % n, (r + 1) % count
            faces.append((r * n + i, r * n + j, q * n + j, q * n + i))
            uvs.append([(down[r], around[i]), (down[r], around[i + 1]), (down[r + 1], around[i + 1]), (down[r + 1], around[i])])
            worn.append(1 if r in edges or i in strips else 0)
            names.append(slots[r] if slots else slot)
    for wanted, r, turn in ((caps[0], 0, True), (caps[1], count - 1, False)):
        if wanted:
            f = tuple(range(r * n, r * n + n))
            f = tuple(reversed(f)) if turn else f
            faces.append(f)
            uvs.append(planar([verts[i] for i in f]))
            worn.append(0)
            names.append((slots[0] if turn else slots[-1]) if slots else slot)
    if turned:
        uvs = [[(v, u) for u, v in face] for face in uvs]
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


def planks(matrix, size, slot, count, gap=0.008, bevel=0.006, uneven=0.004):
    """Boards along the matrix's x, side by side in its y. No collision."""
    pitch = size[1] / count
    for i in range(count):
        at = Matrix.Translation((current.rng.uniform(-uneven, uneven), -size[1] / 2 + pitch * (i + 0.5), current.rng.uniform(-uneven, 0)))
        solid(matrix @ at, (size[0], pitch - gap, size[2]), slot, bevel, col=False)


def block(bottom, top, slot, bevel=0.02, col=True, show=True):
    """Any six-sided block with chamfered edges: four corners below and the four above them, anticlockwise from above."""
    low, high = [Vector(v) for v in bottom], [Vector(v) for v in top]
    if show:
        size = (((low[1] - low[0]).length + (high[2] - high[3]).length) / 2, ((low[3] - low[0]).length + (high[2] - high[1]).length) / 2,
                sum((b - a).length for a, b in zip(low, high)) / 4)
        verts, faces = box_mesh(size, bevel)
        moved = []
        for v in verts:
            x, y, z = (v[i] / size[i] + 0.5 for i in range(3))
            a, b = (q[0].lerp(q[1], x).lerp(q[3].lerp(q[2], x), y) for q in (low, high))
            moved.append(a.lerp(b, z))
        emit(moved, faces, slot, box_uvs(size, verts, faces), [0 if i < 18 and i % 6 < 2 else 1 for i in range(26)] if len(faces) == 26 else None)
    if col:
        collide(low + high, HEX)


def chamfered(a0, a1, b0, b1, bevel):
    """A rectangle with its corners cut, as a profile. Its odd sides are the cuts."""
    b = min(bevel, (a1 - a0) * 0.45, (b1 - b0) * 0.45)
    return [(a0 + b, b0), (a1 - b, b0), (a1, b0 + b), (a1, b1 - b), (a1 - b, b1), (a0 + b, b1), (a0, b1 - b), (a0, b0 + b)]


def curved(centre, r0, r1, a0, a1, z0, z1, slot, bevel=0.02, step=2.0):
    """A curved wall or slab between two radii and two angles (degrees), chamfered all round. No collision."""
    whole = a1 - a0 >= 359.9
    n = max(2, round((a1 - a0) / step))
    inset = min(bevel, 0.02)

    def ring(a, d):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        return [Vector((centre[0] + r * c, centre[1] + r * s, z)) for r, z in chamfered(r0 + d, r1 - d, z0 + d, z1 - d, bevel)]

    if whole:
        loft([ring(a0 + 360 * i / n, 0) for i in range(n)], slot, (False, False), strips=(1, 3, 5, 7), closed=True)
    else:
        lip = math.degrees(inset / r1)
        angles = [a0 + lip + (a1 - a0 - 2 * lip) * i / n for i in range(n + 1)]
        loft([ring(a0, inset)] + [ring(a, 0) for a in angles] + [ring(a1, inset)], slot, edges=(0, n + 1), strips=(1, 3, 5, 7))


def ribbon(points, o0, o1, z0, z1, slot, bevel=0.02, ends=None):
    """A slab along a line of points in the plane, from o0 to o1 to its left. ends: the directions at its ends, where the line
    goes on. No collision."""
    rings, n = [], len(points)
    for i, p in enumerate(points):
        d = ends[0] if ends and i == 0 else ends[1] if ends and i == n - 1 else points[min(i + 1, n - 1)] - points[max(i - 1, 0)]
        d = Vector((d.x, d.y, 0)).normalized()
        left = Vector((-d.y, d.x, 0))
        for shift, inset in (((0, 0.012), (0.012, 0)) if i == 0 else ((-0.012, 0), (0, 0.012)) if i == n - 1 else ((0, 0),)):
            rings.append([p + d * shift + left * o + Vector((0, 0, z)) for o, z in chamfered(o0 + inset, o1 - inset, z0 + inset, z1 - inset, bevel)])
    loft(rings, slot, edges=(0, len(rings) - 2), strips=(1, 3, 5, 7))


def rot(degrees, at=(0, 0, 0)):
    return Matrix.Translation(at) @ Matrix.Rotation(math.radians(degrees), 4, "Z")


def polar(r, a, centre=(0.0, 0.0), z=0.0):
    return Vector((centre[0] + r * math.cos(math.radians(a)), centre[1] + r * math.sin(math.radians(a)), z))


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


def bend(a, corner, b, radius, steps=8):
    """Points that go from a round a corner to b."""
    a, corner, b = Vector(a), Vector(corner), Vector(b)
    p, q = corner + (a - corner).normalized() * radius, corner + (b - corner).normalized() * radius
    return [a] + [p.lerp(corner, t).lerp(corner.lerp(q, t), t) for t in (i / steps for i in range(steps + 1))] + [b]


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


def pours(centre, r0, r1, a0, a1, z0, z1, slot, count, bevel=0.02, step=2.0):
    """A curved slab drawn as separate pours."""
    for i in range(count):
        curved(centre, r0, r1, a0 + (a1 - a0) * i / count, a0 + (a1 - a0) * (i + 1) / count, z0, z1, slot, bevel, step)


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


def surround(at, half, a, b, sill, head, along_x, slot="Iron"):
    """A steel frame round an opening in a wall, a concrete lintel over it and, for a window, a sill. No collision."""
    def piece(p, q, out, z0, z1, name, bevel=0.012):
        box(*((p, q, at - out, at + out) if along_x else (at - out, at + out, p, q)), z0, z1, name, bevel, col=False)

    for s, t in ((a, 1), (b, -1)):
        piece(*sorted((s - 0.01 * t, s + 0.05 * t)), half + 0.02, sill if sill else 0.005, head - 0.002, slot)
    piece(a, b, half + 0.02, head - 0.05, head + 0.01, slot)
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


def bulkhead(at, way):
    """A caged lamp on a wall or ceiling, facing way."""
    way = Vector(way).normalized()
    lathe(at, way, [(0, 0.15), (0.03, 0.15), (0.045, 0.135), (0.06, 0.125)], "SteelDark", 24)
    lathe(Vector(at) + way * 0.055, way, [(0, 0.11), (0.03, 0.105), (0.06, 0.08), (0.075, 0.04), (0.078, 0.002)], "LampWarm", 24, caps=(False, False))
    _, u, v = frame(way)
    for w in (u, v):
        sweep([Vector(at) + w * 0.125 + way * 0.05, Vector(at) + w * 0.12 + way * 0.1, Vector(at) + w * 0.06 + way * 0.15,
               Vector(at) - w * 0.06 + way * 0.15, Vector(at) - w * 0.12 + way * 0.1, Vector(at) - w * 0.125 + way * 0.05], 0.007, "SteelBare")


def pendant(at, top, slot="Iron"):
    """A shaded lamp hung from a ceiling at top, over a light at at."""
    at = Vector(at)
    lathe(Vector((at.x, at.y, top)), (0, 0, -1), [(0, 0.07), (0.03, 0.07), (0.04, 0.02)], "SteelDark", 20)
    bar([Vector((at.x, at.y, top)), at + UP * 0.36], 0.012, "SteelDark")
    lathe(at + UP * 0.38, (0, 0, -1), [(0, 0.05), (0.1, 0.06), (0.13, 0.1), (0.2, 0.22), (0.24, 0.25), (0.25, 0.245), (0.2, 0.2), (0.14, 0.09)], slot, 32, caps=(True, True))
    lathe(at + UP * 0.25, (0, 0, -1), [(0, 0.045), (0.05, 0.06), (0.1, 0.05), (0.125, 0.02)], "LampWarm", 20)


def tread(low, high, width, slot, thickness, pitch=0.32):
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
        grooves(matrix @ Matrix.Translation((0, 0, thickness / 2)), length - 0.5, width - 0.5, pitch, slot)
        for end in (-1, 1):
            solid(matrix @ Matrix.Translation((end * (length / 2 - 0.1), 0, thickness / 2 - 0.013)), (0.18, width - 0.06, 0.04), "SteelDark", 0.006, col=False)
    return matrix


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


def grooves(matrix, length, width, pitch=0.32, slot="Concrete"):
    """Low ridges across a slope, for grip. The matrix is at the middle of its face, x downhill and z out of it. No collision."""
    count = int((length - 0.3) / pitch)
    for i in range(count):
        solid(matrix @ Matrix.Translation(((i - (count - 1) / 2) * pitch, 0, 0)), (pitch * 0.55, width, 0.03), slot, 0.012, col=False, vary=False)


def facing(position, yaw):
    """A matrix for upright text that is read by someone looking along yaw (degrees)."""
    return Matrix.Translation(position) @ Matrix.Rotation(math.radians(yaw - 90), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X")


def hidden(shape, *args):
    """A shape's collision without its looks, which something finer has."""
    kept = [list(k) for k in (current.verts, current.faces, current.slots, current.uvs, current.edges, current.tones)]
    shape(*args)
    current.verts, current.faces, current.slots, current.uvs, current.edges, current.tones = kept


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


def save(folder, name, rgb):
    size = rgb.shape[0]
    image = bpy.data.images.get(name) or bpy.data.images.new(name, size, size)
    image.colorspace_settings.name = "Non-Color"
    pixels = np.ones((size, size, 4), dtype=np.float32)
    pixels[..., :3] = np.clip(rgb, 0, 1)
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = os.path.join(folder, f"{name}.png")
    image.file_format = "PNG"
    image.save()
    return image


def normal_map(height, strength):
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    n = np.stack([-dx, -dy, np.ones_like(height)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5


# ---------------------------------------------------------------- Meshes
def corner_normals(mesh, totals, limit=50):
    """A normal per face corner, shaded across edges under limit degrees and weighted by area: round things look round, and
    chamfers turn flat sides softly."""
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
    return result


def shade(mesh, normals):
    mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), dtype=bool))
    mesh.normals_split_custom_set(normals.tolist())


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
        shade(mesh, corner_normals(mesh, totals))
    mesh.update()
    return mesh


def export(path, items):
    """Each mesh once, at the origin. For headless Blender: it exports the scene."""
    objects = [bpy.data.objects.new(mesh.name, mesh) for mesh in items]
    for obj in objects:
        bpy.context.scene.collection.objects.link(obj)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_materials="EXPORT", export_vertex_color="ACTIVE", export_image_format="NONE",
                              export_animations=False, export_cameras=False, export_lights=False)
    for obj in objects:
        bpy.data.objects.remove(obj)
