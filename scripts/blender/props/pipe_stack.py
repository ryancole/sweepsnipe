"""A chest-high stack of twelve pipes, 5.2 m long. One can see and shoot through them. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/pipe_stack.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import map_parts as parts
from map_parts import *
from prop_parts import write

module("PipeStack")  # Chest-high, with pipes you can see (and shoot) through.
for row, count in enumerate((5, 4, 3)):
    for i in range(count):
        y, z, slot = (i - (count - 1) / 2) * 0.62, 0.43 + row * 0.535, "HullRed" if (row + i) % 3 else "SteelDark"
        tube((-2.6, y, z), (2.6, y, z), 0.305, slot, 18, inner=0.265)
        for s in (-1, 1):  # Bare ends, ready to weld.
            lathe((s * 2.585, y, z), (-s, 0, 0), [(0, 0.3035), (0.002, 0.3065), (0.11, 0.3065), (0.111, 0.304)], "SteelBare", 40, caps=(False, False))
        t = parts.current.rng.uniform(0.4, 2.7)
        seam = Vector((0, math.cos(t), math.sin(t))) * 0.305
        sweep([Vector((-2.45, y, z)) + seam, Vector((2.45, y, z)) + seam], 0.004, slot, 6)
for x in (-1.7, 1.7):
    box(x - 0.1, x + 0.1, -1.7, 1.7, 0, 0.13, "Wood", 0.014)
    for s in (-1, 1):
        beam((x, s * 1.62, 0), (x, s * 1.62, 0.9), 0.08, 0.08, "SteelDark", show=False)
        girder((x, s * 1.62, 0.02), (x, s * 1.62, 0.9), 0.09, "SteelBare", col=False)
        wedge = [(-0.08, 0), (0.09, 0), (-0.08, 0.13)]  # Chocks against the bottom row.
        extrude([(s * p, q + 0.13) for p, q in wedge], Matrix.Translation((x, s * 1.5, 0)), 0.16, "Wood", 0.006)

write("PipeStack")
