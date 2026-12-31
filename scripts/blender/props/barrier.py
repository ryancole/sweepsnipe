"""A chest-high concrete road barrier, 3.2 m long. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/barrier.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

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

write("Barrier")
