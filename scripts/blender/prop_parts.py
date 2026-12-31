"""What the scripts in props/ share. Each models one prop that any map can place, with the shapes in map_parts.py, and ends with
write(name), which writes to etc/art/props:

- <name>.blend: the prop by itself, with its textures, to look at. Edits there are lost on the next run.
- <name>.glb, <name>_Collision.glb and <name>.json (its surfaces), for scripts/editor/create_props.py to import into Unreal.

A map's script places a prop by its name, without modelling it. Improving a prop then takes its own script and create_props.py: the maps
that have it needn't be built again, unless its collision has changed.
"""

import json
import math
import os

import bpy
from mathutils import Vector

import map_parts as parts
from map_parts import collide, emit, lathe, loft, sweep

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "props")
# Where each kind of texture comes from: they look the same everywhere, and need only one copy.
TEXTURES = {"Concrete": "Drydock", "Steel": "Drydock", "Wood": "Drydock", "Board": "Spillway", "Rock": "Spillway", "Basalt": "Prop", "Sandstone": "Prop"}

# Slot: colour, metallic, roughness, texture set, glow. Board is concrete cast against planks, and what's mossy stands outdoors.
SURFACES = {
    "Concrete": ((0.30, 0.29, 0.27), 0.0, 0.72, "Concrete", 0),
    "MossyConcrete": ((0.27, 0.275, 0.265), 0.0, 0.78, "Concrete", 0),
    "MossyConcreteDark": ((0.15, 0.16, 0.165), 0.0, 0.75, "Concrete", 0),
    "Board": ((0.26, 0.265, 0.255), 0.0, 0.85, "Board", 0),
    "Rock": ((0.17, 0.19, 0.19), 0.0, 0.9, "Rock", 0),
    "Basalt": ((0.085, 0.085, 0.095), 0.0, 0.75, "Basalt", 0),
    "Sandstone": ((0.45, 0.26, 0.14), 0.0, 0.85, "Sandstone", 0),
    "PanelWhite": ((0.56, 0.555, 0.52), 0.1, 0.5, "Steel", 0),
    "PanelGrey": ((0.25, 0.27, 0.28), 0.2, 0.5, "Steel", 0),
    "SteelTeal": ((0.035, 0.17, 0.17), 0.1, 0.48, "Steel", 0),
    "SteelDark": ((0.07, 0.075, 0.08), 0.6, 0.5, "Steel", 0),
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel", 0),
    "HullRed": ((0.30, 0.045, 0.025), 0.1, 0.62, "Steel", 0),
    "HullWhite": ((0.58, 0.57, 0.52), 0.1, 0.5, "Steel", 0),
    "Orange": ((0.72, 0.17, 0.02), 0.1, 0.45, "Steel", 0),
    "HazardPaint": ((0.72, 0.17, 0.02), 0.0, 0.6, "Concrete", 0),
    "Iron": ((0.045, 0.11, 0.085), 0.1, 0.5, "Steel", 0),
    "PaintWhite": ((0.56, 0.56, 0.51), 0.1, 0.5, "Steel", 0),
    "Bronze": ((0.55, 0.30, 0.10), 1.0, 0.32, "Steel", 0),
    "Brass": ((0.50, 0.31, 0.10), 1.0, 0.36, "Steel", 0),
    "Wood": ((0.34, 0.205, 0.105), 0.0, 0.75, "Wood", 0),
    "WoodDark": ((0.07, 0.045, 0.028), 0.0, 0.85, "Wood", 0),
    "Timber": ((0.20, 0.135, 0.08), 0.0, 0.85, "Wood", 0),
    "Rubber": ((0.018, 0.018, 0.019), 0.0, 0.8, "Concrete", 0),
    "Black": ((0.012, 0.013, 0.014), 0.0, 0.7, "Concrete", 0),
    "Marking": ((0.75, 0.74, 0.68), 0.0, 0.6, "Concrete", 0),
    "LampWarm": ((1.0, 0.62, 0.30), 0.0, 0.5, None, 12),
    "LampPale": ((1.0, 0.72, 0.42), 0.0, 0.5, None, 10),
}
parts.SLOTS[:] = list(SURFACES)


def look(slot):
    """A material near enough to the engine's to judge a prop by."""
    color, metallic, roughness, texture, glow = SURFACES[slot]
    if slot in bpy.data.materials:
        return bpy.data.materials[slot]
    material = bpy.data.materials.new(slot)
    material.use_nodes = True
    material.diffuse_color = (*color, 1)
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    if glow:
        shader.inputs["Emission Color"].default_value = (*color, 1)
        shader.inputs["Emission Strength"].default_value = glow
        return material
    scale = nodes.new("ShaderNodeVectorMath")
    scale.operation = "SCALE"
    scale.inputs["Scale"].default_value = 0.5 if texture == "Wood" else 0.25
    links.new(nodes.new("ShaderNodeUVMap").outputs[0], scale.inputs[0])
    images, home = [], TEXTURES[texture]
    for use in ("Mask", "Normal"):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(os.path.join(ROOT, "etc", "art", "props" if home == "Prop" else home.lower(), f"T_{home}_{texture}_{use}.png"), check_existing=True)
        node.image.colorspace_settings.name = "Non-Color"
        links.new(scale.outputs[0], node.inputs[0])
        images.append(node)
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(images[0].outputs[0], split.inputs[0])
    tone = nodes.new("ShaderNodeVectorMath")
    tone.operation = "SCALE"
    tone.inputs[0].default_value = [c * 1.6 for c in color]
    links.new(split.outputs[0], tone.inputs["Scale"])
    links.new(tone.outputs[0], shader.inputs["Base Color"])
    bump = nodes.new("ShaderNodeNormalMap")
    links.new(images[1].outputs[0], bump.inputs["Color"])
    links.new(bump.outputs[0], shader.inputs["Normal"])
    return material


def reflector(matrix, radius, depth, rings=5, sides=28, thickness=0.12, circles=2, sectors=16):
    """A dish of separate panels on a ribbed shell, with a receiver on four legs. matrix puts its bottom at the origin, opening
    along +Z. rings and sides are the collision's; circles and sectors, the panels'."""
    def point(r, a, drop=0.0):
        return matrix @ Vector((r * math.cos(a), r * math.sin(a), depth * (r / radius) ** 2 - drop))

    def ray(d):
        return (matrix.to_3x3() @ Vector(d)).normalized()

    for drop, flip in ((0, False), (thickness, True)):
        verts = [point(radius * i / rings, 2 * math.pi * j / sides, drop) for i in range(rings + 1) for j in range(sides)]
        faces = []
        for i in range(rings):
            for j in range(sides):
                k = (j + 1) % sides
                f = (i * sides + j, (i + 1) * sides + j, (i + 1) * sides + k, i * sides + k)
                f = (f[0], f[1], f[2]) if i == 0 else f
                faces.append(tuple(reversed(f)) if flip else f)
        collide(verts, faces)
    fine, turns = 14, sectors * 6
    shell = [[point(radius * i / fine, 2 * math.pi * j / turns, d) for j in range(turns)] for i, d in
             [(i, 0.02) for i in range(1, fine + 1)] + [(i, thickness * 0.55) for i in range(fine, 0, -1)]]
    loft(shell, "PanelGrey", (True, True), edges=(fine - 1,))
    hub = 0.14 * radius
    for c in range(circles):  # The panels, with a gap round each.
        r0, r1 = hub + (radius - hub) * c / circles + 0.006, hub + (radius - hub) * (c + 1) / circles - 0.006
        for s in range(sectors):
            a0, a1 = 2 * math.pi * s / sectors, 2 * math.pi * (s + 1) / sectors
            steps_r, steps_a = 4, 6
            verts = []
            for i in range(steps_r + 1):
                r = r0 + (r1 - r0) * i / steps_r
                g = 0.006 / r
                verts += [point(r, a0 + g + (a1 - a0 - 2 * g) * j / steps_a, -0.004) for j in range(steps_a + 1)]
            n = steps_a + 1
            faces = [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(steps_r) for j in range(steps_a)]
            rim = [j for j in range(n)] + [i * n + n - 1 for i in range(1, steps_r + 1)] + [steps_r * n + j for j in range(n - 2, -1, -1)] + [i * n for i in range(steps_r - 1, 0, -1)]
            base = len(verts)
            verts += [verts[k] + ray((0, 0, -1)) * 0.022 for k in rim]
            faces += [(rim[k], rim[(k + 1) % len(rim)], base + (k + 1) % len(rim), base + k) for k in range(len(rim))]
            emit(verts, faces, "PanelWhite", None, [0] * (steps_r * steps_a) + [1] * len(rim))
    lathe(matrix @ Vector((0, 0, -0.01)), ray((0, 0, 1)), [(0, hub), (0.03, hub * 0.98), (0.04, hub * 0.9)], "PanelGrey", 40, caps=(False, True))
    ribs = 7 if radius < 4 else 12
    tall = 0.07 * radius + 0.06
    for j in range(ribs):  # Ribs behind, deep at the middle, and the hoops between them.
        a = 2 * math.pi * (j + 0.5) / ribs
        side = ray((-math.sin(a), math.cos(a), 0)) * 0.018
        line = [radius * (0.12 + 0.86 * k / 8) for k in range(9)]
        top = [point(r, a, thickness * 0.5) for r in line]
        low = [point(r, a, thickness * 0.5 + tall * (1.25 - r / radius)) for r in line]
        verts = [p + side for p in top + low] + [p - side for p in top + low]
        faces = []
        for k in range(8):
            faces += [(k, k + 1, 10 + k, 9 + k), (18 + k + 1, 18 + k, 27 + k, 28 + k), (9 + k, 10 + k, 28 + k, 27 + k)]
        faces += [(8, 26, 35, 17), (0, 9, 27, 18)]
        emit(verts, faces, "PanelGrey")
        for k in range(8):
            q = [low[k] + side * 2.6, low[k + 1] + side * 2.6, low[k + 1] - side * 2.6, low[k] - side * 2.6]
            down = ray((0, 0, -1)) * 0.014
            emit(q + [p + down for p in q], [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], "PanelGrey")
    for r in ((0.45, 0.8) if radius < 4 else (0.32, 0.56, 0.8)):
        sweep([point(radius * r, 2 * math.pi * j / 48, thickness * 0.5 + tall * (0.9 - r) + 0.03) for j in range(48)], 0.016 + 0.004 * radius, "SteelDark", 10, closed=True)
    focus = Vector((0, 0, radius * 0.75))
    for j in range(4):
        a = math.pi / 4 + math.pi / 2 * j
        foot = Vector((radius * 0.7 * math.cos(a), radius * 0.7 * math.sin(a), depth * 0.49))
        top = Vector((0.09 * radius ** 0.5 * math.cos(a), 0.09 * radius ** 0.5 * math.sin(a), radius * 0.73))
        sweep([matrix @ foot, matrix @ top], 0.022 + 0.004 * radius, "SteelDark", 14)
        lathe(matrix @ foot, ray((0, 0, 1)), [(0, 0.09), (0.015, 0.09), (0.025, 0.04)], "SteelDark", 16, caps=(False, True))
    q = radius ** 0.5
    lathe(matrix @ focus, ray((0, 0, -1)), [(-0.05 * q, 0.07 * q), (-0.04 * q, 0.1 * q), (0.02 * q, 0.12 * q), (0.03 * q, 0.135 * q), (0.05 * q, 0.135 * q), (0.06 * q, 0.12 * q), (0.11 * radius, 0.16 * q),
                                            (0.115 * radius, 0.185 * q), (0.13 * radius, 0.2 * q), (0.13 * radius, 0.17 * q), (0.06 * radius, 0.1 * q)], "Orange", 40, edges=(3, 7))


def write(name, paints=()):
    """Writes the module of this name as a prop. paints: what a map can have in place of its teal paint."""
    os.makedirs(OUT, exist_ok=True)
    scene, module = bpy.context.scene, parts.modules[name]
    for obj in list(scene.objects):
        bpy.data.objects.remove(obj)
    used = sorted({parts.SLOTS[s] for s in module.slots}, key=parts.SLOTS.index)
    mesh = parts.make_mesh(f"SM_Prop_{name}", module.verts, module.faces, module.slots, {slot: look(slot) for slot in used}, module)
    parts.export(os.path.join(OUT, f"{name}.glb"), [mesh])
    if module.cfaces:
        parts.export(os.path.join(OUT, f"{name}_Collision.glb"), [parts.make_mesh(f"SM_Prop_{name}_Collision", module.cverts, module.cfaces)])
    with open(os.path.join(OUT, f"{name}.json"), "w", newline="\n") as f:
        json.dump({"surfaces": {slot: SURFACES[slot] for slot in used}, "paints": {slot: SURFACES[slot] for slot in paints}, "collides": bool(module.cfaces)}, f, indent=1)

    # The scene to look at it in: a floor, a sun, and a camera that has all of it in view.
    scene.collection.objects.link(bpy.data.objects.new(name, mesh))
    low, high = (Vector(pick(v[i] for v in module.verts) for i in range(3)) for pick in (min, max))
    middle, reach = (low + high) / 2, (high - low).length
    floor = bpy.data.meshes.new("Floor")
    floor.from_pydata([(x * 30, y * 30, 0) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [], [(0, 1, 2, 3)])
    scene.collection.objects.link(bpy.data.objects.new("Floor", floor))
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle = 4, 0.05
    sun.rotation_euler = (math.radians(48), 0, math.radians(25))
    scene.collection.objects.link(sun)
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    camera.location = middle + Vector((0.62, -1.0, 0.55)).normalized() * reach * 2.0
    camera.rotation_euler = (middle - camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.world = bpy.data.worlds.get("World") or bpy.data.worlds.new("World")
    scene.world.color = (0.35, 0.38, 0.42)
    bpy.context.preferences.filepaths.save_version = 0
    path = os.path.join(OUT, f"{name}.blend")
    bpy.ops.wm.save_as_mainfile(filepath=path, compress=True)
    bpy.ops.file.make_paths_relative()
    bpy.ops.wm.save_mainfile(compress=True)
    print("PROP:", name, sum(len(f) - 2 for f in module.faces), "triangles, written to", OUT)
