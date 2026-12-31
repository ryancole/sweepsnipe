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

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "props")
TEXTURES = os.path.join(ROOT, "etc", "art", "drydock")  # Concrete, steel and wood look the same everywhere.

# Slot: colour, metallic, roughness, texture set. The same as Drydock's.
SURFACES = {
    "SteelDark": ((0.07, 0.075, 0.08), 0.6, 0.5, "Steel"),
    "SteelBare": ((0.36, 0.36, 0.35), 0.9, 0.42, "Steel"),
    "Wood": ((0.34, 0.205, 0.105), 0.0, 0.75, "Wood"),
    "WoodDark": ((0.07, 0.045, 0.028), 0.0, 0.85, "Wood"),
}
parts.SLOTS[:] = list(SURFACES)


def look(slot):
    """A material near enough to the engine's to judge a prop by."""
    color, metallic, roughness, texture = SURFACES[slot]
    material = bpy.data.materials.new(slot)
    material.use_nodes = True
    material.diffuse_color = (*color, 1)
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    scale = nodes.new("ShaderNodeVectorMath")
    scale.operation = "SCALE"
    scale.inputs["Scale"].default_value = 0.5 if texture == "Wood" else 0.25
    links.new(nodes.new("ShaderNodeUVMap").outputs[0], scale.inputs[0])
    images = []
    for use in ("Mask", "Normal"):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(os.path.join(TEXTURES, f"T_Drydock_{texture}_{use}.png"), check_existing=True)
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


def write(name):
    """Writes the module of this name as a prop."""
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
        json.dump({"surfaces": {slot: SURFACES[slot] for slot in used}, "collides": bool(module.cfaces)}, f, indent=1)

    # The scene to look at it in: a floor, a sun, and a camera that has all of it in view.
    scene.collection.objects.link(bpy.data.objects.new(name, mesh))
    low, high = (Vector(pick(v[i] for v in module.verts) for i in range(3)) for pick in (min, max))
    middle, reach = (low + high) / 2, (high - low).length
    floor = bpy.data.meshes.new("Floor")
    floor.from_pydata([(x * 9, y * 9, 0) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [], [(0, 1, 2, 3)])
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
