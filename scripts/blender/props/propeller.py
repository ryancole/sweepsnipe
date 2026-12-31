"""A ship's propeller, 4.2 m across, propped on a cradle. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/propeller.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("Propeller")  # Landmark, propped on a cradle.
hub = Vector((0, 0, 1.75))
hidden(tube, hub + Vector((-0.55, 0, 0)), hub + Vector((0.45, 0, 0)), 0.42, "Bronze", 24)
hidden(tube, hub + Vector((0.45, 0, 0)), hub + Vector((0.85, 0, 0)), 0.26, "Bronze", 20)
lathe(hub + Vector((-0.55, 0, 0)), (1, 0, 0), [(0.03, 0.16), (0.0, 0.17), (0.0, 0.37), (0.02, 0.395), (0.2, 0.42), (0.55, 0.42), (0.85, 0.39), (0.98, 0.35), (1.0, 0.33), (1.0, 0.27), (1.02, 0.262),
                                               (1.2, 0.25), (1.31, 0.21), (1.38, 0.13), (1.4, 0.04)], "Bronze", 64, edges=(2, 7))
lathe(hub + Vector((-0.55, 0, 0)), (1, 0, 0), [(0.0, 0.162), (0.025, 0.162)], "Rubber", 40, caps=(False, True))
for k in range(8):
    t = math.radians(45 * k)
    bolt(hub + Vector((0.45, 0.305 * math.cos(t), 0.305 * math.sin(t))), (1, 0, 0), 0.02, "Bronze")


def blade(angle, rows, across, fine):
    """One blade as (verts, faces), closed. fine rounds the tip and thins the edges; the collision keeps the plain one."""
    verts = []
    for side in (1, -1):
        for i in range(rows):
            t = i / (rows - 1)
            r = 0.35 + 1.75 * t
            chord = 0.95 * math.sin(math.pi * min(1, 0.16 + 0.8 * t)) + 0.08
            if fine and t > 0.8:
                chord *= max(0.12, math.sqrt(max(0, 1 - ((t - 0.8) / 0.2) ** 2)))
            twist = math.radians(62 - 38 * t)
            thick = 0.07 * (1 - t) + 0.018
            for k in range(across):
                s = k / (across - 1) - 0.5
                c = chord * s
                shape = max(1 - (2 * s) ** 2, 0) ** 0.6 * 0.94 + 0.06 if fine else max(1 - (2 * c / 1.03) ** 2, 0.12)
                a = angle + c * math.sin(twist) / r
                verts.append(hub + Vector((c * math.cos(twist) + side * thick * shape, r * math.cos(a), r * math.sin(a))))
    n, faces = rows * across, []
    for i in range(rows - 1):
        for k in range(across - 1):
            q = (i * across + k, i * across + k + 1, (i + 1) * across + k + 1, (i + 1) * across + k)
            faces += [q, tuple(n + v for v in reversed(q))]
        for k, flip in ((0, 0), (across - 1, 1)):
            q = (i * across + k, (i + 1) * across + k, n + (i + 1) * across + k, n + i * across + k)
            faces.append(tuple(reversed(q)) if flip else q)
    faces.append(tuple([(rows - 1) * across + k for k in range(across)] + [n + rows * across - 1 - k for k in range(across)]))
    return verts, faces


for b in range(4):
    angle = math.radians(45 + 90 * b)
    emit(*blade(angle, 33, 17, True), "Bronze")
    collide(*blade(angle, 9, 6, False))
for s in (-0.42, 0.32):
    beam((s, -1.5, 0.12), (s, 1.5, 0.12), 0.24, 0.24, "Wood", 0.015)
    for side in (-1, 1):
        beam((s, side * 1.2, 0.2), (s, side * 0.3, 1.42), 0.18, 0.18, "Wood", 0.014)
        for d, z in ((1.13, 0.3), (1.02, 0.42)):
            for f in (-1, 1):
                bolt((s + f * 0.09, side * d, z), (f, 0, 0), 0.02)
for side in (-1, 1):  # Ties between the two trestles.
    beam((-0.42, side * 0.75, 0.81), (0.32, side * 0.75, 0.81), 0.05, 0.14, "Wood", 0.008, col=False)

write("Propeller")
