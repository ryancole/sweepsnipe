"""A heavy freight crate with steel ends, 1.4 m long. Its foot is 0.2 m under its origin, for uneven ground. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/freight_crate.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("FreightCrate")
box(-0.7, 0.7, -0.6, 0.6, -0.2, 1.15, "Timber", show=False)
box(-0.64, 0.64, -0.55, 0.55, -0.2, 1.11, "WoodDark", 0, col=False)
upright = Matrix.Rotation(math.radians(90), 4, "X")
for s in (-1, 1):
    planks(Matrix.Translation((0, s * 0.565, 0.53)) @ upright, (1.36, 1.16, 0.03), "Timber", 6, 0.009, 0.006, 0.004)
    for x in (-0.36, 0.36):  # Battens, nailed on.
        box(x - 0.055, x + 0.055, *sorted((s * 0.58, s * 0.605)), -0.04, 1.12, "Timber", 0.006, col=False)
        for k in range(6):
            for dx in (-0.025, 0.025):
                lathe((x + dx, s * 0.605, 0.05 + 0.193 * k), (0, s, 0), [(0, 0.007), (0.003, 0.005)], "SteelBare", 8, caps=(False, True))
    planks(Matrix.Translation((s * 0.665, 0, 0.53)) @ Matrix.Rotation(math.radians(90), 4, "Z") @ upright, (1.12, 1.16, 0.03), "Timber", 6, 0.009, 0.006, 0.004)
    for y in (-0.56, 0.56):  # Angle iron round the ends.
        box(*sorted((s * 0.69, s * 0.705)), y - 0.045, y + 0.045, -0.06, 1.155, "SteelDark", 0.004, col=False)
        box(*sorted((s * 0.60, s * 0.705)), y * 1.08 - 0.006, y * 1.08 + 0.006, -0.06, 1.155, "SteelDark", 0.004, col=False)
        for z in (0.03, 0.4, 0.75, 1.08):
            bolt((s * 0.705, y, z), (s, 0, 0), 0.012)
    for z in (0.0, 1.11):
        box(*sorted((s * 0.688, s * 0.703)), -0.56, 0.56, z - 0.045, z + 0.045, "SteelDark", 0.004, col=False)
    sweep([(s * 0.68, -0.14, 0.72), (s * 0.745, -0.13, 0.70), (s * 0.75, -0.1, 0.62), (s * 0.75, 0.1, 0.62), (s * 0.745, 0.13, 0.70), (s * 0.68, 0.14, 0.72)], 0.013, "SteelDark", 10)  # A handle.
    for y in (-0.14, 0.14):
        box(*sorted((s * 0.675, s * 0.69)), y - 0.045, y + 0.045, 0.66, 0.78, "SteelDark", 0.004, col=False)
planks(Matrix.Translation((0, 0, 1.125)), (1.38, 1.18, 0.03), "Timber", 6, 0.009, 0.006, 0.004)
for x in (-0.36, 0.36):
    box(x - 0.055, x + 0.055, -0.585, 0.585, 1.135, 1.156, "Timber", 0.005, col=False)
    box(x - 0.09, x + 0.09, -0.6, 0.6, -0.2, -0.04, "Timber", 0.012, col=False)  # Skids.

write("FreightCrate")
