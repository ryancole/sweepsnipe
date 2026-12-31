"""A high-bay lamp on a drop rod. Its origin is where its light goes; it stops nothing. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/hall_lamp.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("HallLamp")
sweep([(0, 0, 0.45), (0, 0, 2.6)], 0.016, "SteelDark")
lathe((0, 0, 0.0), (0, 0, 1), [(0, 0.5), (0.0, 0.51), (0.012, 0.515), (0.03, 0.5), (0.1, 0.44), (0.19, 0.33), (0.25, 0.22), (0.27, 0.16)], "SteelTeal", 56, caps=(False, False), edges=(1, 2))
lathe((0, 0, 0.0), (0, 0, 1), [(0, 0.5), (0.03, 0.485), (0.1, 0.425), (0.16, 0.34)], "HullWhite", 56, caps=(False, False))
lathe((0, 0, 0.26), (0, 0, 1), [(0, 0.16), (0.02, 0.165), (0.16, 0.15), (0.2, 0.1), (0.22, 0.03)], "SteelDark", 36, edges=(0,))
for k in range(12):  # Cooling fins.
    solid(Matrix.Translation((0, 0, 0.35)) @ Matrix.Rotation(math.radians(30 * k), 4, "Z") @ Matrix.Translation((0.165, 0, 0)), (0.05, 0.008, 0.13), "SteelDark", 0.002, col=False)
tube((0, 0, 0.06), (0, 0, 0.1), 0.42, "LampWarm", 20, col=False)

write("HallLamp")
