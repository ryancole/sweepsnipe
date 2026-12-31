"""Three basalt boulders, 1.8 to 4.6 m long, and the texture of the rock, which maps use too. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/basalt_boulders.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector, noise as mnoise

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import OUT, write
from rock_parts import value_noise

def make_textures():
    """Fine-grained and pitted, 3 m across, with faint bands along u and lichen in rosettes. Mask: R tone, G lichen, B roughness."""
    rng = np.random.default_rng(31)
    size = 2048
    broad, fine, grain = noise(rng, size, 1.7, 2), noise(rng, size, 1.15, 8), noise(rng, size, 0.45, 70)
    spectrum = np.fft.rfft2(rng.standard_normal((size, size)))
    fu, fv = np.fft.rfftfreq(size)[None, :] * size, np.abs(np.fft.fftfreq(size)[:, None] * size)
    bands = np.fft.irfft2(spectrum * np.exp(-(fu / 6) ** 2) * np.where((fv > 14) & (fv < 90), 1.0, 0), s=(size, size))
    bands = np.clip(bands / bands.std() * 0.18 + 0.5, 0, 1)
    pits = step(0.74, 0.86, noise(rng, size, 0.75, 45))
    crack = step(0.988, 0.9985, 1 - np.abs(2 * noise(rng, size, 1.75, 4) - 1)) * step(0.45, 0.6, noise(rng, size, 1.6, 3))
    spots = np.zeros((size, size), np.float32)
    v, u = np.mgrid[0:size, 0:size]
    for _ in range(420):  # Lichen: rough discs, some of them hollow.
        cu, cv, r = rng.integers(0, size, 2).tolist() + [rng.uniform(8, 46)]
        w = np.arange(-60, 60)
        at = np.ix_((cv + w) % size, (cu + w) % size)
        d = np.hypot(*np.meshgrid(w, w)) / r + 0.9 * (fine[at] - 0.5) * 2
        disc = step(1.0, 0.86, d) * (step(0.25, 0.7, d) if r > 24 else 1)
        spots[at] = np.maximum(spots[at], disc * rng.uniform(0.5, 1.0))
    spots *= step(0.40, 0.58, noise(rng, size, 1.7, 2))
    mask = np.stack([0.30 + 0.30 * broad + 0.22 * fine + 0.07 * (bands - 0.5) + 0.14 * grain - 0.35 * crack - 0.15 * pits, spots, 0.45 + 0.3 * fine + 0.2 * grain], -1)
    bumps = normal_map(0.30 * fine + 0.05 * bands + 0.07 * grain - 0.35 * crack - 0.12 * pits + 0.05 * spots, 5.2)
    os.makedirs(OUT, exist_ok=True)
    save(OUT, "T_Prop_Basalt_Mask", mask)
    save(OUT, "T_Prop_Basalt_Normal", bumps)


def boulder(name, seed, size):
    module(name)

    def surface(p):
        cell = mnoise.voronoi(p * 1.1 + Vector((seed * 7, 0, 0)))[0]
        k = 0.78 + 0.32 * (cell[1] - cell[0]) + 0.12 * mnoise.noise(p * 2.3 + Vector((0, seed * 5, 0)))
        return Vector((p.x * size[0] * k, p.y * size[1] * k, p.z * size[2] * k))

    lift = Vector((0, 0, size[2] * 0.35))
    shapes = []
    for detail in (4, 6):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=detail, radius=1)
        ico = bpy.context.object
        shapes.append(([v.co.normalized() for v in ico.data.vertices], [tuple(f.vertices) for f in ico.data.polygons]))
        bpy.data.objects.remove(ico)
    collide([surface(p) + lift for p in shapes[0][0]], shapes[0][1])
    ways, faces = shapes[1]  # What's drawn is broken a little into that.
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
    emit(verts, faces, "Basalt")
    write(name)


make_textures()
boulder("BasaltA", 1, (1.5, 1.2, 1.15))
boulder("BasaltB", 2, (2.3, 1.7, 1.7))
boulder("BasaltC", 3, (0.9, 1.0, 0.75))
