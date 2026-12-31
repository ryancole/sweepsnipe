"""Model the rocket launcher and its rocket, and bake their textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_launcher.py -- [--no-bake] [--preview DIR]

Writes to etc/art/launcher: SM_Launcher.glb (all of it, loaded), the same launcher in the pieces that move
(SM_Launcher_Frame.glb, SM_Launcher_Sleeve.glb, SM_Launcher_Tray.glb and SM_Launcher_Rocket.glb, all with the launcher's
origin), SM_Rocket.glb (in flight, origin at its middle), T_Launcher_Mask.png and T_Launcher_Normal.png (as the rifle's; the
rocket is on them too), and Launcher.blend (to look at; edits there are lost on the next run).
Then run scripts/editor/create_launcher.py in the Unreal editor to import them.

An original design, 1.15 m long: a breech loader. One tube with a wide cone behind it that lets the blast out, and the next
rocket in the open on a tray above the breech. The breech is a trough with a turning sleeve in it. Turned by SLEEVE_OPEN, the
sleeve's slot faces up, and the tray tips the rocket down through it, about a hinge on the right (HINGE). LauncherAnimation.h
has these numbers too. Centimetres in Unreal's axes, origin at the grip, which is shaped and placed like the rifle's, as is the
fore-end: the animations that hold the rifle hold this too. Material slots: Body (painted), Shell (the tube and rockets),
Accent, Metal, Polymer, Marking, Lens, and Flame, on the rocket in flight.
"""

import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gun_parts as gun
from gun_parts import *

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "launcher"))
TEXTURE_SIZE = 4096

BORE_Z = 14.5  # The tube's axis.
TRAY_Z = 27.4  # The axis of the rocket on the tray, right above it.
HINGE = (12.0, 0.5 * (BORE_Z + TRAY_Z))  # (y, z) of the tray's, as far from the one axis as from the other.
TIP = 2 * math.atan2(HINGE[1] - BORE_Z, HINGE[0])  # What the tray turns, from +Y toward +Z.
SLEEVE_OPEN = math.radians(130)  # What the sleeve turns, the same way.
BORE, WALL = 4.8, 6.0
FRONT, CHAMBER, REAR = 66.0, 26.0, -48.0  # The breech runs from -CHAMBER to CHAMBER.
C = (0, 0, BORE_Z)

FRAME, SLEEVE, TRAY, ROCKET, FOLDED, SPRUNG = range(6)  # The last two are the rocket's fins, before and after it's fired.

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


# ---- Shapes this needs ----

def around(center, radius, degrees):
    a = math.radians(degrees)
    return center[0] + radius * math.cos(a), center[1] + radius * math.sin(a)


def arc(center, r0, r1, a0, a1, steps=40):
    """A cross-section [(y, z)]: part of a ring, from angle a0 to a1 in degrees, from +Y toward +Z."""
    angles = [a0 + (a1 - a0) * i / steps for i in range(steps + 1)]
    return [around(center, r1, a) for a in angles] + [around(center, r0, a) for a in reversed(angles)]


def band(x0, x1, r0, r1, center=C, slot="Metal", bevel=0.08, segments=72):
    finish(lathe([(x0, r0), (x0, r1), (x1, r1), (x1, r0)], "x", center, segments, closed=True), slot, bevel)


def radial_bolts(x, radius, angles, center=(0, BORE_Z), size=0.42, slot="Metal"):
    """Hexagon heads round a band."""
    for degrees in angles:
        a = math.radians(degrees)
        out, along = Vector((0, math.cos(a), math.sin(a))), Vector((0, -math.sin(a), math.cos(a)))
        middle = Vector((x, *center)) + out * radius
        rings = [[tuple(middle + out * h + Vector((1, 0, 0)) * r * math.cos(k * math.pi / 3) + along * r * math.sin(k * math.pi / 3)) for k in range(6)]
                 for h, r in ((-0.15, size), (0.2, size), (0.3, size * 0.8))]
        finish(loft(rings), slot)


# ---- The rocket, where it lies on the tray. Its fins are springs of sheet metal: rolled round it until it's fired ----

R = (0, 0, TRAY_Z)
RY = (0, TRAY_Z)
gun.piece = ROCKET
finish(lathe([(-21.2, 3.4), (-20.8, 4.0), (-20.2, 4.12), (-11.2, 4.12), (-11.0, 4.3), (-3.05, 4.3), (-2.95, 4.2), (-2.75, 4.2), (-2.65, 4.3),
              (7.6, 4.3), (7.7, 4.18), (8.0, 4.18), (8.1, 4.3), (9.6, 4.3), (9.8, 4.1), (10.4, 4.1)], "x", R, 72), "Shell", 0, smooth_angle=30)
finish(lathe([(10.3, 3.9), (10.4, 4.26), (12.2, 4.22), (14.4, 4.0), (16.4, 3.66), (18.2, 3.2), (19.8, 2.66), (21.0, 2.14), (21.3, 1.98), (21.3, 1.2)], "x", R, 72), "Accent", 0, smooth_angle=30)
finish(lathe([(21.2, 1.7), (21.25, 2.0), (21.8, 2.02), (21.9, 1.75), (22.9, 1.45), (23.0, 1.15), (24.2, 1.0), (24.7, 0.7), (24.8, 0.2)], "x", R, 48), "Metal", 0, [
    rod("y", (-3, 3), 0.22, (22.4, 0, TRAY_Z), 0, 16), rod("z", (TRAY_Z - 3, TRAY_Z + 3), 0.22, (22.4, 0, 0), 0, 16)])  # The fuze, with holes for its key.
finish(lathe([(-20.6, 3.0), (-21.6, 2.4), (-22.4, 1.9), (-23.2, 2.2), (-25.0, 3.1), (-25.0, 2.8), (-23.2, 1.9), (-22.4, 1.5), (-21.0, 1.6)], "x", R, 56, closed=True), "Metal", 0.03)
finish(rod("x", (-21.4, -20.9), 1.8, R, 0.05, 32), "Polymer")
for x0, x1, r, slot in ((-10.6, -9.7, 4.38, "Metal"), (-1.4, -0.2, 4.34, "Accent"), (8.7, 9.3, 4.4, "Metal")):
    band(x0, x1, 4.1, r, R, slot, 0.03)
finish(section(arc(RY, 4.2, 4.42, 200, 232, 10), (0.8, 6.4)), "Metal", 0.04)  # A hatch over the igniter, and its screws.
radial_bolts(1.4, 4.36, (204, 228), RY, 0.24)
radial_bolts(5.8, 4.36, (204, 228), RY, 0.24)
finish(section(arc(RY, 4.2, 4.5, 20, 34, 6), (-9.2, 7.2)), "Metal", 0.05)  # The cable from fuze to motor, under its cover.
radial_bolts(-10.15, 4.34, range(15, 360, 30), RY, 0.2)
for x, words, size in ((3.4, "HE 102", 1.5), (-4.0, "LOT 7-31", 0.85)):
    text(words, size, x, TRAY_Z - 0.36 * size, -4.37)
    parts[-1].data.materials[0] = MATERIALS["Polymer"]  # Dark, on the pale body.

FINS = [45 + 90 * i for i in range(4)]
FIN_ARC = 74.0  # Degrees of the body each covers when rolled up.


def fin(at, sprung):
    """One fin: the same sheet, curved as the body is, either lying on it or turned out about its root."""
    root = around(RY, 4.42, at)
    steps, rings = 10, []
    for i in range(steps + 1):
        t = i / steps
        degrees = at + FIN_ARC * t
        inner, outer = Vector(around(RY, 4.33, degrees)), Vector(around(RY, 4.56, degrees))
        if sprung:  # Straight out: its chord makes this angle with the radius when it lies flat.
            a = -math.radians(90 + FIN_ARC / 2)
            turn = lambda p: Vector(root) + Matrix.Rotation(a, 2) @ (p - Vector(root))
            inner, outer = turn(inner), turn(outer)
        x0, x1 = -20.0, -12.0 - 3.6 * t  # Swept.
        rings.append([(x0, *inner), (x1, *inner), (x1, *outer), (x0, *outer)])
    finish(loft(rings), "Metal", 0.03)


for gun.piece, sprung in ((ROCKET, None), (FOLDED, False), (SPRUNG, True)):
    for at in FINS:
        if sprung is None:  # The hinges.
            for x0, x1 in ((-20.1, -18.4), (-16.9, -15.1), (-13.6, -11.9)):
                finish(rod("x", (x0, x1), 0.3, (0, *around(RY, 4.36, at - 2)), 0.05, 16), "Metal")
        else:
            fin(at, sprung)
gun.piece = SPRUNG
finish(lathe([(-24.8, 2.7), (-22.6, 1.5), (-22.5, 0.01)], "x", R, 32), "Flame")


# ---- The breech's sleeve, shut: its slot faces the right wall and down ----

gun.piece = SLEEVE
SLOT = (38 - 130, 165 - 130)
finish(section(arc((0, BORE_Z), 4.86, 5.84, SLOT[1], SLOT[0] + 360, 72), (-CHAMBER + 0.1, CHAMBER - 0.1)), "Shell", 0.12, [
    # Shallow panels on top, between ribs.
    section(arc((0, BORE_Z), 5.66, 7, 62, 148, 24), (x0, x1)) for x0, x1 in ((-21.5, -10.5), (-8.5, 6), (12, 21.5))], smooth_angle=25)
for x0, x1 in ((-25.6, -23.2), (8.0, 10.2), (23.2, 25.6)):
    finish(section(arc((0, BORE_Z), 5.7, 5.98, SLOT[1] + 3, SLOT[0] + 357, 64), (x0, x1)), "Metal", 0.06)
finish(section(arc((0, BORE_Z), 5.6, 5.92, 100, 112, 8), (-7.5, 5)), "Accent", 0.04)
for i in range(6):  # Where a thumb can turn it if it sticks.
    finish(section(arc((0, BORE_Z), 5.5, 6.0, 66 + i * 5, 68.2 + i * 5, 3), (13, 20.5)), "Polymer", 0.05)


# ---- The tray: two spring clips on a shaft along the hinge ----

gun.piece = TRAY
HY, HZ = HINGE
finish(rod("x", (-19.5, 13.5), 0.75, (0, HY, HZ), 0.1, 32), "Metal")
for x0, x1 in ((-17.4, -13.6), (3.9, 7.3)):
    finish(section(arc(RY, 4.46, 5.1, -14, 104, 32), (x0, x1)), "Metal", 0.12, [
        section(arc(RY, 4, 6, 8 + 32 * i, 26 + 32 * i, 8), (x0 + 1.0, x1 - 1.0)) for i in range(3)])
    finish(section(arc(RY, 4.36, 4.52, -12, 102, 30), (x0 + 0.25, x1 - 0.25)), "Polymer", 0.03)
    finish(section([around(RY, 5.0, -13), around(RY, 5.0, 14), (8.4, 26.3), (HY + 1.3, HZ + 1.2), (HY + 1.4, HZ - 0.6), (HY, HZ - 1.45), (HY - 1.4, HZ - 0.5), (8.0, 23.4)], (x0 + 0.5, x1 - 0.5)),
           "Body", 0.22, [rod("x", (x0 - 1, x1 + 1), 0.75, (0, HY, HZ), 0, 28), rod("x", (x0 - 1, x1 + 1), 0.8, (0, 8.6, 24.8), 0, 24)], segments=3)
    band(x0 + 0.1, x1 - 0.1, 0.7, 1.55, (0, HY, HZ), "Metal", 0.1, 40)
    tip = around(RY, 4.85, 104)
    finish(rod("x", (x0 + 0.3, x1 - 0.3), 0.42, (0, *tip), 0.1, 20), "Accent")
finish(section([(8.9, 24.0), (9.9, 23.2), (10.7, 24.2), (9.6, 25.2)], (-14.2, 4.6)), "Body", 0.2)  # What ties the two together.


# ---- Breech: a trough, open at the top, between two collars ----

gun.piece = FRAME
trough = [(-9.0, 9.4), (-5.6, 4.6), (5.6, 4.6), (9.0, 9.4), (9.0, 16.2), (7.9, 17.6), (-7.6, 19.0), (-9.0, 17.6)]
panel = lambda ys: side([(-22, 8.6), (13, 8.6), (16.5, 11), (16.5, 16.0), (-19.5, 16.0), (-22, 14)], ys)
windows = [side([(-17.5 + i * 8.2, 11.4), (-12.2 + i * 8.2, 11.4), (-10.6 + i * 8.2, 14.6), (-15.9 + i * 8.2, 14.6)], ys) for i in range(4) for ys in ((-12, -4), (4, 12))]
finish(section(trough, (-CHAMBER - 1, CHAMBER + 1)), "Body", 0.3, [
    rod("x", (-60, 60), 6.04, C, 0, 96), box((-60, 60), (-6.5, 6.3), (BORE_Z, 40)), panel((-12, -8.72)), panel((8.72, 12))] + windows, segments=3)
for ys in ((-9.05, -8.6), (8.6, 9.05)):
    for x, z in ((-20.4, 9.8), (-18.6, 15.2), (13.0, 9.8), (15.2, 15.0)):
        screw("y", (x, -8.72 if ys[0] < 0 else 8.72, z), -1 if ys[0] < 0 else 1, 0.5)
collar = [(-9.7, 9.0), (-6.0, 3.9), (6.0, 3.9), (9.7, 9.0), (9.7, 17.4), (6.4, 21.4), (-6.4, 21.4), (-9.7, 18.2)]
for x0, x1 in ((-CHAMBER - 4, -CHAMBER), (CHAMBER, CHAMBER + 4)):
    finish(section(collar, (x0, x1)), "Metal", 0.35, [rod("x", (-60, 60), 5.3 if x0 < 0 else 5.9, C, 0, 80), rod("x", (x1 - 0.6, x1 + 3) if x0 < 0 else (x0 - 3, x0 + 0.6), 6.1, C, 0, 80)], segments=3)
    middle = 0.5 * (x0 + x1)
    for y, z in ((-7.6, 8.4), (7.6, 8.4), (-7.9, 17.6), (7.9, 17.0)):
        screw("x", (x0 if x0 < 0 else x1, y, z), -1 if x0 < 0 else 1, 0.75)
    finish(rod("z", (21.2, 21.9), 0.75, (middle, 0, 0), 0.12, 6), "Polymer")

# The tray's hinge, on the right wall, and the spring that throws it.
for x0, x1 in ((-21.6, -19.0), (12.2, 14.8)):
    finish(section([(7.4, 10.6), (9.6, 10.6), (12.6, 17.0), (13.7, 20.4), (13.4, 22.0), (12.0, 22.6), (10.6, 22.0), (8.4, 17.2), (7.4, 16.8)], (x0, x1)), "Body", 0.3, [
        rod("x", (x0 - 1, x1 + 1), 0.85, (0, HY, HZ), 0, 28)], segments=3)
    finish(rod("x", (x0 - 0.35, x1 + 0.35), 1.1, (0, HY, HZ), 0.15, 6), "Metal")
    screw("y", (0.5 * (x0 + x1), 9.7, 12.2), 1, 0.5)
turns = 9
finish(tube([(-12.4 + 14.6 * i / (turns * 8), *around(HINGE, 1.35, 45 * i)) for i in range(turns * 8 + 1)], 0.2, 8, 2), "Metal")
finish(rod("x", (-18.6, 11.8), 1.0, (0, 10.8, 13.2), 0.2, 32), "Metal")  # The damper that stops it, under the hinge.
finish(rod("x", (-16, 2), 1.4, (0, 10.8, 13.2), 0.25, 40), "Polymer")
for x in (-18, 11.2):
    finish(box((x - 0.8, x + 0.8), (8.6, 11.6), (12.0, 14.4)), "Body", 0.25)
# The motor that turns the sleeve, on the left.
finish(section([(-10.7, 5.8), (-7.0, 5.0), (-7.0, 9.6), (-10.7, 9.4)], (-24, -8)), "Metal", 0.35, segments=3)
for i in range(7):
    finish(box((-22.8 + i * 1.5, -22.0 + i * 1.5), (-11.0, -10.4), (6.3, 9.0)), "Polymer", 0.08)
finish(tube([(-8.4, -9.4, 7.6), (-4, -10.2, 7.4), (4, -9.9, 6.2), (12, -8.2, 5.6), (17, -6.4, 4.8)], 0.42, 14, 8), "Polymer")
finish(rod("x", (-9, -6.8), 0.8, (0, -9.4, 7.6), 0.15, 24), "Metal")

# A guard ahead of the nose of the rocket on the tray.
guard = [(-6.0, 20.6), (6.0, 20.6), (6.6, 23.0), (6.6, 29.0), (3.8, 32.4), (-3.8, 32.4), (-6.6, 29.0), (-6.6, 23.0)]
finish(section(guard, (CHAMBER + 0.6, CHAMBER + 3.4)), "Body", 0.35, [rod("x", (0, 60), 3.6, R, 0, 64), side([(CHAMBER - 2, 24), (CHAMBER + 1.4, 24), (CHAMBER + 1.4, 40), (CHAMBER - 2, 40)], (-4.6, 4.6))], segments=3)
band(CHAMBER + 1.2, CHAMBER + 3.8, 3.4, 4.1, R, "Metal", 0.12)
for y in (-5.4, 5.4):
    screw("x", (CHAMBER + 3.4, y, 23.4), 1, 0.45)
finish(section([(-6.9, 24.0), (-6.4, 24.0), (-6.4, 28.0), (-6.9, 28.0)], (CHAMBER + 1.1, CHAMBER + 2.9)), "Accent", 0.05)


# ---- Tube ----

wall = [(CHAMBER + 0.6, BORE), (CHAMBER + 0.6, WALL - 0.15), (FRONT - 5, WALL - 0.15), (FRONT - 5, BORE)]
finish(lathe(wall, "x", C, 96, closed=True), "Shell", smooth_angle=25)
band(CHAMBER + 4, CHAMBER + 5.6, 5.7, 7.1, slot="Metal", bevel=0.2)
radial_bolts(CHAMBER + 4.8, 7.1, range(0, 360, 45), size=0.5)
band(CHAMBER + 6.2, CHAMBER + 7.2, 5.7, 5.95, slot="Accent", bevel=0.03)
# A heat shield, standing off it on ribs.
SHIELD = (CHAMBER + 8.4, FRONT - 13.4)
holes = []
for row, degrees in enumerate((180, 145, 110, 35, 0)):
    for i in range(4):
        x = SHIELD[0] + 1.6 + i * 4.0 + (0.9 if row % 2 else 0)
        holes.append(section(arc((0, BORE_Z), 6, 9, degrees - 8.5, degrees + 8.5, 6), (x, x + 2.3)))
finish(section(arc((0, BORE_Z), 6.55, 6.95, -28, 208, 72), SHIELD), "Polymer", 0.08, holes, smooth_angle=25)
for x in (SHIELD[0] + 0.5, SHIELD[1] - 1.3):
    finish(section(arc((0, BORE_Z), 5.7, 6.6, -26, 206, 60), (x, x + 0.8)), "Metal", 0.05)
    radial_bolts(x + 0.4, 6.95, (-20, 72, 90, 200), size=0.32)
# The clamp that carries the fore-end, and the muzzle.
finish(section(arc((0, BORE_Z), 5.75, 7.3, -60, 240, 72), (FRONT - 12.6, FRONT - 8.8)), "Metal", 0.2, segments=3)
finish(section([(-3.4, 2.6), (3.4, 2.6), (4.4, 8.6), (-4.4, 8.6)], (FRONT - 12.4, FRONT - 9.0)), "Metal", 0.3, [rod("x", (0, 80), 5.8, C, 0, 64)], segments=3)
radial_bolts(FRONT - 10.7, 7.3, (0, 60, 120, 180), size=0.5)
band(FRONT - 7.8, FRONT - 6.2, 5.7, 6.0, slot="Accent", bevel=0.03)
muzzle = [(FRONT - 5.6, 5.7), (FRONT - 5.6, 6.6), (FRONT - 5.0, 7.0), (FRONT - 1.0, 7.0), (FRONT, 6.5), (FRONT, 5.5), (FRONT - 1.6, BORE), (FRONT - 5.6, BORE)]
finish(lathe(muzzle, "x", C, 96, closed=True), "Metal", 0.1, [
    section(arc((0, BORE_Z), 6.5, 8, a - 5, a + 5, 4), (FRONT - 4.2, FRONT - 1.6)) for a in range(0, 360, 30)], smooth_angle=25)


# ---- The cone behind, with a ring of lugs that hold it ----

cone = [(-CHAMBER - 3.6, 4.6), (-CHAMBER - 3.6, 6.2), (-34.6, 6.0), (-35.6, 5.5), (-37.6, 5.7), (-46.4, 9.6), (-47.4, 9.9), (REAR, 9.75), (REAR, 9.2), (-46.8, 9.0), (-37.8, 4.9), (-35.6, 4.3)]
finish(lathe(cone, "x", C, 96, closed=True), "Metal", 0.08, smooth_angle=30)
for i in range(4):
    band(-34.3 + i * 1.05, -33.75 + i * 1.05, 5.6, 6.9, slot="Metal", bevel=0.06)
for a in range(0, 360, 60):
    finish(section(arc((0, BORE_Z), 5.9, 7.2, a - 11, a + 11, 8), (-34.6, -30.4)), "Metal", 0.15)
for i in range(12):  # Stiffeners along it.
    a = math.radians(15 + 30 * i)
    out, along = Vector((0, math.cos(a), math.sin(a))), Vector((0, -math.sin(a), math.cos(a)))
    rings = []
    for t in (-0.16, 0.16):
        rings.append([(x, *(Vector(C) + out * r + along * t)[1:]) for x, r in ((-37.4, 5.4), (-37.4, 6.2), (-46.6, 10.0), (-46.6, 9.3))])
    finish(loft(rings), "Metal", 0.05)
band(-41.2, -40.2, 6.7, 7.75, slot="Accent", bevel=0.05)


# ---- Shoulder rest, under the breech ----

rest = [(-10, 6), (-12.4, 1.6), (-20, -1.2), (-31.0, -2.6), (-36.2, -1.4), (-37.4, 1.0), (-36.4, 5.2), (-33.2, 6.2), (-28, 5.4), (-24, 6)]
finish(side(rest, (-3.0, 3.0)), "Body", 0.5, [side([(-19.5, 1.4), (-31, -0.2), (-34, 0.8), (-34, 3.4), (-29, 3.2), (-20, 3.8)], (-6, 6))], segments=4)
finish(side([(-15.5, -0.8), (-20.4, -2.4), (-31.2, -3.9), (-37.4, -2.4), (-38.4, 0.6), (-36.6, 0.4), (-35.6, -1.0), (-31, -2.2), (-20, -0.8), (-16, 0.4)], (-3.7, 3.7)), "Polymer", 0.55, segments=4)
for i in range(6):
    finish(side([(-21.4 - i * 1.7, -2.4 - i * 0.24), (-22.3 - i * 1.7, -2.52 - i * 0.24), (-22.3 - i * 1.7, -3.1 - i * 0.24), (-21.4 - i * 1.7, -2.98 - i * 0.24)], (-3.3, 3.3)), "Polymer", 0.12)
finish(section([(-3.4, 3.2), (3.4, 3.2), (5.4, 5.4), (-5.4, 5.4)], (-CHAMBER - 0.4, 26)), "Body", 0.25)  # The keel that ties it all together.


# ---- Grip, trigger and receiver: the grip as the rifle's ----

finish(side([(-13, 5.0), (-12, -0.6), (-8.6, -2.8), (7.4, -2.8), (12, 0.2), (30, 0.2), (30, 5.0)], (-3.1, 3.1)), "Body", 0.3, [
    side([(-9.6, 0.4), (-7.8, -1.2), (6.6, -1.2), (10.4, 1.3), (25, 1.3), (25, 3.4), (-9.6, 3.4)], ys) for ys in ((-5, -2.96), (2.96, 5))], segments=3)
grip = [(-5.4, -2.4), (2.3, -2.4), (2.0, -4.2), (0.9, -5.6), (1.0, -7.2), (0.0, -8.4), (0.0, -10.0), (-1.2, -11.6),
        (-1.7, -14.2), (-8.6, -14.8), (-8.4, -12.5), (-6.9, -8.5), (-6.4, -5.2), (-7.6, -3.4)]
finish(side(grip, (-1.75, 1.75)), "Polymer", 0.85, segments=5)
for ys in ((-1.92, -1.66), (1.66, 1.92)):  # Rough panels on it.
    for i in range(8):
        z = -5.4 - i * 1.0
        shift = 0.22 * i
        finish(side([(-5.6 - shift, z), (-1.0 - shift, z + 0.25), (-1.0 - shift, z - 0.25), (-5.6 - shift, z - 0.5)], ys), "Polymer", 0.06)
finish(side([(-9.0, -14.5), (-1.5, -13.9), (-1.7, -14.9), (-8.8, -15.5)], (-1.9, 1.9)), "Metal", 0.2)
guard = [(1.8, -2.6), (1.4, -5.6), (2.6, -7.2), (8.4, -7.2), (9.8, -5.4), (9.8, -1.6)]
hole = [(2.5, -2.0), (2.2, -5.4), (3.0, -6.6), (8.0, -6.6), (9.1, -5.2), (9.1, -1.2)]
finish(side(guard, (-1.0, 1.0)), "Metal", 0.14, [side(hole, (-3, 3))])
finish(side([(3.5, -2.2), (5.0, -2.2), (4.6, -3.6), (4.8, -5.0), (5.5, -5.9), (4.9, -6.1), (4.1, -5.1), (3.7, -3.7)], (-0.55, 0.55)), "Accent", 0.16)
finish(rod("y", (-3.6, -2.9), 0.9, (-4.5, 0, 0.6), 0.12, 28), "Metal")  # The safety, and its lever.
finish(side([(-4.9, 0.2), (-4.1, 0.2), (-1.6, 1.0), (-1.7, 1.6), (-4.7, 1.1)], (-3.85, -3.5)), "Accent", 0.1)
for x, z in ((-10.6, 1.0), (8.6, 0.4), (26.8, 1.6), (26.8, 3.8)):
    finish(rod("y", (-3.3, 3.3), 0.5, (x, 0, z), 0.08, 24), "Metal")

# ---- Fore-end: where the left hand holds the rifle's, under the tube and clear of it ----

finish(section(symmetric([(1.8, -0.2), (3.1, 1.2), (3.1, 3.2), (2.3, 3.8)]), (28, 56)), "Polymer", 0.4, [
    box((32.4 + i * 1.9, 33.2 + i * 1.9), ys, (0.6, 4.2)) for i in range(12) for ys in ((-5, -2.85), (2.85, 5))], segments=3)
finish(section(symmetric([(2.0, -0.4), (3.5, 1.0), (3.5, 3.5), (2.6, 4.0)]), (FRONT - 13, 58.0)), "Metal", 0.25)
finish(side([(23, 4.6), (23, 0.6), (30, 0.6), (30, 3.6), (26, 4.6)], (-3.35, 3.35)), "Metal", 0.2)
for x, z in ((-34.8, 5.6), (56.4, -0.6)):  # Loops for a sling.
    finish(lathe([(-0.28, 0.75), (-0.28, 1.25), (0.28, 1.25), (0.28, 0.75)], "y", (x, 0, z - 0.6), 28, closed=True), "Metal", 0.08)


# ---- Sight, on the upper left, ahead of the head and of where the hand brings the next rocket ----

SX, SY, SZ = 20.8, -12.8, 28.4
finish(section([(-8.8, 16.6), (-7.0, 18.4), (-8.6, 22.6), (-10.4, 26.4), (-14.2, 26.4), (-14.2, 24.2), (-11.0, 21.4)], (SX - 4, SX + 4)), "Metal", 0.3, [
    rod("x", (SX - 9, SX + 9), 0.9, (0, -11.2, 24.2), 0, 28)], segments=3)
finish(section([(SY - 3.4, SZ - 2.6), (SY + 2.4, SZ - 2.6), (SY + 3.4, SZ - 1.4), (SY + 3.4, SZ + 2.0), (SY + 2.0, SZ + 3.4), (SY - 2.0, SZ + 3.4), (SY - 3.4, SZ + 2.0)], (SX - 8, SX + 8)), "Body", 0.35, [
    rod("x", (SX - 14, SX + 14), 2.35, (0, SY, SZ + 0.3), 0, 56), side([(SX - 5.5, SZ - 1.2), (SX + 5.5, SZ - 1.2), (SX + 5.5, SZ + 1.6), (SX - 5.5, SZ + 1.6)], (SY - 6, SY - 3.2))], segments=3)
at = (0, SY, SZ + 0.3)
finish(lathe([(SX - 12.6, 2.1), (SX - 12.6, 3.0), (SX - 11.6, 3.25), (SX - 7.8, 3.0), (SX - 7.8, 2.1)], "x", at, 64, closed=True), "Polymer", 0.05)
for i in range(4):
    band(SX - 11.2 + i * 0.75, SX - 10.8 + i * 0.75, 2.9, 3.35, at, "Polymer", 0.05, 56)
finish(lathe([(SX + 7.8, 2.2), (SX + 7.8, 3.1), (SX + 11.0, 3.4), (SX + 12.2, 3.4), (SX + 12.2, 2.9), (SX + 10.4, 2.6), (SX + 10.4, 2.2)], "x", at, 64, closed=True), "Metal", 0.05)
lens(SX - 11.4, 2.1, 0.3, -1, SY, SZ + 0.3, 56, 10)
lens(SX + 10.4, 2.6, 0.35, 1, SY, SZ + 0.3, 56, 10)
finish(knurled("z", (SZ + 3.2, SZ + 4.4), 1.25, (SX + 1.5, SY, 0), 28, 0.08), "Metal")
finish(rod("z", (SZ + 4.3, SZ + 4.6), 0.5, (SX + 1.5, SY, 0), 0.06, 20), "Polymer")
finish(knurled("y", (SY - 4.6, SY - 3.1), 1.1, (SX - 1.5, 0, SZ + 0.2), 24, 0.08), "Metal")
for x in (SX - 6.6, SX + 6.6):
    for z in (SZ - 1.0, SZ + 1.6):
        screw("y", (x, SY - 3.4, z), -1, 0.3)

# ---- Lettering ----

text("SWEEP SNIPE", 1.15, 21.8, 1.9, -2.985)
text("B1 / 102", 1.0, 5.4, 1.4, -2.985)
text("KEEP CLEAR", 1.05, 11.4, 9.3, -8.745)

# ---- One mesh, textures and files ----

whole = join(parts, "Launcher")
unwrap(whole)
os.makedirs(OUT, exist_ok=True)
if "--no-bake" not in ARGS:
    bake(whole, "T_Launcher", OUT, TEXTURE_SIZE)
whole = complete(whole, "Launcher")


def pieces(numbers, name, move=None):
    copies = [separate(whole, number, f"{name}_{number}") for number in numbers]
    if move:
        for copy in copies:
            copy.data.transform(move)
    return copies


def turned(center, angle):
    """About an axis along X through (y, z), from +Y toward +Z. Blender's Y is the other way round, so the turn is too."""
    middle = Vector((0, -center[0], center[1]))
    return Matrix.Translation(middle) @ Matrix.Rotation(-angle, 4, "X") @ Matrix.Translation(-middle)


models = {
    "SM_Launcher_Frame": pieces([FRAME], "f"),
    "SM_Launcher_Sleeve": pieces([SLEEVE], "s"),
    "SM_Launcher_Tray": pieces([TRAY], "t"),
    "SM_Launcher_Rocket": pieces([ROCKET, FOLDED], "r"),
    "SM_Launcher": pieces([FRAME, SLEEVE, TRAY, ROCKET, FOLDED], "w") + pieces([ROCKET, FOLDED], "c", turned(HINGE, TIP)),
    "SM_Rocket": pieces([ROCKET, SPRUNG], "g", Matrix.Translation((0, 0, -TRAY_Z))),
}
bpy.data.objects.remove(whole)
for name in models:
    models[name] = join(models[name], name) if len(models[name]) > 1 else models[name][0]
    models[name].name = models[name].data.name = name
    describe(models[name])


def only(*names):
    for name, model in models.items():
        model.hide_render = name not in names


if "--preview" in ARGS:
    folder = ARGS[ARGS.index("--preview") + 1]
    only("SM_Launcher")
    preview(folder, (
        ("left", (75, -200, 62), (9, 0, 13), 34), ("right", (75, 200, 62), (9, 0, 13), 34),
        ("breech", (20, -75, 62), (-2, 0, 17), 44), ("hinge", (-10, 80, 55), (-2, 0, 17), 44),
        ("front", (150, -75, 55), (15, 0, 14), 34), ("rear", (-125, -70, 60), (0, 0, 13), 40),
        ("eye", (-68, -26, 39), (32, -26, 39), 90),
    ))
    # Half-way through feeding: open, with the rocket on its way in.
    only("SM_Launcher_Frame", "SM_Launcher_Sleeve", "SM_Launcher_Tray", "SM_Launcher_Rocket")
    for name, center, angle in (("Sleeve", (0, BORE_Z), SLEEVE_OPEN), ("Tray", HINGE, 0.55 * TIP), ("Rocket", HINGE, 0.55 * TIP)):
        models[f"SM_Launcher_{name}"].matrix_world = turned(center, angle)
    preview(folder, (("feeding", (45, -60, 62), (0, 0, 18), 44), ("feeding_front", (110, -8, 45), (0, 0, 18), 24)))
    for model in models.values():
        model.matrix_world = Matrix()
    only("SM_Rocket")
    preview(folder, (("rocket", (45, -70, 32), (0, 0, 0), 40),))
    only("SM_Launcher")
for model in models.values():
    to_metres(model)
for name, model in models.items():
    export(model, OUT, name)
    model.hide_set(name != "SM_Launcher")
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Launcher.blend"), compress=True)
print("LAUNCHER: written to", OUT)
