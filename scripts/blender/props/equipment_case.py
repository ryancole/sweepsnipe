"""A big steel case of instruments, 1.6 x 1.2 m and chest-high. Its foot is 0.3 m below its origin, for uneven ground. Runs headless:

    blender --background --factory-startup --python scripts/blender/props/equipment_case.py

Writes to etc/art/props: see ../prop_parts.py.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from map_parts import *
from prop_parts import write

module("EquipmentCase")
box(-0.8, 0.8, -0.6, 0.6, -0.3, 1.15, "PanelGrey", show=False)
box(-0.785, 0.785, -0.585, 0.585, -0.2, 0.84, "PanelGrey", 0.02, col=False)
box(-0.785, 0.785, -0.585, 0.585, 0.86, 1.135, "PanelGrey", 0.03, col=False)
box(-0.77, 0.77, -0.57, 0.57, 0.8, 0.9, "SteelDark", 0.004, col=False)
for y in (-0.42, 0.42):  # Skids.
    box(-0.8, 0.8, y - 0.07, y + 0.07, -0.3, -0.18, "Timber", 0.012, col=False)
for x in (-0.67, 0.67):  # Orange bands with a ridge each side.
    for x0, x1, out in ((x - 0.05, x + 0.05, 0.012), (x - 0.065, x - 0.045, 0.022), (x + 0.045, x + 0.065, 0.022)):
        box(x0, x1, -0.585 - out, 0.585 + out, -0.18, 0.84, "Orange", 0.005, col=False)
        box(x0, x1, -0.585 - out, 0.585 + out, 0.86, 1.135 + out, "Orange", 0.005, col=False)
for s in (-1, 1):
    for x in (-0.42, 0.0, 0.42):  # Pressed ribs, latches and hinges.
        box(x - 0.16, x + 0.16, *sorted((s * 0.58, s * 0.597)), 0.02, 0.62, "PanelGrey", 0.007, col=False)
    for x in (-0.4, 0.4):
        if s < 0:
            box(x - 0.045, x + 0.045, -0.612, -0.58, 0.72, 0.84, "SteelBare", 0.006, col=False)
            box(x - 0.035, x + 0.035, -0.606, -0.58, 0.87, 0.95, "SteelBare", 0.005, col=False)
            sweep([(x - 0.025, -0.612, 0.8), (x - 0.025, -0.618, 0.92), (x + 0.025, -0.618, 0.92), (x + 0.025, -0.612, 0.8)], 0.005, "SteelBare")
        else:
            bar([(x - 0.07, 0.598, 0.85), (x + 0.07, 0.598, 0.85)], 0.013, "SteelBare")
    box(*sorted((s * 0.78, s * 0.795)), -0.2, 0.2, 0.42, 0.66, "SteelDark", 0.006, col=False)
    sweep([(s * 0.79, -0.13, 0.57), (s * 0.825, -0.12, 0.555), (s * 0.825, 0.12, 0.555), (s * 0.79, 0.13, 0.57)], 0.013, "SteelBare")
    for y in (-0.55, 0.55):  # Corners.
        for z in (-0.13, 0.78, 0.92, 1.09):
            box(*sorted((s * 0.7, s * 0.797)), *sorted((y * 0.87, y * 1.085)), z - 0.05, z + 0.05, "SteelDark", 0.012, col=False)
    text("FF 7 / 21 CM" if s < 0 else "KEEP DRY", 0.11, facing((0, s * 0.5975, 0.33), 90 if s < 0 else -90), "Marking", 0.0015)

write("EquipmentCase")
