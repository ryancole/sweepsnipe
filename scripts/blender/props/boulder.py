"""A mossy boulder, about 3.6 m long. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/boulder.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write
from rock_parts import stone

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

write("Boulder")
