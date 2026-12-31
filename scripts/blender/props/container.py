"""A shipping container, 6.1 x 2.44 x 2.6 m, in any of a few colours. Its origin is in the middle of its foot, and its doors face +X. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/container.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Container")
L, W, H = 6.1, 2.44, 2.6
box(-L / 2, L / 2, -W / 2, W / 2, 0, H, "SteelDark", show=False)
box(-L / 2 + 0.07, L / 2 - 0.07, -W / 2 + 0.07, W / 2 - 0.07, 0.05, H - 0.05, "SteelTeal", 0, col=False, vary=False)
for sx in (-1, 1):
    for sy in (-1, 1):
        cx, cy = sx * (L / 2 - 0.08), sy * (W / 2 - 0.08)
        box(cx - 0.08, cx + 0.08, cy - 0.08, cy + 0.08, 0, H, "SteelTeal", 0.018, col=False)
        for z in (0.06, H - 0.06):  # Corner castings, with their slots.
            box(cx - 0.09, cx + 0.09, cy - 0.085, cy + 0.085, z - 0.06, z + 0.06, "SteelDark", 0.016, col=False)
            for way, at in (((sx, 0, 0), (cx + sx * 0.09, cy, z)), ((0, sy, 0), (cx, cy + sy * 0.085, z))):
                lathe(Vector(at) - Vector(way) * 0.004, way, [(0, 0.034), (0.006, 0.034), (0.008, 0.028), (0.005, 0.027)], "Rubber", 20)
for z in (0.08, H - 0.08):
    for s in (-1, 1):
        box(-L / 2 + 0.1, L / 2 - 0.1, s * (W / 2 - 0.05) - 0.05, s * (W / 2 - 0.05) + 0.05, z - 0.07, z + 0.07, "SteelTeal", 0.014, col=False)
        box(s * (L / 2 - 0.05) - 0.05, s * (L / 2 - 0.05) + 0.05, -W / 2 + 0.1, W / 2 - 0.1, z - 0.07, z + 0.07, "SteelTeal", 0.014, col=False)
for s in (-1, 1):  # Forklift pockets.
    for x in (-1.0, 1.0):
        box(x - 0.18, x + 0.18, s * (W / 2 - 0.02) - 0.022, s * (W / 2 - 0.02) + 0.022, 0.025, 0.135, "Rubber", 0.004, col=False)
corrugated((-L / 2 + 0.16, -W / 2 + 0.06, 0.15), (1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((L / 2 - 0.16, W / 2 - 0.06, 0.15), (-1, 0, 0), (0, 0, 1), L - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((-L / 2 + 0.06, W / 2 - 0.16, 0.15), (0, -1, 0), (0, 0, 1), W - 0.32, H - 0.3, "SteelTeal", 0.28, 0.045, 0.008)
corrugated((-L / 2 + 0.1, -W / 2 + 0.1, H - 0.045), (1, 0, 0), (0, 1, 0), L - 0.2, W - 0.2, "SteelTeal", 0.42, 0.025, 0.008)
for s in (-1, 1):  # Doors with pressed panels, seals, hinges and locking bars.
    y0, y1 = min(s * 0.012, s * 1.06), max(s * 0.012, s * 1.06)
    box(L / 2 - 0.09, L / 2 - 0.03, y0, y1, 0.16, H - 0.16, "Rubber", 0.004, col=False)
    box(L / 2 - 0.08, L / 2 - 0.02, y0 + 0.018, y1 - 0.018, 0.178, H - 0.178, "SteelTeal", 0.01, col=False)
    for z0, z1 in ((0.26, 0.85), (0.93, 1.6), (1.68, H - 0.27)):
        box(L / 2 - 0.05, L / 2 - 0.006, y0 + 0.09, y1 - 0.09, z0, z1, "SteelTeal", 0.013, col=False)
    for z in (0.4, 1.0, 1.6, 2.2):
        box(L / 2 - 0.03, L / 2 + 0.012, s * 1.1 - 0.06, s * 1.1 + 0.06, z - 0.05, z + 0.05, "SteelTeal", 0.008, col=False)
        sweep([(L / 2 + 0.008, s * 1.09, z - 0.07), (L / 2 + 0.008, s * 1.09, z + 0.07)], 0.014, "SteelBare")
    for y in (0.3, 0.8):
        sweep([(L / 2 + 0.008, s * y, 0.12), (L / 2 + 0.008, s * y, H - 0.12)], 0.019, "SteelBare")
        for z in (0.19, 0.75, 1.75, H - 0.19):
            box(L / 2 - 0.015, L / 2 + 0.032, s * y - 0.045, s * y + 0.045, z - 0.025, z + 0.025, "SteelBare", 0.008, col=False)
        for z in (0.12, H - 0.12):
            box(L / 2 - 0.01, L / 2 + 0.03, s * y - 0.035, s * y + 0.035, z - 0.035, z + 0.035, "SteelDark", 0.01, col=False)
        sweep([(L / 2 + 0.022, s * y, 1.12), (L / 2 + 0.034, s * (y - 0.05), 1.115), (L / 2 + 0.034, s * (y - 0.24), 1.08)], 0.011, "SteelBare")
        box(L / 2 - 0.01, L / 2 + 0.036, s * (y - 0.2) - 0.03, s * (y - 0.2) + 0.03, 1.05, 1.13, "SteelBare", 0.008, col=False)
for line, z in (("DDKU", 2.16), ("417 062 5", 2.05), ("45G1", 1.94)):  # Between the bars.
    text(line, 0.085, facing((L / 2 - 0.005, 0.55, z), 180), "Marking", 0.002)

write("Container", paints=("Orange", "HullRed", "HullWhite"))
