"""Model the rocket launcher and its rocket, and bake the launcher's textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_launcher.py -- [--no-bake] [--preview DIR]

Writes to etc/art/launcher: SM_Launcher.glb (all of it), the same launcher in the pieces that move (SM_Launcher_Frame.glb
and SM_Launcher_Tubes.glb, both with the launcher's origin), SM_Rocket.glb, T_Launcher_Mask.png and T_Launcher_Normal.png
(as the rifle's), and Launcher.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_launcher.py in the Unreal editor to import them.

An original design, 1.2 m long: a pair of composite tubes lies canted in an angular cradle that is open on the left, with
three clamp bands. The tubes turn about their shared axis (TUBES_Z above the grip; LauncherAnimation.h has it too) and
slide out of the front as one. Centimetres in Unreal's axes, origin at the grip, which is shaped and placed like the
rifle's, as is the fore-end: the animations that hold the rifle hold this too. Material slots: Body (painted cradle),
Shell (the tubes), Accent (their bands), Metal, Polymer, Marking and Lens. The rocket's: Shell, Accent, Metal and Flame.
"""

import math
import os
import sys

from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gun_parts as gun
from gun_parts import *

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "launcher"))
TEXTURE_SIZE = 2048
TUBES_Z = 17.5
CANT = math.radians(35)  # The right tube sits higher.
APART = 6.0  # From the shared axis to each tube's.
BORE, WALL = 5.2, 5.75
REAR, FRONT = -46.0, 66.0

FRAME, TUBES = range(2)
PIECES = {FRAME: "SM_Launcher_Frame", TUBES: "SM_Launcher_Tubes"}

add_materials((
    ("Body", (0.10, 0.115, 0.085), 0.0, 0.55),
    ("Shell", (0.42, 0.41, 0.37), 0.0, 0.5),
    ("Accent", (0.55, 0.13, 0.02), 0.0, 0.5),
    ("Metal", (0.10, 0.10, 0.11), 1.0, 0.35),
    ("Polymer", (0.018, 0.018, 0.020), 0.0, 0.7),
    ("Marking", (0.6, 0.6, 0.55), 0.0, 0.6),
    ("Lens", (0.05, 0.04, 0.10), 1.0, 0.03),
    ("Flame", (1.0, 0.5, 0.15), 0.0, 0.5),
))


# ---- The rocket: made first, on its own ----

finish(lathe([(-24, 3.2), (-23.4, 4.3), (8, 4.3), (8.4, 4.1), (9.2, 4.1), (9.6, 4.3), (13, 4.3)], "x", segments=48), "Shell", 0.05)
finish(lathe([(13, 4.32), (17, 4.1), (21, 3.5), (25, 2.5), (27.6, 1.5), (28, 1.35)], "x", segments=48), "Accent")
finish(lathe([(27.9, 1.4), (30.4, 1.1), (31, 0.6)], "x", segments=32), "Metal", 0.05)
finish(lathe([(-23.8, 2.4), (-26, 1.9), (-29.5, 3.0), (-29.5, 2.7), (-26, 1.6), (-24.4, 1.6)], "x", segments=40, closed=True), "Metal")
finish(lathe([(-28.8, 2.6), (-26.2, 1.6), (-26.1, 0.01)], "x", segments=32), "Flame")
for band in (-19, -4):
    finish(lathe([(band, 4.3), (band, 4.5), (band + 1.4, 4.5), (band + 1.4, 4.3)], "x", segments=48, closed=True), "Metal", 0.04)
for i in range(4):  # Fins, swept back and sprung out of the body.
    a = math.radians(45 + 90 * i)
    c, s = math.cos(a), math.sin(a)
    outline = [(-14, 4.0), (-21, 10.2), (-25.5, 10.2), (-23, 4.0)]
    finish(loft([[(x, r * c - t * s, r * s + t * c) for x, r in outline] for t in (-0.16, 0.16)]), "Metal", 0.05)
rocket = join(parts, "SM_Rocket")
rocket = complete(rocket, "SM_Rocket")
parts.clear()
rocket.hide_render = True


# ---- Tubes ----

gun.piece = TUBES
for side_of in (1, -1):
    c = (0, side_of * APART * math.cos(CANT), TUBES_Z + side_of * APART * math.sin(CANT))
    # The wall, flared a little at the muzzle, with a stepped collar at the breech.
    wall = [(REAR + 3, BORE), (REAR + 3, WALL - 0.1), (REAR + 5, WALL), (FRONT - 7, WALL), (FRONT - 5, WALL + 0.25), (FRONT - 0.6, WALL + 0.25),
            (FRONT, WALL - 0.1), (FRONT, BORE + 0.15), (FRONT - 0.8, BORE)]
    finish(lathe(wall, "x", c, 72, closed=True), "Shell", smooth_angle=25)
    # The rocket's nose, deep in the bore, and the seal behind it.
    finish(lathe([(FRONT - 34, 5.1), (FRONT - 28, 4.7), (FRONT - 22, 3.2), (FRONT - 19, 1.3), (FRONT - 18.5, 0.3)], "x", c, 40), "Accent")
    nozzle = [(REAR, 4.6), (REAR, 5.3), (REAR + 2.4, 5.3), (REAR + 3.4, 5.0), (REAR + 3.4, 2.6), (REAR + 2.2, 2.6)]
    finish(lathe(nozzle, "x", c, 56, closed=True), "Metal", 0.06)
    finish(rod("x", (REAR + 2.6, REAR + 3.6), 2.8, c, 0.1, 40), "Polymer")
    for x, width in ((FRONT - 12, 2.6), (30, 1.4), (33, 1.4)):  # Painted bands.
        finish(lathe([(x, WALL), (x, WALL + 0.06), (x + width, WALL + 0.06), (x + width, WALL)], "x", c, 72, closed=True), "Accent")
    for i in range(10):  # Ribs where the hand takes them.
        x = 40 + i * 1.3
        finish(lathe([(x, WALL - 0.02), (x + 0.15, WALL + 0.22), (x + 0.6, WALL + 0.22), (x + 0.75, WALL - 0.02)], "x", c, 56, closed=True), "Polymer")


def pair_outline(grow, steps=18):
    """Around both tubes, as (y, z): a stadium along the cant."""
    points = []
    for side_of in (1, -1):
        for i in range(steps + 1):
            a = CANT + (0 if side_of > 0 else math.pi) + math.radians(-90 + 180 * i / steps)
            points.append((side_of * APART * math.cos(CANT) + (WALL + grow) * math.cos(a), TUBES_Z + side_of * APART * math.sin(CANT) + (WALL + grow) * math.sin(a)))
    return points


# Clamps that make one of the two, and the spine between them.
bores = lambda x0, x1: [rod("x", (x0, x1), WALL - 0.05, (0, s * APART * math.cos(CANT), TUBES_Z + s * APART * math.sin(CANT)), 0, 64) for s in (1, -1)]
for x0, x1 in ((-41, -37.5), (24.5, 28.5), (FRONT - 18.5, FRONT - 14.5)):
    finish(section(pair_outline(0.7), (x0, x1)), "Metal", 0.18, bores(x0 - 2, x1 + 2))
    n = Vector((0, -math.sin(CANT), math.cos(CANT)))
    for s in (1, -1):  # The bolts through them.
        p = Vector((0.5 * (x0 + x1), 0, TUBES_Z)) + n * s * (WALL + 0.5)
        finish(rod("x", (p.x - 1.1, p.x + 1.1), 0.75, (0, p.y, p.z), 0.12, 6), "Polymer")
gun.piece = FRAME


# ---- Cradle: an angular shell round the tubes, open on the upper left ----

R = APART + WALL + 0.85  # Clear of the tubes as they turn.
outer = [(-13.9, 12.0), (-9.4, 4.3), (8.8, 4.3), (14.5, 11.4), (14.5, 23.0), (8.8, 31.2), (-5.4, 31.2), (-13.9, 22.8)]
hollow = lambda x0, x1: rod("x", (x0, x1), R, (0, 0, TUBES_Z), 0, 72)
window = lambda x0, x1: loft([[(x, y, z) for y, z in ((-20, 15.0), (-7, 15.0), (-7, 26.0), (-20, 33.5))] for x in (x0, x1)])
finish(section(outer, (-15, 21)), "Body", 0.35, [
    hollow(-20, 26),
    window(-9.5, 15.5),
    side([(-10, 12), (14, 12), (16.5, 14), (16.5, 20.5), (12, 22.6), (-12, 22.6), (-12, 14)], (14.0, 18)),  # Panel, right side.
    box((-11, 17), (-3.4, 5.8), (30.8, 34)),
], segments=3)
rim = [(y * 1.05, TUBES_Z + (z - TUBES_Z) * 1.05) for y, z in outer]
for x0, x1 in ((-17.2, -14.4), (20.4, 23.6)):
    finish(section(rim, (x0, x1)), "Metal", 0.25, [hollow(x0 - 3, x1 + 3)])
for i in range(7):  # Cooling slots on the right.
    finish(side([(-8 + i * 3.1, 13.6), (-6.6 + i * 3.1, 13.6), (-5.2 + i * 3.1, 21.0), (-6.6 + i * 3.1, 21.0)], (13.8, 14.25)), "Polymer", 0.05)
for x in (-13.2, 18.8):
    for z in (13.6, 20.8):
        screw("y", (x, 14.5, z), 1, 0.55)
finish(section([(-3.2, 30.7), (5.6, 30.7), (4.6, 32.2), (-2.2, 32.2)], (-10.5, 16.5)), "Polymer", 0.25)  # Carrying strip on top.
finish(rod("y", (-15.5, -12.7), 1.5, (-12.2, 0, 17.5), 0.2, 32), "Metal")  # The catch that frees the tubes.
finish(side([(-13.4, 16.3), (-11, 16.3), (-9.4, 23.1), (-11.4, 23.7)], (-16.1, -15.1)), "Accent", 0.2)

# ---- Shoulder rest, under the breech ----

rest = [(-15, 9.5), (-15, 4.6), (-19, 2.2), (-29, 0.6), (-35, 1.6), (-37, 3.4), (-34, 4.2), (-27, 3.2), (-20, 4.4), (-17, 9.5)]
finish(side(rest, (-3.6, 4.2)), "Body", 0.4, segments=3)
finish(side([(-19.6, 2.0), (-29, 0.3), (-35.6, 1.2), (-35.2, -0.6), (-29, -1.9), (-20.4, 0.2)], (-4.4, 5.0)), "Polymer", 0.6, segments=4)

# ---- Grip, trigger and receiver: the grip as the rifle's ----

finish(side([(-13, 5.2), (-12, -0.6), (-8.6, -2.8), (7.4, -2.8), (12, 0.2), (30, 0.2), (30, 5.2)], (-3.1, 3.1)), "Body", 0.25, segments=3)
grip = [(-5.4, -2.4), (2.3, -2.4), (2.0, -4.2), (0.9, -5.6), (1.0, -7.2), (0.0, -8.4), (0.0, -10.0), (-1.2, -11.6),
        (-1.7, -14.2), (-8.6, -14.8), (-8.4, -12.5), (-6.9, -8.5), (-6.4, -5.2), (-7.6, -3.4)]
finish(side(grip, (-1.75, 1.75)), "Polymer", 0.85, segments=5)
finish(side([(-9.0, -14.5), (-1.5, -13.9), (-1.7, -14.9), (-8.8, -15.5)], (-1.9, 1.9)), "Metal", 0.2)
guard = [(1.8, -2.6), (1.4, -5.6), (2.6, -7.2), (8.4, -7.2), (9.8, -5.4), (9.8, -1.6)]
hole = [(2.5, -2.0), (2.2, -5.4), (3.0, -6.6), (8.0, -6.6), (9.1, -5.2), (9.1, -1.2)]
finish(side(guard, (-1.0, 1.0)), "Metal", 0.14, [side(hole, (-3, 3))])
finish(side([(3.5, -2.2), (5.0, -2.2), (4.6, -3.6), (4.8, -5.0), (5.5, -5.9), (4.9, -6.1), (4.1, -5.1), (3.7, -3.7)], (-0.55, 0.55)), "Accent", 0.16)
finish(rod("y", (-3.6, -2.9), 0.9, (-4.5, 0, 0.6), 0.12, 28), "Metal")
for x, z in ((-9.6, 1.6), (10.5, 2.6), (26.5, 2.8)):
    finish(rod("y", (-3.4, 3.4), 0.55, (x, 0, z), 0.08, 24), "Metal")

# ---- Fore-end: where the left hand holds the rifle's, under the tubes and clear of them ----

finish(section(symmetric([(1.8, -0.2), (3.1, 1.2), (3.1, 3.2), (2.3, 3.8)]), (28, 57)), "Polymer", 0.4, [
    box((33 + i * 2.4, 33.9 + i * 2.4), ys, (0.6, 4.2)) for i in range(9) for ys in ((-5, -2.85), (2.85, 5))], segments=3)
finish(section(symmetric([(2.0, -0.4), (3.5, 1.0), (3.5, 3.5), (2.6, 4.0)]), (56, 58.6)), "Metal", 0.25)
finish(side([(23, 4.8), (23, 0.6), (30, 0.6), (30, 3.6), (26, 4.8)], (-3.3, 3.3)), "Metal", 0.2)

# ---- Sight, on the upper left, where the eye is ----

SY, SZ = -12.8, 29.2
finish(section([(-9.8, 23.8), (-6.6, 27.4), (-9.8, 29.4), (-13.4, 27.6), (-13.4, 24.2)], (-4, 5)), "Metal", 0.3)
finish(section([(SY - 3.4, SZ - 2.6), (SY + 2.4, SZ - 2.6), (SY + 3.4, SZ - 1.4), (SY + 3.4, SZ + 2.2), (SY + 2.2, SZ + 3.4), (SY - 2.2, SZ + 3.4), (SY - 3.4, SZ + 2.2)], (-9, 9)), "Body", 0.35, [
    rod("x", (-14, 14), 2.35, (0, SY, SZ + 0.3), 0, 48)], segments=3)
sight = (0, SY, SZ + 0.3)
finish(lathe([(-13.4, 2.1), (-13.4, 3.0), (-12.6, 3.25), (-8.8, 3.0), (-8.8, 2.1)], "x", sight, 56, closed=True), "Polymer", 0.05)
finish(lathe([(8.8, 2.2), (8.8, 3.1), (12.4, 3.4), (13.4, 3.4), (13.4, 2.9), (11.5, 2.6), (11.5, 2.2)], "x", sight, 56, closed=True), "Metal", 0.05)
lens(-12.2, 2.1, 0.3, -1, SY, SZ + 0.3, 48, 8)
lens(11.6, 2.6, 0.35, 1, SY, SZ + 0.3, 48, 8)
finish(knurled("z", (SZ + 3.2, SZ + 4.6), 1.3, (0.5, SY, 0), 24, 0.08), "Metal")

# ---- Lettering, on the right and on the receiver ----

text("SWEEP SNIPE", 1.3, 21.8, 2.3, -3.12)
text("R2 / 102", 1.1, -1.6, 2.4, -3.12)

# ---- One mesh, textures and files ----

launcher = join(parts, "SM_Launcher")
unwrap(launcher)
os.makedirs(OUT, exist_ok=True)
if "--no-bake" not in ARGS:
    bake(launcher, "T_Launcher", OUT, TEXTURE_SIZE)
launcher = complete(launcher, "SM_Launcher")
if "--preview" in ARGS:
    folder = ARGS[ARGS.index("--preview") + 1]
    preview(folder, (
        ("left", (10, -210, 40), (10, 0, 12), 38), ("right", (10, 210, 40), (10, 0, 12), 38),
        ("front", (150, -90, 55), (15, 0, 12), 42), ("rear", (-120, -70, 60), (5, 0, 12), 45),
        ("eye", (-52, -25, 31), (30, -12, 22), 70),
    ))
    launcher.hide_render, rocket.hide_render = True, False
    preview(folder, (("rocket", (50, -70, 35), (0, 0, 0), 45),))
    launcher.hide_render = False
to_metres(launcher)
to_metres(rocket)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Launcher.blend"), compress=True)
export(launcher, OUT, "SM_Launcher")
for number, name in PIECES.items():
    export(separate(launcher, number, name), OUT, name)
export(rocket, OUT, "SM_Rocket")
print("LAUNCHER: written to", OUT)
