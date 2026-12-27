"""Import the rocket launcher and its rocket into /Game/SweepSnipe/Weapons: meshes, textures and materials.

Run inside the editor (Python), after scripts/blender/create_launcher.py has written the files in etc/art/launcher, and
after create_rifle.py and create_grenade.py, whose materials it makes instances of. Re-running rebuilds everything. No
logic: C++ (Player/SweepSnipeCharacter.cpp, Weapons/Rocket.cpp) moves the pieces.

- SM_Launcher: forward is +X, up is +Z, the origin is the grip and the scale is real.
- SM_Launcher_Frame, SM_Launcher_Tubes: the same launcher in pieces, sharing its origin, for one in someone's hands.
- SM_Rocket: a rocket in flight, forward +X, origin at its middle.
- MI_Launcher*: instances of M_Rifle with T_Launcher_Mask and T_Launcher_Normal. MI_Rocket*: of M_Grenade, and of
  M_GrenadeGlow for the flame.
"""

import os

import unreal

FOLDER = "/Game/SweepSnipe/Weapons"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "launcher"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_file(file_name, asset_name, pipeline=None):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(SOURCE, file_name)), ("destination_path", FOLDER), ("destination_name", asset_name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    if pipeline:
        override = unreal.InterchangePipelineStackOverride()
        override.add_pipeline(pipeline)
        task.set_editor_property("options", override)
    assets.import_asset_tasks([task])
    asset = unreal.load_asset(f"{FOLDER}/{asset_name}")
    if not asset:
        raise RuntimeError(f"Importing {file_name} made no {asset_name}")
    return asset


def import_texture(name, compression, flip_green=False):
    texture = import_file(f"{name}.png", name)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("flip_green_channel", flip_green)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WEAPON)
    eal.save_asset(f"{FOLDER}/{name}")
    return texture


def instance(name, parent, colors, scalars, textures=None):
    path = f"{FOLDER}/{name}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(result, unreal.load_asset(parent))
    for key, value in colors.items():
        lib.set_material_instance_vector_parameter_value(result, key, unreal.LinearColor(*value, 1.0))
    for key, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(result, key, value)
    for key, value in (textures or {}).items():
        lib.set_material_instance_texture_parameter_value(result, key, value)
        if lib.get_material_instance_texture_parameter_value(result, key) != value:
            raise RuntimeError(f"{parent} has no texture parameter {key}: run create_rifle.py again")
    lib.update_material_instance(result)
    eal.save_asset(path)
    return result


surface = {
    "Mask": import_texture("T_Launcher_Mask", unreal.TextureCompressionSettings.TC_MASKS),
    "Grain": import_texture("T_Launcher_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, flip_green=True),  # Blender's green is up.
}


def launcher_instance(slot, color, edge, metallic, edge_metallic, roughness, edge_roughness, wear):
    return instance(f"MI_Launcher{slot}", f"{FOLDER}/M_Rifle", {"Color": color, "EdgeColor": edge}, {
        "Metallic": metallic, "EdgeMetallic": edge_metallic, "Roughness": roughness, "EdgeRoughness": edge_roughness, "Wear": wear}, surface)


LAUNCHER = {
    "Body": launcher_instance("Body", (0.062, 0.072, 0.050), (0.22, 0.22, 0.20), 0.0, 0.9, 0.55, 0.4, 0.8),
    "Shell": launcher_instance("Shell", (0.34, 0.33, 0.29), (0.16, 0.15, 0.13), 0.0, 0.0, 0.5, 0.65, 0.8),
    "Accent": launcher_instance("Accent", (0.50, 0.105, 0.012), (0.30, 0.20, 0.14), 0.0, 0.0, 0.5, 0.6, 0.9),
    "Metal": launcher_instance("Metal", (0.075, 0.077, 0.085), (0.36, 0.36, 0.37), 1.0, 1.0, 0.42, 0.28, 0.8),
    "Polymer": launcher_instance("Polymer", (0.010, 0.010, 0.011), (0.022, 0.022, 0.024), 0.0, 0.0, 0.78, 0.6, 0.6),
    "Marking": launcher_instance("Marking", (0.42, 0.42, 0.38), (0.42, 0.42, 0.38), 0.0, 0.0, 0.6, 0.6, 0.0),
    "Lens": unreal.load_asset(f"{FOLDER}/M_RifleLens"),
}
ROCKET = {
    "Shell": instance("MI_RocketShell", f"{FOLDER}/M_Grenade", {"Color": (0.34, 0.33, 0.29), "RimColor": (0.4, 0.4, 0.38)}, {"Metallic": 0.0, "Roughness": 0.5}),
    "Accent": instance("MI_RocketAccent", f"{FOLDER}/M_Grenade", {"Color": (0.50, 0.105, 0.012), "RimColor": (0.6, 0.2, 0.06)}, {"Metallic": 0.0, "Roughness": 0.45}),
    "Metal": instance("MI_RocketMetal", f"{FOLDER}/M_Grenade", {"Color": (0.075, 0.077, 0.085), "RimColor": (0.2, 0.2, 0.22)}, {"Metallic": 1.0, "Roughness": 0.4}),
    "Flame": instance("MI_RocketFlame", "/Game/SweepSnipe/Effects/M_GrenadeGlow", {"Color": (1.0, 0.38, 0.08)}, {"Brightness": 25.0}),
}

# The meshes. Their materials come from above, not from the files.
pipeline = unreal.InterchangeGenericAssetsPipeline()
pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
for key in ("build_nanite", "generate_lightmap_u_vs", "collision"):
    mesh_pipeline.set_editor_property(key, False)


def import_mesh(name, materials):
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mesh = import_file(f"{name}.glb", name, pipeline)
    slots = []
    for old in mesh.get_editor_property("static_materials"):
        slot_name = str(old.get_editor_property("material_slot_name"))
        slot = unreal.StaticMaterial()
        slot.set_editor_property("material_interface", materials[slot_name])
        slot.set_editor_property("material_slot_name", slot_name)
        slots.append(slot)
    mesh.set_editor_property("static_materials", slots)
    # In others' hands it's in pieces all the time, unlike the rifle, so they get levels of detail too.
    reduction = unreal.StaticMeshReductionOptions()
    reduction.set_editor_property("auto_compute_lod_screen_size", False)
    levels = []
    for triangles, screen_size in ((1.0, 1.0), (0.4, 0.3), (0.12, 0.1), (0.04, 0.035)):
        level = unreal.StaticMeshReductionSettings()
        level.set_editor_property("percent_triangles", triangles)
        level.set_editor_property("screen_size", screen_size)
        levels.append(level)
    reduction.set_editor_property("reduction_settings", levels)
    mesh_editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    mesh_editor.set_lods(mesh, reduction)
    if name == "SM_Launcher":  # The pickup, which is a physics body.
        mesh_editor.remove_collisions(mesh)
        mesh_editor.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    eal.save_asset(path)
    return mesh


meshes = [import_mesh(name, LAUNCHER) for name in ("SM_Launcher", "SM_Launcher_Frame", "SM_Launcher_Tubes")] + [import_mesh("SM_Rocket", ROCKET)]
RESULT = "\n".join(f"{m.get_name()}: {m.get_num_triangles(0)} triangles, bounds {m.get_bounding_box().min} .. {m.get_bounding_box().max}" for m in meshes)
unreal.log(RESULT)
RESULT
