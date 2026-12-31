"""A lamp post, 3.8 m tall. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/lamp_post.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("LampPost")
column((0, 0, -0.1), (0, 0, 3.6), 0.09, 0.06, None, 8)
lathe((0, 0, 0), UP, [(0, 0.16), (0.02, 0.16), (0.03, 0.1), (0.5, 0.095), (0.54, 0.07), (3.55, 0.05), (3.62, 0.045), (3.66, 0.02)], "Iron", 24, edges=(0, 3))
for k in range(4):
    bolt(polar(0.13, 45 + 90 * k, z=0.02), UP, 0.014)
box(0.085, 0.105, -0.05, 0.05, 0.14, 0.42, "Iron", 0.005, col=False)
sweep(bend((0, 0, 3.3), (0.15, 0, 3.78), (0.85, 0, 3.74), 0.25), 0.028, "Iron")
lathe((0.86, 0, 3.80), (0, 0, -1), [(0, 0.05), (0.05, 0.06), (0.08, 0.1), (0.15, 0.21), (0.19, 0.235), (0.2, 0.23), (0.16, 0.19), (0.12, 0.1)], "PaintWhite", 32)
lathe((0.86, 0, 3.70), (0, 0, -1), [(0, 0.05), (0.05, 0.07), (0.1, 0.055), (0.125, 0.02)], "LampPale", 20)

write("LampPost")
