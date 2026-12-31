"""Rock for the scripts that model maps: cliffs of tilted, broken beds, and loose stones. See create_spillway.py."""

import math

import bpy
import numpy as np
from mathutils import Vector, noise as mnoise


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def value_noise(x, y, size, seed):
    """Smooth noise, about -1..1, with features about size across."""
    rng = np.random.default_rng(seed)
    table = rng.uniform(-1, 1, (256, 256))
    x, y = x / size, y / size
    i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    u, v = x - i, y - j
    u, v = u * u * u * (u * (u * 6 - 15) + 10), v * v * v * (v * (v * 6 - 15) + 10)
    at = lambda a, b: table[(i + a) & 255, (j + b) & 255]
    return (at(0, 0) * (1 - u) + at(1, 0) * u) * (1 - v) + (at(0, 1) * (1 - u) + at(1, 1) * u) * v


def blur(field, cells):
    """Gaussian blur of a grid, with its edges held."""
    if cells < 0.3:
        return field
    reach = int(math.ceil(cells * 3))
    kernel = np.exp(-0.5 * (np.arange(-reach, reach + 1) / cells) ** 2)
    kernel /= kernel.sum()
    for axis in (0, 1):
        padded = np.pad(field, [(reach, reach) if k == axis else (0, 0) for k in (0, 1)], mode="edge")
        total = np.zeros_like(field)
        for k, w in enumerate(kernel):
            total += w * (padded[k:k + field.shape[0]] if axis == 0 else padded[:, k:k + field.shape[1]])
        field = total
    return field


def sample(field, i, j):
    """A grid read between its points."""
    i, j = np.clip(i, 0, field.shape[0] - 1.001), np.clip(j, 0, field.shape[1] - 1.001)
    a, b = i.astype(np.int64), j.astype(np.int64)
    u, v = i - a, j - b
    return (field[a, b] * (1 - u) + field[a + 1, b] * u) * (1 - v) + (field[a, b + 1] * (1 - u) + field[a + 1, b + 1] * u) * v


def beds(y, b, thick, wide, setback, rng):
    """How far rock stands out where beds of it lie on each other, split into blocks. y runs along the cliff and b up through the
    beds. thick and wide: ranges for a bed's height and a block's width. setback: how far the cliff leans back per metre up, all of
    which happens on the ledges. Returns the distance and a tone per block."""
    low, high = float(b.min()) - 1, float(b.max()) + 1
    edges = [low]
    while edges[-1] < high:
        edges.append(edges[-1] + thick[0] * (thick[1] / thick[0]) ** rng.random())
    edges = np.array(edges)
    k = np.clip(np.searchsorted(edges, b, side="right") - 1, 0, len(edges) - 2)
    height = (edges[1:] - edges[:-1])[k]
    t = (b - edges[k]) / height
    out = np.empty_like(y)
    # A steep face, then a ledge that takes up the lean. The foot of each bed is undercut.
    hard = rng.uniform(0.25, 1.05, len(edges))[k]
    rise = np.where(t < 0.8, 0.12 * t / 0.8, 0.12 + 0.88 * ease(0.8, 1.0, t))
    tone = np.empty_like(y)
    left, right = float(y.min()) - 10, float(y.max()) + 10
    for bed in np.unique(k):
        here = k == bed
        part = (t[here] - 0.5) * height[here]
        at = y[here] + rng.uniform(-0.45, 0.45) * part  # Its joints lean, all one way.
        joints = [left + rng.uniform(0, wide[1])]
        while joints[-1] < right:
            joints.append(joints[-1] + wide[0] * (wide[1] / wide[0]) ** rng.random())
        joints = np.array(joints)
        j = np.clip(np.searchsorted(joints, at, side="right") - 1, 0, len(joints) - 2)
        width = (joints[1:] - joints[:-1])[j]
        u = (at - joints[j]) / width
        count = len(joints)
        size = (thick[0] + thick[1]) / 2
        # Some joints never opened: the blocks beside them are one. And a ledge comes and goes along its bed.
        closed = rng.random(count + 1) < 0.35
        shift = rng.uniform(-0.17, 0.17, count)
        for n in range(1, count):
            if closed[n]:
                shift[n] = shift[n - 1]
        shift = shift[j] * size
        strength = hard[here] * np.clip(0.75 + 1.1 * value_noise(at, at * 0 + bed * 3.7, 4.5 * size, 77), 0.1, 1.4)
        out[here] = -setback * height[here] * (rise[here] - t[here]) * strength - 0.07 * height[here] * strength * np.exp(-t[here] * 7)
        yaw = rng.uniform(-0.22, 0.22, count)[j] * (u - 0.5) * width
        pitch = rng.uniform(-0.16, 0.16, count)[j] * part
        left_side = u < 0.5
        near = np.minimum(u, 1 - u) * width
        gap = (np.where(closed, 0.01, rng.uniform(0.03, 0.17, count + 1)))[np.where(left_side, j, j + 1)] * size
        out[here] += shift + yaw + pitch - gap * np.exp(-(near / (0.045 * size)) ** 2)
        tone[here] = rng.random(count)[j]
    return out, tone


def stone(size, rng, cuts=9, detail=3, bumps=0.04):
    """A broken stone about the origin: (verts, triangles). size: its half-extents. Its flat sides are cuts through a ball."""
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=detail, radius=1)
    ball = bpy.context.object
    ways = np.array([v.co[:] for v in ball.data.vertices])
    faces = [tuple(f.vertices) for f in ball.data.polygons]
    bpy.data.objects.remove(ball)
    ways /= np.linalg.norm(ways, axis=1, keepdims=True)
    reach = np.ones(len(ways))
    for _ in range(cuts):
        n = rng.normal(size=3)
        n /= np.linalg.norm(n)
        facing = ways @ n
        reach = np.minimum(reach, np.where(facing > 0.05, rng.uniform(0.62, 0.9) / np.maximum(facing, 0.05), 9))
    offset = rng.uniform(0, 99)
    reach *= 1 + bumps * value_noise(ways[:, 0] + ways[:, 2] * 0.7 + offset, ways[:, 1] - ways[:, 2] * 0.7 + offset, 0.35, int(rng.integers(1 << 30)))
    return [Vector(p) for p in ways * reach[:, None] * np.array(size)], faces


def boulder(seed, size, shift=(0, 0), pull=(0, 0)):
    """A big stone about as large as size, its half-extents: ((verts, faces) to collide with, (verts, faces) to draw), the second broken
    a little into the first. shift and pull move it through the noise: y of the cells and x of the dents."""
    def surface(p):
        cell = mnoise.voronoi(p * 1.1 + Vector((seed * 7, shift[0], shift[1])))[0]
        k = 0.78 + 0.32 * (cell[1] - cell[0]) + 0.12 * mnoise.noise(p * 2.3 + Vector((pull[0], seed * 5, pull[1])))
        return Vector((p.x * size[0] * k, p.y * size[1] * k, p.z * size[2] * k))

    lift = Vector((0, 0, size[2] * 0.35))
    shapes = []
    for detail in (4, 6):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=detail, radius=1)
        ico = bpy.context.object
        shapes.append(([v.co.normalized() for v in ico.data.vertices], [tuple(f.vertices) for f in ico.data.polygons]))
        bpy.data.objects.remove(ico)
    ways, faces = shapes[1]
    rock = [surface(p) for p in ways]
    rng = np.random.default_rng(seed + 40)
    cuts = []
    for _ in range(38):
        n = Vector(rng.normal(size=3)).normalized()
        cuts.append((n, max(q.dot(n) for q in rock) * rng.uniform(0.84, 0.97)))
    verts = []
    for p, q in zip(ways, rock):
        k = max(0.86, min([1.0] + [reach / q.dot(n) for n, reach in cuts if q.dot(n) > 0.05]))
        verts.append(q * (k - 0.01 + 0.012 * mnoise.noise(p * 7) + 0.006 * mnoise.noise(p * 19)) + lift)
    return ([surface(p) + lift for p in shapes[0][0]], shapes[0][1]), (verts, faces)


def basalt_column(rng, size, bottom, top, tilt=(0,) * 6, lean=(0.0, 0.0), rough=0.07, joints=(0.8, 3.2)):
    """The rings of a six-sided column about the origin, for map_parts.loft, and which gaps between them are worn edges. It keeps
    within a hexagon of this size. tilt: how far each corner of its top is above top. It's cracked across, and no two sides match."""
    corners = [1 - rng.uniform(0, rough) for _ in range(6)]
    cuts = [bottom]
    while cuts[-1] < top - joints[0] * 1.4:
        cuts.append(min(cuts[-1] + rng.uniform(*joints), top))
    if cuts[-1] < top:
        cuts.append(top)
    cuts[-1] = top

    def ring(z, inset, grow, turn, last=False):
        t = (z - bottom) / (top - bottom)
        points = []
        for k in range(6):
            a = math.pi / 3 * k + turn
            r = size * corners[k] * grow - inset
            points.append(Vector((math.sin(a) * r + lean[0] * t, math.cos(a) * r + lean[1] * t, z + (tilt[k] if last else 0))))
        return points

    rings, worn = [], set()
    chip = min(0.02, size * 0.035)
    for n, (a, b) in enumerate(zip(cuts, cuts[1:])):
        grow, turn, final = 1 - rng.uniform(0, 0.03), rng.uniform(-0.02, 0.02), n == len(cuts) - 2
        start = len(rings)
        rings += [ring(a, chip * 0.8, grow, turn), ring(a + chip, 0, grow, turn), ring(b - chip * (2 if final else 1), 0, grow, turn, final),
                  ring(b, chip * (2.6 if final else 0.8), grow, turn, final)]
        worn |= {start, start + 2}
    return rings, worn
