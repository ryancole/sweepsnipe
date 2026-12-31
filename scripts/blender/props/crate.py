"""A wooden crate, 1.2 m each way. Its origin is in the middle of its foot. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/crate.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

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

write("Crate")
