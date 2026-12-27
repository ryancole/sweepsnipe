"""Trace the HUD's gun icons from the guns' own meshes. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_hud_icons.py

Reads etc/art/rifle/SM_Rifle.glb and etc/art/launcher/SM_Launcher.glb and writes Rifle.svg and Launcher.svg to
src/SweepSnipe/Content/SweepSnipe/UI: each gun's side view as one white shape, muzzle to the left. Run it again after
changing one. The other icons in that folder are drawn by hand.
"""

import os

import bpy
import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "src", "SweepSnipe", "Content", "SweepSnipe", "UI")
WIDTH = 1024  # Pixels traced along the gun, and the icon's own width.
TOLERANCE = 0.8  # Pixels the outline may stray when simplified.
MIN_AREA = 30.0  # Square pixels; smaller holes and specks are dropped.


def side_view(source):
    """The mesh's triangles seen from the side, scaled to WIDTH, muzzle left and up at the top."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=source)
    triangles = []
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH":
            continue
        mesh = obj.data
        mesh.calc_loop_triangles()
        points = np.array([obj.matrix_world @ v.co for v in mesh.vertices])
        triangles.append(points[np.array([t.vertices for t in mesh.loop_triangles])][:, :, (0, 2)])
    triangles = -np.concatenate(triangles)  # +X (the muzzle) goes left and +Z up.
    low, high = triangles.min(axis=(0, 1)), triangles.max(axis=(0, 1))
    scale = WIDTH / (high[0] - low[0])
    return (triangles - low) * scale, int(np.ceil((high[1] - low[1]) * scale))


def rasterize(triangles, height):
    """Which pixels any triangle covers, with an empty border around them."""
    mask = np.zeros((height + 2, WIDTH + 2), bool)
    for a, b, c in triangles + 1.0:
        x0, y0 = np.floor(np.minimum(np.minimum(a, b), c)).astype(int)
        x1, y1 = np.ceil(np.maximum(np.maximum(a, b), c)).astype(int)
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1, x0:x1] + 0.5
        inside = np.ones(xs.shape, bool)
        for p, q in ((a, b), (b, c), (c, a)):
            inside &= ((q[0] - p[0]) * (ys - p[1]) - (q[1] - p[1]) * (xs - p[0])) * np.sign(area) >= -1e-6
        mask[y0:y1, x0:x1] |= inside
    mask[0], mask[-1], mask[:, 0], mask[:, -1] = False, False, False, False
    return mask


def outlines(mask):
    """Closed loops of pixel corners around the covered area, holes included."""
    following = {}
    for y, x in zip(*np.nonzero(mask)):
        for covered, start, end in (
            (mask[y - 1, x], (x, y), (x + 1, y)), (mask[y, x + 1], (x + 1, y), (x + 1, y + 1)),
            (mask[y + 1, x], (x + 1, y + 1), (x, y + 1)), (mask[y, x - 1], (x, y + 1), (x, y)),
        ):
            if not covered:
                following.setdefault(start, []).append(end)
    loops = []
    while following:
        start = point = next(iter(following))
        loop = []
        while True:
            loop.append(point)
            ends = following[point]
            end = ends.pop()
            if not ends:
                del following[point]
            point = end
            if point == start:
                break
        loops.append(np.array(loop, float))
    return loops


def simplify(points):
    """Douglas-Peucker on an open run of points."""
    if len(points) < 3:
        return points
    along = points[-1] - points[0]
    length = np.hypot(*along)
    offset = points - points[0]
    distance = np.abs(along[0] * offset[:, 1] - along[1] * offset[:, 0]) / length if length > 0 else np.hypot(*offset.T)
    far = int(distance.argmax())
    if distance[far] <= TOLERANCE:
        return points[[0, -1]]
    return np.concatenate([simplify(points[:far + 1])[:-1], simplify(points[far:])])


def trace(source, name):
    triangles, height = side_view(source)
    path = []
    for loop in outlines(rasterize(triangles, height)):
        x, y = loop.T
        if abs(np.dot(x, np.roll(y, 1)) - np.dot(y, np.roll(x, 1))) * 0.5 < MIN_AREA:
            continue
        half = len(loop) // 2  # Closed, so simplify it as two runs.
        corners = np.concatenate([simplify(loop[:half + 1])[:-1], simplify(np.concatenate([loop[half:], loop[:1]]))[:-1]]) - 1.0
        path.append("M" + " ".join(f"{px:g},{py:g}" for px, py in corners) + "Z")

    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name), "w", newline="\n") as file:
        file.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{height}" viewBox="0 0 {WIDTH} {height}">\n')
        file.write(f'<path fill="#fff" fill-rule="evenodd" d="{" ".join(path)}"/>\n</svg>\n')
    print(f"HUD ICONS: {name} is {WIDTH} x {height}, {len(path)} outlines")


trace(os.path.join(ROOT, "etc", "art", "rifle", "SM_Rifle.glb"), "Rifle.svg")
trace(os.path.join(ROOT, "etc", "art", "launcher", "SM_Launcher.glb"), "Launcher.svg")
