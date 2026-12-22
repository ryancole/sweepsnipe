"""Import the rifle's spent casing.

Run inside the editor (Python), after scripts/blender/create_casing.py has written etc/art/casing. Re-running rebuilds
everything in place. No logic: Effects/ShellCasing.cpp (C++) throws it and gives it its collision.

- /Game/SweepSnipe/Weapons/SM_Casing: 9.9 cm long, real scale, +Z toward the mouth, origin at the middle. Slot: Brass.
- /Game/SweepSnipe/Weapons/M_Casing: plain brass. Parameters Color and Roughness.
"""

import os

import unreal

FOLDER = "/Game/SweepSnipe/Weapons"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "casing"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

material_path = f"{FOLDER}/M_Casing"
if eal.does_asset_exist(material_path):
    material = unreal.load_asset(material_path)
    lib.delete_all_material_expressions(material)
else:
    material = assets.create_asset("M_Casing", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -500, -100)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(0.78, 0.50, 0.18, 1.0))
metallic = lib.create_material_expression(material, unreal.MaterialExpressionConstant, -500, 150)
metallic.set_editor_property("r", 1.0)
roughness = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, 250)
roughness.set_editor_property("parameter_name", "Roughness")
roughness.set_editor_property("default_value", 0.28)
for node, material_property in ((color, unreal.MaterialProperty.MP_BASE_COLOR), (metallic, unreal.MaterialProperty.MP_METALLIC),
                                (roughness, unreal.MaterialProperty.MP_ROUGHNESS)):
    if not lib.connect_material_property(node, "", material_property):
        raise RuntimeError(f"Couldn't connect {material_property}")
lib.recompile_material(material)
eal.save_asset(material_path)

# The mesh. Its material comes from above, not from the file.
pipeline = unreal.InterchangeGenericAssetsPipeline()
pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
mesh_pipeline.set_editor_property("build_nanite", False)
mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
mesh_pipeline.set_editor_property("collision", False)
mesh_path = f"{FOLDER}/SM_Casing"
if eal.does_asset_exist(mesh_path):
    eal.delete_asset(mesh_path)
task = unreal.AssetImportTask()
for key, value in (("filename", os.path.join(SOURCE, "SM_Casing.glb")), ("destination_path", FOLDER), ("destination_name", "SM_Casing"),
                   ("automated", True), ("replace_existing", True), ("save", False)):
    task.set_editor_property(key, value)
override = unreal.InterchangePipelineStackOverride()
override.add_pipeline(pipeline)
task.set_editor_property("options", override)
assets.import_asset_tasks([task])
mesh = unreal.load_asset(mesh_path)
if not mesh:
    raise RuntimeError("Importing SM_Casing.glb made no mesh")

slot = unreal.StaticMaterial()
slot.set_editor_property("material_interface", material)
slot.set_editor_property("material_slot_name", "Brass")
mesh.set_editor_property("static_materials", [slot])

reduction = unreal.StaticMeshReductionOptions()
reduction.set_editor_property("auto_compute_lod_screen_size", False)
levels = []
for triangles, screen_size in ((1.0, 1.0), (0.3, 0.06), (0.08, 0.02)):
    level = unreal.StaticMeshReductionSettings()
    level.set_editor_property("percent_triangles", triangles)
    level.set_editor_property("screen_size", screen_size)
    levels.append(level)
reduction.set_editor_property("reduction_settings", levels)
unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_lods(mesh, reduction)
eal.save_asset(mesh_path)

bounds = mesh.get_bounding_box()
RESULT = f"{mesh_path}: {mesh.get_num_triangles(0)} triangles, bounds {bounds.min} .. {bounds.max}"
unreal.log(RESULT)
RESULT
