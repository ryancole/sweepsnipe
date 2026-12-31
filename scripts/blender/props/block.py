"""A concrete block with sloped sides, 3 m long and chest-high. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/block.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Block")  # A concrete barrier: a foot, sloped sides, slots for a fork and loops to lift it by.
bottom, top = [(-1.5, -0.55, -0.2), (1.5, -0.55, -0.2), (1.5, 0.55, -0.2), (-1.5, 0.55, -0.2)], [(-1.4, -0.35, 1.1), (1.4, -0.35, 1.1), (1.4, 0.35, 1.1), (-1.4, 0.35, 1.1)]
block(bottom, top, "MossyConcrete", show=False)
level = lambda z: [Vector(p).lerp(Vector(q), (z + 0.2) / 1.3) for p, q in zip(bottom, top)]
block(level(-0.2), level(0.16), "MossyConcreteDark", 0.03, col=False)
grow = lambda ring, k: [Vector((p.x * (1 - k / 1.45), p.y * (1 - k / 0.45), p.z)) for p in ring]
block(grow(level(0.15), 0.02), grow(level(1.1), 0.02), "MossyConcrete", 0.045, col=False)
for x in (-0.6, 0.6):
    for s in (-1, 1):
        box(x - 0.17, x + 0.17, *sorted((s * 0.4, s * 0.548)), -0.02, 0.105, "Black", 0, col=False)
    sweep([(x - 0.09, 0, 1.06)] + arc((x, 0, 1.1), (1, 0, 0), (0, 0, 1), 0.07, 180, 0, 10) + [(x + 0.09, 0, 1.06)], 0.013, "SteelDark")
for x in (-1.0, 0.0, 1.0):  # Joints from the mould.
    for s in (-1, 1):
        beam((x, s * 0.472, 0.2), (x, s * 0.346, 1.02), 0.03, 0.014, "MossyConcrete", 0.005, col=False)

write("Block")
