"""A big dish antenna, 13 m across and about 14 m tall, on a concrete tower. It faces +X, tipped up. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/antenna_big.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import reflector, write

module("AntennaBig")
column((0, 0, -2), (0, 0, 4.2), 2.3, 1.7, None, 20)
for z0, z1 in ((-2.0, 0.9), (0.9, 2.55), (2.55, 4.2)):  # Three lifts of concrete.
    r0, r1 = (2.27 - 0.6 * (z + 2) / 6.2 for z in (z0, z1))
    lathe((0, 0, z0), UP, [(0, r0 - 0.03), (0.03, r0), (z1 - z0 - 0.03, r1), (z1 - z0, r1 - 0.03)], "Board", 72, edges=(0, 2))
column((0, 0, 4.2), (0, 0, 5.4), 1.2, 1.2, None, 20)
lathe((0, 0, 4.2), UP, [(0, 1.5), (0.08, 1.5), (0.1, 1.24), (0.5, 1.18), (0.52, 1.32), (0.7, 1.32), (0.72, 1.18), (1.12, 1.18), (1.2, 1.1)], "PanelGrey", 64, edges=(0, 4, 6))
for k in range(24):
    bolt(polar(1.4, 15 * k, z=4.28), UP, 0.03)
    bolt(polar(1.32, 15 * k + 7, z=4.81), polar(1, 15 * k + 7), 0.022)
box(-1.0, 1.0, -1.25, 1.25, 5.2, 5.5, "PanelGrey", 0.03, col=False)
tip = Matrix.Translation((0.4, 0, 7.4)) @ Matrix.Rotation(math.radians(38), 4, "Y")
for s in (1, -1):
    beam((-0.6, s * 1.1, 5.2), (0.4, s * 1.1, 7.6), 0.35, 0.6, "PanelGrey", show=False)
    girder((-0.66, s * 1.1, 5.1), (0.4, s * 1.1, 7.5), 0.5, "PanelGrey", col=False, stiff=0.8)
    girder((0.75, s * 1.1, 5.3), (0.42, s * 1.1, 7.3), 0.32, "PanelGrey", col=False)
    lathe((0.4, s * 0.85, 7.42), (0, s, 0), [(0, 0.3), (0.05, 0.32), (0.45, 0.32), (0.5, 0.28), (0.52, 0.12)], "SteelDark", 40, edges=(0, 2))
reflector(tip, 6.5, 1.7, 7, 40, 0.18, 4, 24)
back = lambda x, y, z: tip @ Vector((x, y, z))
lathe(back(0, 0, -0.1), tip.to_3x3() @ Vector((0, 0, -1)), [(0, 1.3), (0.5, 1.15), (0.52, 0.9), (0.6, 0.86)], "PanelGrey", 48, edges=(1,))
for y in (-0.5, 0.5):  # Jacks.
    a, b = Vector((-0.8, y, 5.35)), back(2.6, y, 0.0)
    sweep([a, b], 0.06, "SteelBare")
    sweep([a, a.lerp(b, 0.55)], 0.1, "Orange")
for i in range(18):  # A ladder up the tower.
    z = 0.1 + 0.24 * i
    r = 2.27 - 0.6 * (z + 2) / 6.2 + 0.12
    bar([(-r, -0.2, z), (-r, 0.2, z)], 0.013, "SteelBare")
for y in (-0.22, 0.22):
    sweep([(-(2.27 - 0.6 * (z + 2) / 6.2 + 0.12), y, z) for z in (-0.2, 1.5, 3.0, 4.7)], 0.022, "SteelBare")
for z in (0.5, 2.0, 3.5):
    r = 2.27 - 0.6 * (z + 2) / 6.2
    for y in (-0.22, 0.22):
        bar([(-r + 0.05, y, z), (-r - 0.12, y, z)], 0.016, "SteelBare")

write("AntennaBig")
