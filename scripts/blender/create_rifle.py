"""Model the rifle and bake its textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_rifle.py -- [--no-bake] [--preview DIR]

Writes to etc/art/rifle: SM_Rifle.glb (the whole rifle), the same rifle in the pieces the reload moves (SM_Rifle_Frame.glb,
SM_Rifle_Bolt.glb and SM_Rifle_Magazine.glb, all with the rifle's origin), SM_Rifle_ViewFrame.glb (the frame in first
person, with a longer stock), T_Rifle_Mask.png (R ambient occlusion, G edge
wear, B grain), T_Rifle_Normal.png (surface grain, OpenGL green) and Rifle.blend (to look at; edits there are lost on the
next run).
Then run scripts/editor/create_rifle.py in the Unreal editor to import them.

An original long-range rifle, about 1.4 m long, with the proportions of a modern chassis rifle: a receiver and handguard
in one piece, a skeleton stock and a low scope. Everything below is in Unreal's axes and centimetres: +X forward,
+Y right, +Z up, origin at the grip. Material slots: Body (tan coated chassis and
barrel), Optic (the scope, a darker tan), Metal, Polymer, Marking (lettering and gilt rings), Screen (the thermal display)
and Lens (scope glass).
"""

import math
import os
import sys

from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gun_parts as gun
from gun_parts import *

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "etc", "art", "rifle")
OUT = os.path.normpath(OUT)
TEXTURE_SIZE = 4096
BARREL_Z = 4.5
SCOPE_Z = 14.0

# The held-out rifle in first person would show where its stock ends, so there the stock is longer: everything behind
# VIEW_STOCK_FROM, which crosses only plain faces, moves back by VIEW_STOCK_EXTRA. It keeps the same UVs and textures.
VIEW_STOCK_FROM = -22.0
VIEW_STOCK_EXTRA = 19.5

# Which piece each part belongs to.
FRAME, BOLT, MAGAZINE = range(3)
PIECES = {FRAME: "SM_Rifle_Frame", BOLT: "SM_Rifle_Bolt", MAGAZINE: "SM_Rifle_Magazine"}

add_materials((
    ("Body", (0.30, 0.185, 0.115), 0.2, 0.42),
    ("Optic", (0.17, 0.115, 0.078), 0.2, 0.45),
    ("Metal", (0.07, 0.07, 0.075), 1.0, 0.38),
    ("Polymer", (0.018, 0.018, 0.020), 0.0, 0.7),
    ("Marking", (0.62, 0.42, 0.16), 0.3, 0.4),
    ("Screen", (0.05, 0.5, 0.1), 0.0, 0.2),
    ("Lens", (0.05, 0.04, 0.10), 1.0, 0.03),
))


# ---- Shapes this rifle needs ----

def fillet(points, radius, steps=4):
    """Rounds the corners of an outline. A point can carry a radius of its own: (x, z, radius)."""
    result = []
    for i, point in enumerate(points):
        p = Vector(point[:2])
        before, after = Vector(points[i - 1][:2]) - p, Vector(points[(i + 1) % len(points)][:2]) - p
        r = min(point[2] if len(point) > 2 else radius, before.length * 0.48, after.length * 0.48)
        if r < 0.02:
            result.append(tuple(p))
            continue
        a, b = p + before.normalized() * r, p + after.normalized() * r
        for s in range(steps + 1):
            t = s / steps
            result.append(tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * p + t * t * b))
    return result


def slot(x, z, half_height, y=(-6, 6), rake=0.0, steps=8):
    """A slot with round ends, cut across Y."""
    h = half_height
    points = []
    for center, start in ((x[1] - h, -90), (x[0] + h, 90)):
        for i in range(steps + 1):
            a = math.radians(start + 180 * i / steps)
            points.append((center + h * math.cos(a) + rake * h * math.sin(a), z + h * math.sin(a)))
    return side(points, y)


def hole(x, z, radius, y=(-6, 6)):
    return rod("y", y, radius, (x, 0, z), 0, 32)


def both(profile, y):
    """The same outline on the left and the right side, between two distances from the middle."""
    return [side(profile, (-y[1], -y[0])), side(profile, y)]


def smooth(keys, steps=5):
    """Catmull-Rom through tuples of numbers."""
    keys = [Vector(k) for k in keys]
    keys = [2 * keys[0] - keys[1]] + keys + [2 * keys[-1] - keys[-2]]
    result = []
    for i in range(1, len(keys) - 2):
        a, b, c, d = keys[i - 1:i + 3]
        for s in range(steps):
            t = s / steps
            result.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return result + [keys[-2]]


def picatinny(x, z, slot_name="Body", facing=1, across="z", at=0.0):
    """A cross-slotted rail. z is its foot, facing which way it stands along the axis across."""
    def turn(points):
        return [(at + a, z + facing * h) if across == "z" else (z + facing * h, at + a) for a, h in points]
    finish(section(turn(symmetric([(0.95, -0.25), (0.95, 0.62)])), x), slot_name, 0.04)
    tooth = turn(symmetric([(0.95, 0.35), (1.28, 0.72), (1.28, 0.95), (0.95, 1.28)]))
    for i in range(int((x[1] - x[0]) + 0.45)):
        finish(section(tooth, (x[0] + i, x[0] + i + 0.55)), slot_name, 0.05, segments=2)


# ---- Upper receiver and handguard, one long extrusion ----

RAIL_Z = 8.35  # Foot of the top rail; it stands 1.28 high.


def upper(width):
    half = fillet([(0, 0.35, 0), (1.45, 0.35), (width, 1.75), (width, 5.7), (width - 0.45, 7.1), (1.35, 8.4), (0, 8.4, 0)], 0.35, 3)[1:-1]
    return symmetric(half)


cuts = [
    rod("x", (23, 70), 1.95, (0, 0, BARREL_Z), 0, 48),  # Tunnel for the barrel.
    side([(57.6, 12), (57.6, 8.6), (62.2, 5.4), (70, 5.4), (70, 12)], (-6, 6)),  # The nose, cut back above and below.
    side([(62.4, 3.4), (59.6, 0), (59.6, -3), (70, -3), (70, 3.4)], (-6, 6)),
    side(fillet([(9.2, 3.5), (21.4, 3.5), (21.4, 6.5), (20.6, 7.3), (10.0, 7.3), (9.2, 6.5)], 0.4), (-1.6, 6)),  # Ejection port, deep enough to show the chamber with the bolt back.
    side(fillet([(-14, 4.3, 0), (-1.9, 4.3), (-1.9, 7.0), (-14, 7.0, 0)], 0.7), (1.85, 6)),  # Channel the bolt handle runs in, tall enough to lift it.
    side(fillet([(21.0, 3.3), (26.4, 3.3), (27.2, 4.5), (26.4, 5.4), (21.0, 5.4)], 0.6), (-6, -2.72)),
    side(fillet([(-10.6, 2.1), (5.4, 2.1), (6.6, 3.4), (6.6, 5.3), (-9.4, 5.3), (-10.6, 4.1)], 0.5), (-6, -2.82)),
    side(fillet([(-10.6, 2.0), (7.2, 2.0), (7.2, 3.2), (-9.8, 3.2)], 0.4), (2.82, 6)),
]
for i in range(6):  # Three rows of slots along the handguard.
    x = 29.4 + i * 4.75
    cuts.append(slot((x, x + 3.7), BARREL_Z, 0.42))
    cuts.append(slot((x + 0.2, x + 2.0), 6.75, 0.36))
    cuts.append(slot((x + 2.5, x + 4.3), 6.75, 0.36))
    cuts.append(slot((x + 0.7, x + 3.0), 2.35, 0.36))
    cuts.append(section(fillet([(-0.4, -1), (0.4, -1), (0.4, 3), (-0.4, 3)], 0), (x + 0.2, x + 3.4)))  # Underneath.
rings_at = [(-12, 2.75), (-11.4, 2.92), (25.6, 2.92), (27.8, 2.62), (64, 2.62)]
finish(loft([[(x, y, z) for y, z in upper(w)] for x, w in rings_at]), "Body", 0.09, cuts, segments=2)
picatinny((-10.6, 57.4), RAIL_Z)
finish(rod("x", (24, 62.3), 1.94, (0, 0, BARREL_Z), 0, 48), "Polymer", 0, [rod("x", (20, 70), 1.75, (0, 0, BARREL_Z), 0, 48)])  # Dark lining.

# ---- Lower receiver, with the magazine well and the grip's tang ----

well = lambda: side([(7.15, 3), (18.95, 3), (18.95, -8.5), (7.15, -8.5)], (-2.12, 2.12))
lower = fillet([(-12, 1.6, 0), (-12, -0.6, 1.2), (-7.4, -2.5, 1.5), (5.2, -2.5, 0.8), (6.1, -5.4, 0.8), (7.4, -6.2, 0.6), (18.7, -5.4, 0.7), (21.4, -1.6, 1.4),
                (25.4, -0.2, 1.0), (25.4, 1.6, 0)], 0.5)
finish(side(lower, (-2.62, 2.62)), "Body", 0.14, [well()], segments=3)
# A thicker belt that sweeps from the well over the trigger to the back.
belt = fillet([(-11.2, 1.75), (-11.2, 0.0, 1.0), (-7.0, -1.5, 2.0), (3.2, -1.5, 2.2), (6.0, -4.9, 1.2), (18.3, -4.5, 0.8), (20.4, -1.4, 1.2), (23.6, 0.4, 0.8), (23.6, 1.75)], 0.4, 6)
pockets = []
for i in range(4):  # The well's ribs.
    for low, high in ((-1.75, 0.35), (-3.95, -2.25)):
        x = 7.9 + i * 2.75
        pockets += both(fillet([(x, low), (x + 2.2, low), (x + 2.2, high), (x, high)], 0.4), (2.72, 5))
finish(side(belt, (-2.92, 2.92)), "Body", 0.1, [well()] + pockets, segments=3)
finish(side(fillet([(6.0, -5.2), (6.3, -6.5), (19.0, -5.75), (18.9, -4.6)], 0.3), (-2.98, 2.98)), "Body", 0.14, [well()], segments=3)  # Lip.
for x, z, r in ((-9.4, 0.55, 0.5), (4.6, 0.55, 0.42), (22.3, 1.05, 0.5)):  # Take-down pins, through both sides.
    finish(rod("y", (-3.06, 3.06), r, (x, 0, z), 0.08, 28), "Metal", 0, [rod("y", ys, r * 0.5, (x, 0, z), 0, 6) for ys in ((-4, -2.9), (2.9, 4))])
screw("y", (-7.6, -2.82, 4.6), -1, 0.32)
for facing in (-1, 1):
    screw("y", (24.2, 2.92 * facing if facing > 0 else -2.72, 4.4), facing, 0.32)

# Safety lever on both sides, magazine release in front of the trigger guard.
finish(rod("y", (-3.3, 3.3), 0.62, (-2.4, 0, -0.35), 0.1, 32), "Metal")
for y in ((-3.62, -3.15), (3.15, 3.62)):
    finish(side(fillet([(-2.9, -0.8), (-2.3, 0.35), (1.3, 0.15), (1.5, -0.3), (1.1, -0.6), (-1.8, -0.9)], 0.3), y), "Metal", 0.09)
finish(side(fillet([(5.2, -4.4), (6.2, -4.6), (6.7, -7.0), (5.9, -7.3), (5.5, -6.4)], 0.25), (-0.9, 0.9)), "Metal", 0.1)

# ---- Bolt: the body in the port and the handle at the back of the receiver, swept back and down, with a round knob. It
# turns about the body's axis and slides back. ----

gun.piece = BOLT
finish(rod("x", (-3.2, 21.0), 1.62, (0, 0.55, 5.2), 0.12, 48), "Metal", 0,
       [lathe([(9.0, 0.32), (20.0, 0.32)], "x", (0, 0.55 + 1.72 * math.cos(math.radians(a)), 5.2 + 1.72 * math.sin(math.radians(a))), 16) for a in (-25, 15, 55)])
finish(lathe([(20.4, 1.62), (20.5, 1.76), (21.3, 1.76), (21.4, 1.5)], "x", (0, 0.55, 5.2), 48), "Metal")
finish(rod("y", (1.9, 3.9), 0.72, (-2.75, 0, 5.2), 0.1, 32), "Metal")
finish(tube([(-2.75, 3.6, 5.2), (-2.85, 5.0, 5.05), (-3.4, 6.4, 4.2), (-4.1, 7.5, 3.2), (-4.5, 8.1, 2.6)], 0.46, 20), "Metal")
finish(lathe([(-1.5, 0.5), (-1.35, 0.72), (-0.8, 1.0), (0.0, 1.2), (0.7, 1.12), (1.15, 0.8), (1.3, 0.4)], "y", (-4.8, 8.6, 2.2), 40), "Polymer")
gun.piece = FRAME

# ---- Grip, trigger, magazine ----

rings = []
for z, x, length, width, slope in smooth([(-1.9, -1.9, 4.2, 1.25, 0), (-3.3, -1.8, 3.2, 1.38, 0.06), (-5.2, -2.1, 2.8, 1.52, 0.1), (-8.0, -3.15, 2.8, 1.68, 0.1),
                                          (-10.6, -4.2, 2.95, 1.72, 0.06), (-12.8, -5.0, 3.2, 1.7, 0), (-13.6, -5.25, 3.2, 1.66, 0)], 4):
    ring = []
    for i in range(36):  # An oval with flattened sides, sloping with the grip.
        c, s = math.cos(math.radians(i * 10)), math.sin(math.radians(i * 10))
        px = length * math.copysign(abs(c) ** 0.85, c)
        ring.append((x + px, width * math.copysign(abs(s) ** 0.7, s), z + px * slope))
    rings.append(ring)
finish(loft(rings), "Polymer", 0.35, segments=4)
for s in (-1, 1):  # Raised panels to hold on to.
    for i in range(6):
        z = -5.6 - i * 1.05
        x = -2.3 - (-5.6 - z) * 0.4
        finish(loft([[(x + a, s * y, z + b + a * 0.1) for a, b in ((-1.45, -0.27), (1.45, -0.27), (1.45, 0.27), (-1.45, 0.27))] for y in (1.3, 1.62 + 0.022 * i)]), "Polymer", 0.12)
guard = fillet([(0.4, -2.2, 0), (0.7, -5.0, 0.8), (1.9, -6.45, 1.0), (5.0, -6.75, 0.8), (6.5, -6.3, 0.5), (6.5, -2.2, 0)], 0.5, 6)
opening = fillet([(1.0, -1.8, 0), (1.25, -4.8, 0.8), (2.2, -5.9, 1.0), (4.8, -6.2, 0.8), (5.5, -5.4, 0.7), (5.2, -1.8, 0)], 0.5, 6)
finish(side(guard, (-0.95, 0.95)), "Body", 0.12, [side(opening, (-3, 3))], segments=3)
trigger = fillet([(2.5, -1.9), (3.9, -1.9), (3.65, -3.2, 1.0), (3.75, -4.4, 1.0), (4.45, -5.25, 0.2), (4.05, -5.5, 0.2), (3.1, -4.7, 1.0), (2.8, -3.3, 1.0)], 0.2, 5)
finish(side(trigger, (-0.4, 0.4)), "Metal", 0.14, segments=3)

gun.piece = MAGAZINE
sides = lambda x0, x1, z0, z1: both(fillet([(x0, z0), (x1, z0), (x1, z1), (x0, z1)], 0.3), (1.9, 4))
finish(side(fillet([(7.35, -2.3), (18.75, -2.3), (18.75, -10.5), (7.35, -11.3)], 0.5), (-2.02, 2.02)), "Metal", 0.3, [
    box((7.9, 20), (-1.1, 1.1), (-4.0, -1)),  # Open top between the feed lips, showing the first round.
] + sides(8.5, 11.2, -10.2, -7.2) + sides(12.0, 14.3, -10.1, -7.1) + sides(15.1, 17.7, -9.9, -7.0), segments=3)
finish(side(fillet([(6.95, -11.0), (19.15, -10.2), (19.25, -11.2), (18.5, -11.8), (7.6, -12.5), (6.95, -12.0)], 0.35), (-2.35, 2.35)), "Polymer", 0.25, segments=3)
round_profile = [(8.2, 0.85), (8.3, 0.95), (8.6, 0.95), (8.7, 0.82), (8.9, 0.82), (9.1, 0.95), (14.6, 0.9), (15.2, 0.62), (15.9, 0.6), (17.2, 0.4), (18.2, 0.08)]
finish(lathe(round_profile, "x", (0, 0, -2.55), 32), "Metal")
gun.piece = FRAME

# ---- Stock: a tail behind the receiver, the hinge, an open frame, a cheek rest and a pad. The arms have to reach the grip
# with the pad on the shoulder. ----

tail = fillet([(-10.5, 6.6, 0), (-10.5, -1.3, 0.4), (-12.6, -1.5, 0.8), (-17.4, -1.3, 0.6), (-18.2, -0.6), (-18.2, 2.6, 0.6), (-16.4, 3.5, 1.5), (-13.4, 6.4, 1.2)], 0.4, 6)
finish(side(tail, (-2.1, 2.1)), "Body", 0.3, both(fillet([(-12.6, 0.0), (-16.8, 0.0), (-16.8, 1.9), (-14.6, 3.0), (-12.6, 4.8)], 0.5), (1.9, 5)), segments=3)
finish(rod("z", (-1.75, 3.6), 0.95, (-18.3, -1.35, 0), 0.15, 32), "Metal")  # Hinge.
finish(rod("y", (-2.4, 2.4), 0.8, (-12.0, 0, 1.3), 0.12, 36), "Polymer")  # Its release.
finish(knurled("y", (-2.6, -2.05), 0.62, (-12.0, 0, 1.3), 18, 0.05), "Metal")
frame = fillet([(-17.6, 3.3, 0.5), (-17.6, -1.0, 0.6), (-19.6, -2.6, 1.4), (-23.3, -2.9, 0.9), (-24.3, -3.8, 0.7), (-22.8, -4.5, 0.6), (-18.6, -4.7, 0.6), (-17.9, -5.8, 0.6),
                (-19.0, -7.4, 0.8), (-22.6, -8.6, 1.2), (-29.4, -8.6, 0.3), (-29.4, 4.9, 0.3), (-21.0, 4.7, 1.0)], 0.5, 6)
finish(side(frame, (-1.65, 1.65)), "Body", 0.2, [
    side(fillet([(-19.4, 2.9), (-19.4, -0.5), (-20.6, -1.3), (-22.4, -1.5), (-22.4, 2.9)], 0.8, 6), (-6, 6)),
    hole(-24.9, 1.6, 1.25), hole(-24.9, -1.5, 0.75),
    slot((-24.2, -19.3), -6.2, 0.75),
    side(fillet([(-28.4, -7.4), (-26.9, -7.4), (-26.9, 3.7), (-28.4, 3.7)], 0.5), (-6, -1.3)),
    side(fillet([(-28.4, -7.4), (-26.9, -7.4), (-26.9, 3.7), (-28.4, 3.7)], 0.5), (1.3, 6)),
], segments=3)
for z in (-5.6, -1.9, 1.8):
    for facing in (-1, 1):
        screw("y", (-27.65, 1.3 * facing, z), facing, 0.36)
finish(rod("y", (-2.0, 2.0), 0.7, (-25.4, 0, -5.4), 0.1, 32), "Polymer", 0, [rod("y", ys, 0.42, (-25.4, 0, -5.4), 0, 28) for ys in ((-3, -1.5), (1.5, 3))])  # Sling sockets.
# Cheek rest, on two posts with a clamp.
rings = []
for x, half, low, high in ((-12.6, 1.1, 6.7, 7.5), (-13.2, 1.55, 5.9, 8.0), (-15.0, 1.95, 4.6, 8.4), (-18.0, 2.1, 4.0, 8.55), (-25.6, 2.1, 4.9, 8.5), (-27.0, 1.95, 5.3, 8.3), (-27.5, 1.6, 5.7, 7.9)):
    rings.append([(x, y, z) for y, z in rounded(half, (low, high), min(half * 0.62, (high - low) * 0.48), 7)])
finish(loft(rings), "Polymer", 0.1, [side(fillet([(-18.8, 4.55), (-24.6, 5.25), (-24.6, 5.7), (-18.8, 5.2)], 0.2), ys) for ys in ((-4, -1.95), (1.95, 4))], smooth_angle=40)
for x in (-20.4, -24.0):
    finish(rod("z", (3.6, 6.4), 0.5, (x, 0, 0), 0.05, 24), "Metal")
finish(knurled("y", (1.5, 2.5), 0.85, (-23.4, 0, 3.75), 22), "Metal")
# Butt plate, spacer and pad: narrow, with rounded edges and a hollow face.
finish(loft([[(x, y, z) for y, z in rounded(1.95, (-9.0, 5.9), 1.0, 6)] for x in (-29.7, -29.0)]), "Body", 0.1)
finish(loft([[(x, y, z) for y, z in rounded(1.8, (-8.8, 5.7), 0.9, 6)] for x in (-30.1, -29.6)]), "Metal")
rings = []
for x, grow in ((-30.0, -0.05), (-30.2, 0.08), (-31.3, 0.08), (-31.8, -0.15), (-32.0, -0.6)):
    rings.append([(x + (0.35 * (1 - ((z + 1.55) / 7.6) ** 2) if x < -31 else 0), y, z) for y, z in rounded(2.0 + grow, (-9.05 - grow, 5.95 + grow), 1.1 + min(grow, 0), 6)])
finish(loft(rings), "Polymer", 0, [box((-31.15 + i * 0.42, -30.95 + i * 0.42), ys, (-8, 4.9)) for i in range(2) for ys in ((-4, -1.98), (1.98, 4))], smooth_angle=50)

# ---- Barrel and muzzle brake ----

barrel = [(20.5, 1.62), (40, 1.6), (60, 1.5), (64, 1.42), (97, 1.22), (97.2, 1.38), (98.4, 1.38), (98.6, 1.1), (99.6, 1.1)]
flutes = []
for i in range(6):
    a = 2 * math.pi * (i + 0.5) / 6
    c = (0, 1.62 * math.cos(a), BARREL_Z + 1.62 * math.sin(a))
    flutes.append(lathe([(64.5, 0.05), (66.2, 0.5), (92.0, 0.6), (94.0, 0.05)], "x", c, 20))
finish(lathe(barrel, "x", (0, 0, BARREL_Z), 72), "Body", 0, flutes, smooth_angle=30)
finish(knurled("x", (97.3, 98.5), 1.5, (0, 0, BARREL_Z), 30, 0.06), "Metal")  # Lock ring.
ring = lambda x, w, h, r: [(x, y, z) for y, z in rounded(w, (BARREL_Z - h, BARREL_Z + h), r, 6)]
# The bore is a blind hole and the ports are pockets, either side of a solid core: nothing shows through the brake.
ports = [lathe([(100, 0.62), (106.2, 0.62), (107.4, 1.22)], "x", (0, 0, BARREL_Z), 32)]
for x in (100.3, 103.3):  # Two big ports a side, raked back.
    ports += both(fillet([(x, BARREL_Z - 1.12), (x + 2.1, BARREL_Z - 1.12), (x + 1.75, BARREL_Z + 1.12), (x - 0.35, BARREL_Z + 1.12)], 0.5), (0.85, 6))
for i in range(3):
    ports.append(rod("z", (BARREL_Z + 1.0, BARREL_Z + 4), 0.26, (101.0 + i * 1.7, 0, 0), 0, 20))
finish(loft([ring(98.5, 1.45, 1.45, 1.3), ring(99.4, 1.95, 1.72, 0.9), ring(106.3, 2.05, 1.72, 0.9), ring(107.0, 1.75, 1.5, 0.8)]), "Metal", 0.09, ports, segments=3)

# ---- What's clamped to the handguard: a rail on the left, sling sockets and the bipod's foot ----

picatinny((50.2, 57.6), -2.55, "Polymer", -1, "y", BARREL_Z)
for x in (51.4, 56.0):
    screw("y", (x + 0.35, -3.25, BARREL_Z), -1, 0.3)
for y in ((-3.05, -2.4), (2.4, 3.05)):
    finish(side(fillet([(31.6, 3.85), (34.8, 3.85), (34.8, 5.15), (31.6, 5.15)], 0.6), y), "Polymer", 0.1,
           [rod("y", (y[0] - 1, y[0] + 0.45) if y[0] < 0 else (y[1] - 0.45, y[1] + 1), 0.45, (33.2, 0, BARREL_Z), 0, 28)])
finish(section(fillet([(-1.3, 0.6), (-1.3, -0.35), (1.3, -0.35), (1.3, 0.6)], 0.3), (50.6, 59.0)), "Polymer", 0.1)

# ---- Bipod, folded forward under the barrel ----

finish(side(fillet([(53.0, 0.0), (52.6, -1.5), (58.6, -1.7), (59.4, -0.2)], 0.4), (-1.55, 1.55)), "Metal", 0.18, segments=3)
finish(knurled("y", (-2.6, -1.5), 0.75, (54.4, 0, -0.8), 20), "Metal")
finish(rod("z", (-2.5, -0.6), 1.15, (57.2, 0, 0), 0.2, 40), "Metal")
finish(rod("y", (-2.75, 2.75), 0.62, (58.9, 0, -1.9), 0.1, 32), "Metal")
for s in (-1, 1):
    y = 2.0 * s
    foot = (0, y, -1.95)
    finish(side(fillet([(57.7, -1.2), (57.7, -2.7), (62.6, -2.85), (62.6, -1.05)], 0.5), (y - 0.72, y + 0.72)), "Metal", 0.2, [hole(59.0, -1.95, 0.3)], segments=3)
    finish(rod("x", (62.3, 77.6), 0.74, foot, 0.08, 36), "Polymer")
    finish(rod("x", (62.4, 63.6), 0.86, foot, 0.1, 36), "Metal")
    finish(lathe([(76.2, 0.76), (76.4, 0.95), (77.4, 0.95), (77.6, 0.84), (78.1, 0.84), (78.3, 0.95), (79.0, 0.95), (79.3, 0.7)], "x", foot, 36), "Metal")
    notches = [(80.2 + i * 1.3 + along, radius) for i in range(4) for along, radius in ((0, 0.48), (0.15, 0.38), (0.45, 0.38), (0.6, 0.48))]
    finish(lathe([(79.0, 0.48)] + notches + [(86.4, 0.48)], "x", foot, 28), "Metal")
    finish(lathe([(86.0, 0.5), (86.3, 0.8), (87.0, 0.98), (87.9, 0.95), (88.6, 0.6), (88.8, 0.2)], "x", foot, 32), "Polymer")

# ---- Scope ----

axis = (0, 0, SCOPE_Z)
# Eyepiece: an open cup with the glass set back inside its rim.
finish(lathe([(-8.6, 1.0), (-8.6, 2.42), (-9.9, 2.45), (-9.9, 2.72), (-9.7, 2.82), (-4.6, 2.82), (-4.3, 2.72), (-4.1, 2.45), (-3.9, 2.42), (-3.7, 2.6), (-2.6, 2.6),
              (-2.6, 1.0)], "x", axis, 96, closed=True), "Optic")
finish(lathe([(-10.3, 2.46), (-10.35, 2.78), (-10.1, 2.92), (-9.2, 2.92), (-9.1, 2.8), (-9.1, 2.46)], "x", axis, 96, closed=True), "Polymer")
finish(lathe([(-8.75, 2.75), (-8.75, 2.88), (-8.45, 2.88), (-8.45, 2.75)], "x", axis, 96, closed=True), "Marking")  # Gilt ring.
lens(-9.3, 2.46, 0.36, -1, z=SCOPE_Z)
finish(knurled("x", (-2.7, 0.3), 2.62, axis, 44, 0.1), "Optic")  # Magnification ring and its lever.
finish(side(fillet([(-2.1, SCOPE_Z + 2.3), (-0.4, SCOPE_Z + 2.3), (-0.7, SCOPE_Z + 4.0), (-1.7, SCOPE_Z + 4.0)], 0.4), (-0.38, 0.38)), "Metal", 0.12, segments=3)
finish(lathe([(0.2, 1.0), (0.2, 2.5), (0.7, 2.5), (1.5, 1.85), (24.0, 1.85), (24.8, 1.95), (31.0, 3.12), (31.8, 3.25), (37.0, 3.25), (37.2, 3.15), (37.2, 2.98), (35.2, 2.94),
              (35.2, 1.0)], "x", axis, 96, closed=True), "Optic")
finish(lathe([(36.6, 3.0), (36.6, 3.36), (36.75, 3.44), (38.0, 3.44), (38.2, 3.34), (38.2, 3.0)], "x", axis, 96, closed=True), "Polymer")
finish(lathe([(36.15, 3.2), (36.15, 3.32), (36.5, 3.32), (36.5, 3.2)], "x", axis, 96, closed=True), "Marking")
lens(35.5, 2.97, 0.4, 1, z=SCOPE_Z)
# Turrets: elevation on top, windage right, focus left.
finish(loft([[(x, y, z) for y, z in rounded(w, (SCOPE_Z - w, SCOPE_Z + w), w * 0.6, 7)] for x, w in ((8.6, 1.9), (9.4, 2.3), (14.2, 2.3), (15.0, 1.9))]), "Optic", 0.1, smooth_angle=40)
for axis_name, direction, height, r in (("z", 1, 1.9, 1.5), ("y", 1, 1.35, 1.3), ("y", -1, 1.35, 1.55)):
    base = 2.05
    span = lambda a, b: tuple(sorted((direction * a, direction * b)))
    turret = (11.8, 0, SCOPE_Z)
    finish(rod(axis_name, span(base, base + 0.75), r + 0.1, turret, 0.08, 56), "Optic")
    finish(knurled(axis_name, span(base + 0.85, base + 0.85 + height * 0.45), r + 0.04, turret, 40, 0.07, 0.08), "Optic")
    finish(rod(axis_name, span(base + 0.6, base + 0.8 + height), r - 0.08, turret, 0.1, 56), "Optic")
    finish(knurled(axis_name, span(base + 0.9 + height * 0.55, base + 0.85 + height), r + 0.04, turret, 40, 0.07, 0.08), "Optic")
    finish(rod(axis_name, span(base + 0.7 + height, base + 0.95 + height), r - 0.45, turret, 0.08, 40), "Metal", 0,
           [box(*[(c - 0.09, c + 0.09) if n == "x" else span(base + 0.85 + height, base + 2 + height) if n == axis_name else (c - 0.8, c + 0.8) for n, c in zip("xyz", turret)])])
    for i in range(24):  # Click marks around the base ring.
        a = 2 * math.pi * i / 24
        p = on_axis(axis_name, turret, direction * (base + 0.42), r + 0.1, a)
        half = 0.03
        depth = 0.2 if i % 4 == 0 else 0.11
        finish(box(*[(c - depth, c + depth) if n == axis_name else (c - half, c + half) for n, c in zip("xyz", p)]), "Marking")
# Rings: low, clamping the tube to the rail.
TOP = RAIL_Z + 1.28
for x in (3.4, 18.2):
    def around(from_angle, to_angle):
        return [(2.3 * math.cos(math.radians(a)), SCOPE_Z + 2.3 * math.sin(math.radians(a))) for a in range(from_angle, to_angle + 1, 10)]
    base = [(1.75, RAIL_Z + 0.45), (1.75, TOP + 0.35), (1.35, TOP + 0.9), (1.55, SCOPE_Z - 1.75), (2.75, SCOPE_Z - 0.75), (2.75, SCOPE_Z - 0.06)]
    finish(section(symmetric(base), (x, x + 2.5)), "Body", 0.12, [rod("x", (x - 2, x + 6), 1.84, axis, 0, 48), box((x - 1, x + 4), (-1.3, 1.3), (RAIL_Z - 1, TOP))], segments=3)
    cap = [(2.75, SCOPE_Z + 0.06), (2.75, SCOPE_Z + 0.75)] + around(30, 150) + [(-2.75, SCOPE_Z + 0.75), (-2.75, SCOPE_Z + 0.06)]
    finish(section(cap, (x, x + 2.5)), "Body", 0.1, [rod("x", (x - 2, x + 6), 1.84, axis, 0, 48)], segments=3)
    for sx in (x + 0.65, x + 1.85):
        for sy in (-2.42, 2.42):
            screw("z", (sx, sy, SCOPE_Z + 0.75), 1, 0.24)
    finish(rod("y", (-2.15, 2.0), 0.36, (x + 1.25, 0, RAIL_Z + 0.95), 0.06, 24), "Metal")
    finish(rod("y", (-2.6, -1.7), 0.62, (x + 1.25, 0, RAIL_Z + 0.95), 0.1, 6), "Metal")  # Clamp nut.
# A short rail over the tube, reaching forward from the front ring.
finish(side(fillet([(18.3, SCOPE_Z + 1.9), (20.6, SCOPE_Z + 1.9), (23.4, SCOPE_Z + 3.75), (29.6, SCOPE_Z + 3.95), (29.6, SCOPE_Z + 4.4), (18.3, SCOPE_Z + 4.4)], 0.3), (-1.08, 1.08)), "Body", 0.12,
       [side(fillet([(19.1, SCOPE_Z + 2.75), (20.3, SCOPE_Z + 2.75), (21.9, SCOPE_Z + 3.8), (19.1, SCOPE_Z + 3.8)], 0.25), (-3, 3))], segments=3)
picatinny((18.4, 29.6), SCOPE_Z + 4.2)

# ---- Thermal display beside the eyepiece ----

SX, SY, SZ = -15.3, -6.85, 9.75  # Screen centre.
SCREEN_W, SCREEN_H = 6.4, 4.0
shell = lambda x, g: [(x, SY + y, z) for y, z in rounded(3.75 + g, (6.75 - g, 12.75 + g), 0.95, 6)]
finish(loft([shell(-16.0, 0), shell(-13.2, 0), shell(-12.8, -0.18), shell(-8.6, -0.18), shell(-7.2, -0.75)]), "Polymer", 0.12, [
    loft([[(x, SY + sy * (SCREEN_W / 2 + g), SZ + sz * (SCREEN_H / 2 + g)) for sy, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
          for x, g in ((SX, 0.03), (-17, 0.32))]),
] + [slot((-12.3, -8.9), 8.1 + i * 0.75, 0.2, (-12, -10.15)) for i in range(5)], segments=3)
# Sun hood: a thin lip that follows the housing's top corners.
lip = [p for p in rounded(3.95, (6.55, 12.95), 1.1, 6) if p[1] > 10.6]
inner = [(y * 0.955, SZ + (z - SZ) * 0.955) for y, z in reversed(lip)]
finish(section([(SY + y, z) for y, z in lip + inner], (-17.5, -13.6)), "Polymer", 0.05, smooth_angle=40)
quad = mesh_object([(SX - 0.02, SY - SCREEN_W / 2, SZ - SCREEN_H / 2), (SX - 0.02, SY + SCREEN_W / 2, SZ - SCREEN_H / 2),
                    (SX - 0.02, SY + SCREEN_W / 2, SZ + SCREEN_H / 2), (SX - 0.02, SY - SCREEN_W / 2, SZ + SCREEN_H / 2)], [(0, 1, 2, 3)])
if quad.data.polygons[0].normal.x > 0:
    quad.data.flip_normals()
layer = quad.data.uv_layers.new(name="UVMap")
for loop in quad.data.loops:  # The picture upright: U to the right, V up.
    p = quad.data.vertices[loop.vertex_index].co
    layer.data[loop.index].uv = (0.5 + (-p.y - SY) / SCREEN_W, 0.5 + (p.z - SZ) / SCREEN_H)
quad.data.materials.append(MATERIALS["Screen"])
unwrapped.append(quad)
for i in range(3):  # Buttons below the screen, a knob on the outside.
    finish(rod("x", (-16.14, -15.8), 0.2, (0, SY - 0.9 + i * 0.9, 7.2), 0.05, 24), "Metal")
finish(knurled("y", (-11.5, -10.5), 0.8, (-14.6, 0, 10.6), 26, 0.06), "Metal")
# The sensor looking forward out of the housing.
sensor = (0, SY, SZ)
finish(lathe([(-7.8, 1.0), (-7.8, 2.1), (-6.4, 2.25), (-3.0, 2.25), (-2.7, 2.1), (-0.6, 2.1), (-0.3, 2.3), (0.9, 2.3), (1.1, 2.15), (1.1, 1.85), (0.0, 1.75), (0.0, 1.0)], "x", sensor, 72, closed=True), "Polymer")
finish(knurled("x", (-5.9, -3.6), 2.36, sensor, 44, 0.08), "Metal")
lens(0.2, 1.8, 0.25, 1, sensor[1], sensor[2], 48, 8)
# Its arm, clamped to the top rail, and the cable to the scope.
finish(section(fillet([(1.75, RAIL_Z + 0.4), (1.75, TOP + 0.3), (1.3, TOP + 0.75), (-3.6, TOP + 0.75), (-3.6, TOP - 0.5), (-1.75, TOP - 0.9), (-1.75, RAIL_Z + 0.4)], 0.25), (-10.4, -7.4)), "Metal", 0.12,
       [box((-12, -6), (-1.3, 1.3), (RAIL_Z - 1, TOP))], segments=3)
finish(rod("y", (1.5, 2.3), 0.6, (-8.9, 0, RAIL_Z + 0.95), 0.1, 6), "Metal")
finish(rod("x", (-7.7, -6.3), 0.5, (0, -4.3, 11.6), 0.1, 24), "Metal")
finish(tube([(-6.6, -4.3, 11.6), (-4.6, -4.2, 11.5), (-1.0, -3.7, 11.2), (3.5, -3.3, 11.3), (7.2, -3.0, 12.0), (9.8, -2.1, 13.0)], 0.22, 14), "Polymer")

# ---- Lettering ----

text("SWEEP SNIPE", 1.15, 18.9, 3.75, -2.93)
text("12.7 LONG RANGE", 0.62, 18.9, 2.75, -2.93)


# ---- One mesh, textures and files ----

rifle = join(parts, "SM_Rifle")
unwrap(rifle)
os.makedirs(OUT, exist_ok=True)
if "--no-bake" not in ARGS:
    bake(rifle, "T_Rifle", OUT, TEXTURE_SIZE)
rifle = complete(rifle, "SM_Rifle")
if "--preview" in ARGS:
    preview(ARGS[ARGS.index("--preview") + 1], (
    ("left", (38, -230, 30), (38, 0, 1), 38), ("right", (38, 230, 30), (38, 0, 1), 38),
    ("eye", (-58, -17, 21), (10, -4, 9), 70), ("scope", (-45, -45, 40), (6, -2, 10), 46),
    ("front", (150, -60, 25), (70, 0, 4), 50), ("rear_right", (-50, 55, 30), (0, 0, 2), 60),
    ("receiver", (8, -75, 18), (6, 0, 1), 52), ("handguard", (75, -70, 22), (50, 0, 3), 52),
    ))
to_metres(rifle)
bpy.ops.object.select_all(action="DESELECT")
rifle.select_set(True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "Rifle.blend"), compress=True)
export(rifle, OUT, "SM_Rifle")
for piece, name in PIECES.items():
    export(separate(rifle, piece, name), OUT, name)
view_frame = separate(rifle, FRAME, "SM_Rifle_ViewFrame")
for vertex in view_frame.data.vertices:  # In metres by now.
    if vertex.co.x < VIEW_STOCK_FROM / 100:
        vertex.co.x -= VIEW_STOCK_EXTRA / 100
export(view_frame, OUT, "SM_Rifle_ViewFrame")
print("RIFLE: written to", OUT)
