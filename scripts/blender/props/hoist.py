"""The gear that lifts a sluice gate, on a concrete plinth. Its origin is on the ground. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/hoist.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Hoist")  # The gear that lifts a sluice gate. Origin on the ground.
box(-0.7, 0.7, -0.9, 0.9, -0.3, 1.2, "Board", 0.04)
box(-0.62, 0.62, -0.82, 0.82, 1.19, 1.222, "SteelDark", 0.006, col=False)
for y in (-0.6, 0.6):
    box(-0.12, 0.12, y - 0.12, y + 0.12, 1.2, 2.5, "Iron", show=False)
    girder((0, y, 1.21), (0, y, 2.52), 0.23, "Iron", col=False)
    box(-0.2, 0.2, y - 0.18, y + 0.18, 1.21, 1.24, "Iron", 0.006, col=False)
    for a in (-0.16, 0.16):
        for b in (-0.14, 0.14):
            bolt((a, y + b, 1.24), UP, 0.018)
box(-0.35, 0.35, -0.95, 0.95, 2.5, 2.8, "Iron", show=False)
extrude(rounded(-0.95, 0.95, 2.5, 2.8, 0.07), Matrix(), 0.7, "Iron", 0.02, edges=(0, 2))
for x in (-0.36, 0.36):  # Cover plates.
    s = 1 if x > 0 else -1
    box(x - 0.012, x + 0.012, -0.5, 0.5, 2.55, 2.75, "Iron", 0.006, col=False)
    for y in (-0.44, 0, 0.44):
        for z in (2.58, 2.72):
            bolt((x + s * 0.012, y, z), (s, 0, 0), 0.01)
column((0, 0, 0.9), (0, 0, 3.7), 0.09, 0.09, None, 10)
thread = [(0, 0.075)]
for k in range(56):
    thread += [(0.03 + 0.05 * k, 0.075), (0.042 + 0.05 * k, 0.09), (0.055 + 0.05 * k, 0.09), (0.067 + 0.05 * k, 0.075)]
lathe((0, 0, 0.9), UP, thread + [(2.8, 0.07)], "Brass", 20)
lathe((0, 0, 2.79), UP, [(0, 0.2), (0.05, 0.2), (0.06, 0.15), (0.16, 0.13), (0.17, 0.1)], "SteelDark", 32)
column((-0.45, 0, 1.75), (0.45, 0, 1.75), 0.42, 0.42, None, 18)  # The gear case across it, its cover plates and the crank.
lathe((-0.45, 0, 1.75), (1, 0, 0), [(0, 0.3), (0.02, 0.36), (0.1, 0.38), (0.36, 0.38), (0.37, 0.42), (0.44, 0.42), (0.445, 0.4), (0.455, 0.4), (0.46, 0.42), (0.53, 0.42), (0.54, 0.38), (0.8, 0.38), (0.88, 0.36), (0.9, 0.3)],
      "PaintWhite", 48, edges=(4, 5, 8, 9))
for k in range(12):
    for s in (-1, 1):
        bolt((s * 0.08, 0.4 * math.cos(math.radians(30 * k)), 1.75 + 0.4 * math.sin(math.radians(30 * k))), (s, 0, 0), 0.012)
for s in (-1, 1):
    lathe((s * 0.44, 0, 1.75), (s, 0, 0), [(0, 0.12), (0.03, 0.12), (0.04, 0.05), (0.1, 0.045)], "SteelBare", 24)
    box(-0.14, 0.14, *sorted((s * 0.36, s * 0.52)), 1.69, 1.81, "Iron", 0.01, col=False)
for k in range(3):
    t = math.radians(120 * k + 20)
    bar([(0.52, 0, 1.75), (0.52, 0.29 * math.cos(t), 1.75 + 0.29 * math.sin(t))], 0.016, "Brass")
sweep(arc((0.52, 0, 1.75), (0, 1, 0), (0, 0, 1), 0.3, 0, 350, 35), 0.02, "Brass", 12, closed=True)

write("Hoist")
