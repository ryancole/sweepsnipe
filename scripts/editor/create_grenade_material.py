"""Creates /Game/SweepSnipe/Effects/M_GrenadeGlow: the unlit, glowing surface of a sticky grenade.

No logic: C++ (Weapons/StickyGrenade.cpp) sets the Color (vector) and pulses the Brightness (scalar).
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the asset in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
NAME = "M_GrenadeGlow"
PATH = f"{PACKAGE}/{NAME}"

lib = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    material = unreal.EditorAssetLibrary.load_asset(PATH)
    lib.delete_all_material_expressions(material)
else:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -600, -100)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(1.0, 0.35, 0.05, 1.0))
brightness = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -600, 150)
brightness.set_editor_property("parameter_name", "Brightness")
brightness.set_editor_property("default_value", 6.0)
emissive = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)
lib.connect_material_expressions(color, "", emissive, "A")
lib.connect_material_expressions(brightness, "", emissive, "B")
lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

lib.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(PATH)
