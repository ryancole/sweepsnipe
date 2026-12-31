"""A low stack of five pipes with sockets, 3.4 m long. They stop shots. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/pipes.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Pipes")  # A stack of spare pipe.
for i, (y, z) in enumerate(((-0.62, 0.3), (0.0, 0.3), (0.62, 0.3), (-0.31, 0.84), (0.31, 0.84))):
    column((-1.7, y, z), (1.7, y, z), 0.31, 0.31, None, 14)
    tube((-1.7, y, z), (1.7, y, z), 0.275, "Iron", inner=0.235, col=False)
    s = 1 if i % 2 else -1
    tube((s * 1.7, y, z), (s * 1.42, y, z), 0.312, "Iron", inner=0.236, col=False, bevel=0.012)  # Its socket.
    tube((-s * 1.7, y, z), (-s * 1.63, y, z), 0.29, "Iron", inner=0.236, col=False)
    lathe((-0.03, y, z), (1, 0, 0), [(0, 0.235), (0.02, 0.235)], "Black", 32)  # Too dark inside to see through: they stop shots.
for x in (-1.2, 1.2):
    box(x - 0.08, x + 0.08, -1.0, 1.0, -0.2, 0.06, "Brass", show=False)
    box(x - 0.08, x + 0.08, -1.0, 1.0, -0.05, 0.045, "Timber", 0.008, col=False)
    box(x - 0.05, x + 0.05, -0.72, 0.72, 0.55, 0.59, "Timber", 0.006, col=False)
    for y, s in ((-0.95, 1), (0.95, -1)):  # Chocks.
        verts = [(x - 0.07, y, 0.04), (x - 0.07, y + s * 0.13, 0.04), (x - 0.07, y, 0.19), (x + 0.07, y, 0.04), (x + 0.07, y + s * 0.13, 0.04), (x + 0.07, y, 0.19)]
        faces = [(0, 2, 1), (3, 4, 5), (0, 3, 5, 2), (1, 2, 5, 4), (0, 1, 4, 3)]
        emit(verts, faces if s > 0 else [tuple(reversed(f)) for f in faces], "Timber")

write("Pipes")
