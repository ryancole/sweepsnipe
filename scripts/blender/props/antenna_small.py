"""A small dish antenna, 5.4 m across, on a concrete foot. It faces +X, tipped up. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/antenna_small.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import reflector, write

module("AntennaSmall")
column((0, 0, -1.2), (0, 0, 1.5), 0.95, 0.8, None, 12)
lathe((0, 0, -1.2), UP, [(0, 0.94), (2.62, 0.8), (2.7, 0.76)], "MossyConcrete", 48, edges=(1,))
lathe((0, 0, 1.5), UP, [(0, 0.5), (0.05, 0.5), (0.06, 0.38)], "SteelDark", 40, caps=(False, True))
for k in range(12):
    bolt(polar(0.44, 30 * k, z=1.55), UP, 0.022)
column((0, 0, 1.5), (0, 0, 2.5), 0.35, 0.3, None, 12)
lathe((0, 0, 1.55), UP, [(0, 0.33), (0.5, 0.31), (0.51, 0.37), (0.6, 0.37), (0.61, 0.3), (0.9, 0.29)], "PanelGrey", 40, edges=(1, 3))
tip = Matrix.Translation((0.25, 0, 2.7)) @ Matrix.Rotation(math.radians(52), 4, "Y")
reflector(tip, 2.7, 0.75)
for s in (-1, 1):  # The fork it tips in, and the jack that tips it.
    block([(-0.24, s * 0.2 - 0.04, 2.3), (0.24, s * 0.2 - 0.04, 2.3), (0.24, s * 0.2 + 0.04, 2.3), (-0.24, s * 0.2 + 0.04, 2.3)],
          [(-0.12, s * 0.2 - 0.04, 2.78), (0.14, s * 0.2 - 0.04, 2.78), (0.14, s * 0.2 + 0.04, 2.78), (-0.12, s * 0.2 + 0.04, 2.78)], "PanelGrey", 0.012, col=False)
    bolt((0.02, s * 0.24, 2.62), (0, s, 0), 0.045)
box(-0.2, 0.2, -0.22, 0.22, 2.3, 2.42, "PanelGrey", 0.015, col=False)
back = lambda x, y, z: tip @ Vector((x, y, z))
sweep([(-0.2, 0, 1.95), back(1.0, 0, -0.12)], 0.035, "SteelBare")
sweep([(-0.2, 0, 1.95), Vector((-0.2, 0, 1.95)).lerp(back(1.0, 0, -0.12), 0.55)], 0.055, "Orange")
box(0.3, 0.52, -0.16, 0.16, 1.62, 2.05, "PanelGrey", 0.015, col=False)
sweep([(0.42, 0.1, 1.64), (0.55, 0.12, 1.5), (0.82, 0.14, 1.4), (0.86, 0.14, 0.6), (0.92, 0.14, -0.2)], 0.022, "Black")

write("AntennaSmall")
