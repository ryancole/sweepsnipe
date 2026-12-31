"""A steel tool chest, waist-high. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/chest.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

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

write("Chest")
