"""A drum of wire rope lying on its side, 2 m across. Its axis is y. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/rope_drum.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("RopeDrum")
Z, R = 0.95, 0.98
hidden(tube, (0, -0.75, Z), (0, 0.75, Z), 0.62, "SteelDark", 18)
for y, way in ((-0.85, -1), (0.75, 1)):
    hidden(tube, (0, y, Z), (0, y + 0.1, Z), R, "Timber", 18)
    outer = 0.85 * way
    for layer in (0, 1):  # Boards cut to a circle, in two crossed layers.
        for k in range(8):
            a, b = -R + 2 * R * k / 8 + 0.003, -R + 2 * R * (k + 1) / 8 - 0.003
            xs = [a + (b - a) * i / 6 for i in range(7)]
            rim = [(x, math.sqrt(max(0, R * R - x * x))) for x in xs]
            shape = [(x, d) for x, d in rim if d > 0.02] + [(x, -d) for x, d in reversed(rim) if d > 0.02]
            face = Matrix.Translation((0, y + 0.025 + 0.05 * layer, Z)) @ Matrix.Rotation(math.radians(90), 4, "Z") @ Matrix.Rotation(math.radians(90 * layer + 20), 4, "X")
            extrude(shape, face, 0.048, "Timber", 0.005)
    lathe((0, y - 0.004, Z), (0, 1, 0), [(0, R - 0.02), (0, R + 0.004), (0.108, R + 0.004), (0.108, R - 0.02), (0, R - 0.02)], "SteelDark", 64, caps=(False, False), edges=(1,))  # Its tyre.
    lathe((0, outer, Z), (0, way, 0), [(0, 0.2), (0.008, 0.2), (0.012, 0.19), (0.012, 0.07), (0.0, 0.066)], "SteelDark", 40, edges=(1,))
    lathe((0, outer, Z), (0, way, 0), [(0, 0.066), (0.003, 0.066)], "Black", 24)
    for k in range(8):
        t = math.radians(45 * k + 11)
        bolt((0.46 * math.cos(t), outer, Z + 0.46 * math.sin(t)), (0, way, 0), 0.02)
        if k % 2 == 0:
            bolt((0.14 * math.cos(t), outer + 0.012 * way, Z + 0.14 * math.sin(t)), (0, way, 0), 0.013)
for radius, first, last in ((0.555, -0.72, 0.72), (0.60, -0.72, 0.25)):  # Rope wound in two layers, the upper one half used.
    lathe((0, first, Z), (0, 1, 0), [(0, radius - 0.02), (last - first, radius - 0.02)], "SteelDark", 48, caps=(True, True))
    turns = round((last - first) / 0.047)
    sweep([Vector((radius * math.cos(2 * math.pi * i / 40), first + (last - first) * i / (turns * 40), Z + radius * math.sin(2 * math.pi * i / 40)))
           for i in range(turns * 40 + 1)], 0.0235, "SteelBare", 8)
sweep([(-0.6, 0.26, Z + 0.02), (-0.64, 0.28, 0.6), (-0.68, 0.34, 0.2), (-0.78, 0.42, 0.03), (-1.0, 0.5, 0.02), (-1.3, 0.42, 0.02)], 0.0235, "SteelBare", 8)  # Its loose end.

write("RopeDrum")
