"""Model the rifle and bake its textures. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_rifle.py -- [--no-bake] [--preview DIR]

Writes to etc/art/rifle: SM_Rifle.glb (the whole rifle), the same rifle in the pieces the reload moves (SM_Rifle_Frame.glb,
SM_Rifle_Bolt.glb and SM_Rifle_Magazine.glb, all with the rifle's origin), SM_Rifle_ViewFrame.glb (the frame in first
person, with a longer stock), T_Rifle_Mask.png (R ambient occlusion, G edge
wear, B grain), T_Rifle_Normal.png (surface grain, OpenGL green) and Rifle.blend (to look at; edits there are lost on the
next run).
Then run scripts/editor/create_rifle.py in the Unreal editor to import them.

An original anti-materiel rifle, about 1.7 m long. Everything below is in Unreal's axes and centimetres: +X forward,
+Y right, +Z up, origin at the grip. Material slots: Body (painted chassis), Metal, Polymer, Marking, Screen (the thermal
display) and Lens (scope glass).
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
SCOPE_Z = 16.0

# The held-out rifle in first person would show where its stock ends, so there the stock is longer: everything behind
# VIEW_STOCK_FROM, which crosses only plain faces, moves back by VIEW_STOCK_EXTRA. It keeps the same UVs and textures.
VIEW_STOCK_FROM = -22.0
VIEW_STOCK_EXTRA = 19.5

# Which piece each part belongs to.
FRAME, BOLT, MAGAZINE = range(3)
PIECES = {FRAME: "SM_Rifle_Frame", BOLT: "SM_Rifle_Bolt", MAGAZINE: "SM_Rifle_Magazine"}

add_materials((
    ("Body", (0.060, 0.068, 0.062), 0.0, 0.5),
    ("Metal", (0.10, 0.10, 0.11), 1.0, 0.35),
    ("Polymer", (0.018, 0.018, 0.020), 0.0, 0.7),
    ("Marking", (0.6, 0.6, 0.55), 0.0, 0.6),
    ("Screen", (0.05, 0.5, 0.1), 0.0, 0.2),
    ("Lens", (0.05, 0.04, 0.10), 1.0, 0.03),
))


# ---- Receiver ----

upper = symmetric([(2.4, -0.2), (3.3, 0.9), (3.3, 7.0), (2.2, 9.0)])
finish(section(upper, (-12, 42)), "Body", 0.14, [
    side([(13.5, 3.4), (26.5, 3.4), (26.5, 6.4), (25.7, 7.2), (14.3, 7.2), (13.5, 6.4)], (-1.6, 5)),  # Ejection port, deep enough to show the chamber with the bolt back.
    hexagon_slot((-2.8, 11.6), 5.7, 1.4, (2.45, 5)),  # Channel the bolt handle runs in, tall enough to lift it.
    side([(-8, 1.9), (9, 1.9), (10.5, 3.4), (10.5, 5.9), (-6.5, 5.9), (-8, 4.4)], (-5, -3.12)),  # Panels, left side.
    side([(13, 1.9), (36, 1.9), (37.5, 3.4), (37.5, 6.2), (14.5, 6.2), (13, 4.7)], (-5, -3.12)),
    side([(29, 1.9), (37.5, 1.9), (37.5, 6.2), (29, 6.2)], (3.12, 5)),
])
lower = [(-12, 1), (-12, -1.2), (-9.5, -2.8), (5.5, -2.8), (6.6, -5.6), (19.4, -5.6), (20.6, -2.4), (30, -1.2), (32, 1)]
well = lambda: side([(6.95, -1.1), (18.75, -1.1), (19.1, -7.5), (7.35, -7.5)], (-2.45, 2.45))  # Raked like the magazine.
finish(side(lower, (-2.75, 2.75)), "Body", 0.18, [well()])
finish(side([(5.9, -5.0), (6.2, -6.2), (19.8, -6.2), (19.9, -5.0)], (-3.1, 3.1)), "Body", 0.15, [well()])  # Magazine well lip.
for x, z in ((-9.2, 0.2), (3.4, -1.4), (22.6, -0.6), (39.5, 1.6)):  # Take-down pins, through both sides.
    finish(rod("y", (-3.42, 3.42) if z > 1 else (-2.95, 2.95), 0.5, (x, 0, z), 0.08, 24), "Metal")
for x in (15, 35.8):
    screw("y", (x, -3.12, 4.05), -1, 0.38)

# Safety lever and magazine release, left side.
finish(rod("y", (-3.4, -2.6), 0.85, (-3.5, 0, -0.9), 0.12, 28), "Metal")
finish(side([(-3.8, -0.4), (-3.4, -1.4), (0.3, -0.9), (0.5, -0.5), (0.2, -0.2)], (-3.75, -3.2)), "Metal", 0.1)
finish(side([(3.9, -3.2), (5.3, -3.2), (5.9, -5.6), (5.0, -6.4), (4.4, -6.0)], (-1.1, 1.1)), "Metal", 0.12)

# Top rail: a dovetail strip with cross slots.
finish(section(symmetric([(1.25, 8.8), (1.25, 9.7)]), (-11, 77)), "Metal", 0.05)
tooth = symmetric([(1.35, 9.55), (1.95, 10.05), (1.6, 10.55)])
for i in range(88):
    x = -11 + i
    finish(section(tooth, (x + 0.05, x + 0.62)), "Metal", 0.04, segments=1)

# ---- Bolt: the body in the port and the handle on the right side, swept back and down, with a round knob. It turns about
# the body's axis and slides back. ----

gun.piece = BOLT
finish(rod("x", (12.5, 27.5), 1.75, (0, 0.55, 5.2), 0.1), "Metal")
for i in range(4):
    finish(rod("x", (15 + i * 2.6, 15.5 + i * 2.6), 1.86, (0, 0.55, 5.2), 0.05), "Metal")
finish(rod("y", (2.0, 4.5), 0.75, (9.2, 0, 5.2), 0.1, 28), "Metal")
finish(tube([(9.2, 4.0, 5.2), (9.1, 5.4, 5.1), (8.5, 7.0, 4.3), (7.9, 8.4, 3.2)], 0.52, 20), "Metal")
knob = [(-1.25, 0.55), (-1.1, 0.9), (-0.6, 1.2), (0.2, 1.32), (0.9, 1.1), (1.25, 0.6)]
finish(lathe(knob, "y", (7.7, 9.0, 2.8), 40), "Polymer")
gun.piece = FRAME

# ---- Grip, trigger, magazine ----

grip = [(-5.4, -2.4), (2.3, -2.4), (2.0, -4.2), (0.9, -5.6), (1.0, -7.2), (0.0, -8.4), (0.0, -10.0), (-1.2, -11.6),
        (-1.7, -14.2), (-8.6, -14.8), (-8.4, -12.5), (-6.9, -8.5), (-6.4, -5.2), (-7.6, -3.4)]
finish(side(grip, (-1.75, 1.75)), "Polymer", 0.85, segments=5)
finish(side([(-9.0, -14.5), (-1.5, -13.9), (-1.7, -14.9), (-8.8, -15.5)], (-1.9, 1.9)), "Metal", 0.2)  # Grip cap.
guard = [(1.8, -2.6), (1.4, -5.4), (2.4, -6.7), (6.0, -6.7), (6.85, -5.4), (6.85, -2.6)]
hole = [(2.4, -2.0), (2.1, -5.3), (2.8, -6.15), (5.8, -6.15), (6.3, -5.2), (6.3, -2.0)]
finish(side(guard, (-0.95, 0.95)), "Body", 0.12, [side(hole, (-3, 3))])
finish(side([(3.3, -2.2), (4.6, -2.2), (4.3, -3.4), (4.5, -4.6), (5.2, -5.5), (4.7, -5.7), (3.9, -4.8), (3.5, -3.6)], (-0.45, 0.45)), "Metal", 0.14)

gun.piece = MAGAZINE
magazine = [(7.15, -2.3), (18.45, -2.3), (19.2, -17.0), (8.4, -17.0)]
finish(side(magazine, (-2.35, 2.35)), "Polymer", 0.35, [
    box((7.9, 20), (-1.15, 1.15), (-4.0, -1)),  # Open top between the feed lips, showing the first round.
] + [
    side([(9.2 + i * 2.7, -7.6), (10.7 + i * 2.7, -7.6), (11.3 + i * 2.7, -15.6), (9.8 + i * 2.7, -15.6)], ys)
    for i in range(3) for ys in ((-4, -2.15), (2.15, 4))
], segments=3)
finish(side([(7.8, -16.8), (19.8, -16.8), (19.9, -18.0), (19.3, -18.6), (8.3, -18.6), (7.8, -18.0)], (-2.75, 2.75)), "Polymer", 0.25)
round_profile = [(8.2, 0.85), (8.3, 0.95), (8.6, 0.95), (8.7, 0.82), (8.9, 0.82), (9.1, 0.95), (14.6, 0.9), (15.2, 0.62), (15.9, 0.6), (17.2, 0.4), (18.2, 0.08)]
finish(lathe(round_profile, "x", (0, 0, -2.55), 32), "Metal")
gun.piece = FRAME

# ---- Stock: a short open frame with a riser and a ribbed pad. The arms have to reach the grip with the pad on the shoulder. ----

frame = [(-11, 8.2), (-11, -0.8), (-14.5, -1.6), (-19, -4.8), (-23, -9.4), (-27, -9.8), (-27, 8.6), (-17, 8.6)]
window = [(-17, 4.2), (-17, 0.8), (-19, -1.2), (-21.3, -3.6), (-21.3, 4.2)]
finish(side(frame, (-2.5, 2.5)), "Body", 0.35, [
    side(window, (-6, 6)),
    side([(-25.3, -8), (-23.1, -8), (-23.1, 6.6), (-25.3, 6.6)], (-6, -2.3)),
    side([(-25.3, -8), (-23.1, -8), (-23.1, 6.6), (-25.3, 6.6)], (2.3, 6)),
], segments=3)
finish(box((-15.5, -10.5), (-3.0, 3.0), (-0.9, 8.4)), "Body", 0.3, segments=3)  # Hinge block.
finish(rod("z", (-1.3, 8.9), 0.7, (-13.2, -3.0, 0), 0.12, 28), "Metal")
for x in (-24.5, -18.5):  # Riser posts.
    finish(rod("z", (8, 10), 0.6, (x, 0, 0), 0.05, 24), "Metal")
cheek = lambda grow: rounded(2.5 + grow, (9.1, 11.9 + grow * 0.4), 1.1)
finish(loft([[(x, y, z) for y, z in cheek(g)] for x, g in ((-27.5, -0.5), (-26.7, 0), (-18, 0), (-15.8, -0.7))]), "Polymer", 0)
finish(knurled("y", (2.4, 3.6), 1.05, (-20.2, 0, 6.6), 22), "Metal")  # Riser lock.
finish(box((-28.7, -26.7), (-2.7, 2.7), (-10.0, 8.8)), "Metal", 0.2)
pad = [(-28.5, 9.2), (-31.1, 9.0), (-32.1, 7.0), (-31.7, 0), (-32.1, -7.5), (-31.3, -10.2), (-28.5, -10.4)]
finish(side(pad, (-2.9, 2.9)), "Polymer", 0.55, [box((-30.7 + i * 0.75, -30.35 + i * 0.75), ys, (-9, 7.8)) for i in range(3) for ys in ((-4, -2.65), (2.65, 4))], segments=4)
finish(rod("y", (-3.1, 3.1), 0.75, (-17.1, 0, 6.4), 0.1, 28), "Metal")  # Sling socket.

# ---- Handguard, barrel, muzzle brake ----

octagon = symmetric([(1.7, 0.3), (3.4, 2.0), (3.4, 6.9), (2.0, 8.9)])
vents = [rod("x", (40, 80), 2.75, (0, 0, BARREL_Z), 0, 40)]
for i in range(4):
    vents.append(hexagon_slot((45.4 + i * 7.8, 51.2 + i * 7.8), BARREL_Z, 0.95, (-6, 6)))
for i in range(3):
    vents.append(box((49 + i * 7.8, 53.4 + i * 7.8), (-0.6, 0.6), (-1, 2.5)))
finish(section(octagon, (42.2, 78)), "Body", 0.14, vents)
finish(section(symmetric([(1.9, 0.0), (3.6, 1.8), (3.6, 7.0), (2.1, 9.05)]), (41.4, 43.4)), "Metal", 0.12)  # Barrel nut plate.
finish(section(symmetric([(1.6, 0.4), (3.3, 2.1), (3.3, 6.8), (2.0, 8.7)]), (77.6, 79)), "Polymer", 0.14,
       [rod("x", (75, 82), 2.3, (0, 0, BARREL_Z), 0, 40)])
for x in (44.2, 76.6):
    for facing in (-1, 1):
        screw("y", (x, 3.4 * facing, 6.2), facing, 0.36)

barrel = [(30, 2.1), (58, 2.1), (62, 1.95), (80, 1.9), (83, 1.75), (118, 1.55), (118.4, 1.75), (120.6, 1.75), (121, 1.5), (127, 1.5)]
flutes = []
for i in range(8):
    a = 2 * math.pi * i / 8
    c = (0, 2.05 * math.cos(a), BARREL_Z + 2.05 * math.sin(a))
    flutes.append(lathe([(84.5, 0.05), (86.5, 0.55), (113.5, 0.5), (115.5, 0.05)], "x", c, 16))
finish(lathe(barrel, "x", (0, 0, BARREL_Z), 64), "Metal", 0, flutes, smooth_angle=30)

ring = lambda x, w, h: [(x, y, z) for y, z in rounded(w, (BARREL_Z - h, BARREL_Z + h), 0.7)]
ports = [rod("x", (120, 142), 0.75, (0, 0, BARREL_Z), 0, 32), lathe([(137.2, 0.7), (138.6, 1.6)], "x", (0, 0, BARREL_Z), 32)]
for i in range(3):  # Side ports, raked back.
    x = 126.6 + i * 3.6
    ports.append(side([(x, BARREL_Z - 1.55), (x + 1.7, BARREL_Z - 1.55), (x + 0.9, BARREL_Z + 1.55), (x - 0.8, BARREL_Z + 1.55)], (-6, 6)))
for i in range(4):  # Top vents.
    ports.append(box((126.4 + i * 2.7, 127.4 + i * 2.7), (-0.9, 0.9), (BARREL_Z + 1.9, BARREL_Z + 5)))
finish(loft([ring(121.6, 1.9, 1.9), ring(124.4, 3.1, 2.6), ring(137.2, 3.3, 2.7), ring(138, 2.9, 2.3)]), "Metal", 0.1, ports)

# ---- Bipod, folded forward under the barrel ----

finish(side([(66, 0.8), (65.4, -1.6), (72.4, -1.6), (74, 0.8)], (-2.0, 2.0)), "Metal", 0.2)
finish(rod("y", (-3.1, 3.1), 0.75, (70.6, 0, -1.4), 0.12, 28), "Metal")
for s in (-1, 1):
    y = 2.35 * s
    finish(box((69.2, 74.6), (y - 0.75, y + 0.75), (-2.3, -0.4)), "Body", 0.2)
    finish(rod("x", (74, 90), 0.72, (0, y, -1.35), 0.1, 28), "Body")
    finish(knurled("x", (88.6, 91), 0.92, (0, y, -1.35), 20, 0.07), "Metal")
    finish(rod("x", (90.5, 101), 0.5, (0, y, -1.35), 0.08, 24), "Metal")
    finish(lathe([(100.4, 0.6), (101.2, 0.95), (102.8, 1.0), (103.6, 0.6)], "x", (0, y, -1.35), 28), "Polymer")

# ---- Scope ----

axis = (0, 0, SCOPE_Z)
# Eyepiece: an open cup with the glass set back inside its rim.
eyepiece = [(-10.2, 1.0), (-10.2, 2.9), (-11.4, 2.92), (-11.6, 2.98), (-11.6, 3.18), (-11.3, 3.32), (-7.4, 3.32), (-7.1, 3.12),
            (-4.6, 3.05), (-2.6, 2.35), (-2.2, 2.1), (-2.2, 1.0)]
finish(lathe(eyepiece, "x", axis, 96, closed=True), "Body")
finish(lathe([(-11.75, 2.93), (-11.75, 3.3), (-11.5, 3.42), (-10.2, 3.42), (-10.2, 2.93)], "x", axis, 96, closed=True), "Polymer")
finish(knurled("x", (-6.4, -4.2), 3.28, axis, 48, 0.12), "Polymer")
lens(-10.95, 2.92, 0.42, -1, z=SCOPE_Z)
finish(lathe([(-2.6, 2.1), (9, 2.1), (9.3, 2.0), (15.7, 2.0), (16, 2.1), (25.5, 2.1), (27.5, 2.35), (32.5, 3.7), (33.2, 3.85), (40.2, 3.85),
              (40.5, 3.7), (40.5, 3.42), (38.2, 3.36), (38.2, 1.0), (-2.6, 1.0)], "x", axis, 96, closed=True), "Body")
finish(lathe([(39.4, 3.44), (39.4, 4.0), (39.6, 4.1), (41.0, 4.1), (41.2, 4.0), (41.2, 3.44)], "x", axis, 96, closed=True), "Metal")
finish(knurled("x", (33.6, 35.6), 3.98, axis, 60, 0.1), "Polymer")
lens(38.6, 3.4, 0.45, 1, z=SCOPE_Z)
# Turrets: elevation on top, windage right, focus left.
finish(section(symmetric([(1.6, SCOPE_Z - 2.5), (2.6, SCOPE_Z - 1.5), (2.6, SCOPE_Z + 1.5), (1.6, SCOPE_Z + 2.5)]), (9.6, 15.4)), "Body", 0.3, segments=3)
for axis_name, direction, height, r in (("z", 1, 2.3, 1.5), ("y", 1, 1.7, 1.35), ("y", -1, 1.4, 1.5)):
    base = 2.4
    span = lambda a, b: tuple(sorted((direction * a, direction * b)))
    turret = (12.5, 0, SCOPE_Z)
    finish(rod(axis_name, span(base, base + 0.7), r + 0.12, turret, 0.08, 48), "Metal")
    finish(knurled(axis_name, span(base + 0.6, base + 0.6 + height), r, turret, 30, 0.1), "Polymer")
    finish(rod(axis_name, span(base + 0.5 + height, base + 0.72 + height), r - 0.35, turret, 0.08, 40), "Metal")
    for i in range(20):  # Click marks around the base ring.
        a = 2 * math.pi * i / 20
        p = on_axis(axis_name, turret, direction * (base + 0.35), r + 0.12, a)
        half = 0.035
        depth = 0.025
        finish(box(*[(c - (0.2 if n == axis_name and i % 5 == 0 else 0.12 if n == axis_name else half), c + (0.2 if n == axis_name and i % 5 == 0 else 0.12 if n == axis_name else half)) for n, c in zip("xyz", p)]), "Marking")
# Rings: clamp the tube to the rail.
for x in (3.0, 21.0):
    finish(section([(2.45, 9.7), (2.45, 11.0), (1.7, 11.9), (1.7, 13.2), (3.0, 14.6), (3.0, SCOPE_Z - 0.08), (-3.0, SCOPE_Z - 0.08), (-3.0, 14.6),
                    (-1.7, 13.2), (-1.7, 11.9), (-2.45, 11.0), (-2.45, 9.7)], (x, x + 3.4)), "Metal", 0.14, [rod("x", (x - 2, x + 6), 2.08, axis, 0, 48)])
    cap = [(3.0, SCOPE_Z + 0.08), (3.0, SCOPE_Z + 0.9)] + [(2.62 * math.cos(math.radians(a)), SCOPE_Z + 2.62 * math.sin(math.radians(a))) for a in range(30, 151, 10)] + [(-3.0, SCOPE_Z + 0.9), (-3.0, SCOPE_Z + 0.08)]
    finish(section(cap, (x, x + 3.4)), "Metal", 0.1, [rod("x", (x - 2, x + 6), 2.08, axis, 0, 48)])
    for sx in (x + 0.85, x + 2.55):
        for sy in (-2.68, 2.68):
            screw("z", (sx, sy, SCOPE_Z + 0.9), 1, 0.27)
    finish(rod("y", (-3.0, 3.0), 0.55, (x + 1.7, 0, 10.35), 0.1, 6), "Metal")  # Cross bolt.

# ---- Thermal display beside the eyepiece ----

SX, SY, SZ = -15.3, -6.85, 9.75  # Screen centre.
SCREEN_W, SCREEN_H = 6.4, 4.0
shell = [(-10.75, 6.9), (-10.25, 6.4), (-3.45, 6.4), (-2.95, 6.9), (-2.95, 12.3), (-3.65, 13.1), (-10.05, 13.1), (-10.75, 12.3)]
finish(section(shell, (-16.0, -6.4)), "Body", 0.2, [
    loft([[(x, SY + sy * (SCREEN_W / 2 + g), SZ + sz * (SCREEN_H / 2 + g)) for sy, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
          for x, g in ((SX, 0.03), (-17, 0.55))]),
] + [box((-13.6 + i * 1.0, -13.15 + i * 1.0), (-9.6, -4.1), (12.65, 14)) for i in range(6)], segments=3)
hood = [(-10.95, 11.6), (-10.95, 12.4), (-10.15, 13.32), (-3.55, 13.32), (-2.75, 12.4), (-2.75, 11.6), (-3.05, 11.6), (-3.05, 12.25), (-3.7, 12.98), (-10.0, 12.98), (-10.65, 12.25), (-10.65, 11.6)]
finish(section(hood, (-17.6, -14.4)), "Polymer", 0.07)  # Sun hood.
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
for i in range(4):  # Buttons on the outside, a knob in front of them.
    finish(rod("y", (-10.98, -10.4), 0.42, (-13.9 + i * 1.35, 0, 8.0), 0.1, 24), "Polymer")
finish(knurled("y", (-11.7, -10.6), 0.95, (-9.0, 0, 10.6), 22, 0.07), "Metal")
for y in (-10.2, -3.5):  # Bezel screws.
    for z in (6.95, 12.35):
        if z < 10:
            screw("x", (-16.0, y, z), -1, 0.24)
# The sensor looking forward out of the housing.
sensor = (0, -7.0, 9.7)
finish(lathe([(-6.6, 1.0), (-6.6, 2.3), (-5.8, 2.5), (-1.2, 2.5), (-0.8, 2.3), (1.8, 2.3), (2.1, 2.15), (2.1, 1.9), (0.8, 1.8), (0.8, 1.0)], "x", sensor, 64, closed=True), "Body")
finish(knurled("x", (-4.6, -2.4), 2.66, sensor, 40, 0.1), "Polymer")
lens(1.0, 1.85, 0.25, 1, sensor[1], sensor[2], 48, 8)
# Bracket to the receiver, and the cable to the scope.
finish(section([(-3.3, 6.6), (-1.0, 6.6), (-1.0, 8.9), (-3.3, 8.9)], (-11.6, -7.0)), "Metal", 0.2)
finish(rod("x", (-6.5, -5.2), 0.62, (0, -3.9, 12.0), 0.1, 24), "Metal")
finish(tube([(-5.4, -3.9, 12.0), (-3.0, -4.2, 12.1), (0.5, -4.6, 12.4), (4.5, -4.4, 13.0), (8.0, -3.6, 14.0), (10.4, -2.4, 14.9)], 0.3), "Polymer")

# ---- Lettering ----

text("SWEEP SNIPE", 1.5, 34.3, 3.9, -3.13)
text("12.7 LONG RANGE", 0.8, 34.3, 2.6, -3.13)


# ---- One mesh, textures and files ----

rifle = join(parts, "SM_Rifle")
unwrap(rifle)
os.makedirs(OUT, exist_ok=True)
if "--no-bake" not in ARGS:
    bake(rifle, "T_Rifle", OUT, TEXTURE_SIZE)
rifle = complete(rifle, "SM_Rifle")
if "--preview" in ARGS:
    preview(ARGS[ARGS.index("--preview") + 1], (
    ("left", (44, -260, 40), (44, 0, 2), 44), ("right", (44, 260, 40), (44, 0, 2), 44),
    ("eye", (-58, -17, 21), (10, -4, 9), 70), ("scope", (-45, -45, 40), (6, -2, 11), 46),
    ("front", (185, -60, 25), (90, 0, 4), 50), ("rear_right", (-60, 60, 35), (0, 0, 4), 60),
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
