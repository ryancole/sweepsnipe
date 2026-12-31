"""A panel off a great dish, propped on its edge: chest-high cover, 3 m long. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/dish_panel.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("DishPanel")
tip = Matrix.Translation((0, 0, 0.75)) @ Matrix.Rotation(math.radians(24), 4, "Y")
solid(tip, (0.12, 3.0, 1.9), "PanelWhite", show=False)
solid(tip @ Matrix.Translation((-0.045, 0, 0)), (0.03, 3.0, 1.9), "PanelWhite", 0.008, col=False)
for z in (-0.93, 0.93):  # Its frame behind, and the bolts that held it.
    solid(tip @ Matrix.Translation((0.015, 0, z)), (0.09, 3.0, 0.04), "PanelWhite", 0.006, col=False)
for y in (-1.48, -0.5, 0.5, 1.48):
    solid(tip @ Matrix.Translation((0.015, y, 0)), (0.09, 0.04, 1.86), "PanelGrey" if abs(y) < 1 else "PanelWhite", 0.006, col=False)
for z in (-0.32, 0.32):
    solid(tip @ Matrix.Translation((0.005, 0, z)), (0.07, 2.96, 0.05), "PanelGrey", 0.006, col=False)
way = tip.to_3x3() @ Vector((-1, 0, 0))
for y in (-1.4, -0.7, 0.0, 0.7, 1.4):
    for z in (-0.85, 0.85):
        lathe(tip @ Vector((-0.06, y, z)), way, [(0, 0.02), (0.005, 0.017), (0.008, 0.005)], "SteelBare", 10, caps=(False, True))
for y in (-1.0, 1.0):
    beam((0.75, y, 0.0), (0.1, y, 0.95), 0.1, 0.1, "SteelDark", show=False)
    girder((0.77, y, -0.03), (0.12, y, 0.92), 0.1, "SteelDark", col=False)
    box(0.62, 0.9, y - 0.12, y + 0.12, -0.03, 0.015, "SteelDark", 0.005, col=False)
    bolt((0.84, y + 0.06, 0.015), UP, 0.016)
    bolt((0.84, y - 0.06, 0.015), UP, 0.016)

write("DishPanel")
