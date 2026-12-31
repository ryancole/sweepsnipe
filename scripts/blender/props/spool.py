"""A wooden spool of cable, 1.9 m across. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/spool.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Spool")
for z in (0.0, 1.1):
    hidden(tube, (0, 0, z), (0, 0, z + 0.12), 0.95, "Wood", 28)
    for k in range(9):  # Boards cut to a circle, in two crossed layers.
        for layer in (0, 1):
            a, b = -0.95 + 1.9 * k / 9 + 0.003, -0.95 + 1.9 * (k + 1) / 9 - 0.003
            xs = [a + (b - a) * i / 6 for i in range(7)]
            rim = [(x, math.sqrt(max(0, 0.95 ** 2 - x * x))) for x in xs]
            shape = [(x, y) for x, y in rim if y > 0.02] + [(x, -y) for x, y in reversed(rim) if y > 0.02]
            lift = Matrix.Translation((0, 0, z + 0.03 + 0.06 * layer)) @ Matrix.Rotation(math.radians(90 * layer), 4, "Z") @ Matrix.Rotation(math.radians(-90), 4, "Y")
            extrude([(y, -x) for x, y in shape], lift, 0.058, "Wood", 0.005)
hidden(tube, (0, 0, 0.12), (0, 0, 1.1), 0.62, "SteelDark", 24)
lathe((0, 0, 0.1), (0, 0, 1), [(0, 0.585), (1.02, 0.585)], "WoodDark", 48, caps=(False, False))
turns, steps = 8.6, 44  # The cable, wound in a helix.
for first, last, slot in ((0.0, 3.6, "Orange"), (3.6, turns, "Rubber")):
    count = round((last - first) * steps)
    sweep([Vector((0.638 * math.cos(2 * math.pi * t), 0.638 * math.sin(2 * math.pi * t), 0.176 + 0.108 * t))
           for t in (first + (last - first) * i / count for i in range(count + 1))], 0.052, slot, 12)
for z, s in ((1.22, 1),):  # Hub plate and the tie rods' ends.
    lathe((0, 0, z), (0, 0, s), [(0, 0.17), (0.006, 0.17), (0.01, 0.165), (0.01, 0.06), (0.0, 0.058)], "SteelBare", 40, edges=(1,))
    lathe((0, 0, z), (0, 0, s), [(0, 0.058), (0.003, 0.058)], "Rubber", 24)
    for k in range(6):
        t = math.radians(60 * k)
        bolt((0.48 * math.cos(t), 0.48 * math.sin(t), z), (0, 0, s), 0.02)

write("Spool")
