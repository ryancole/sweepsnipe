"""Creates /Game/SweepSnipe/Effects/M_ShotTrail: an unlit, translucent, two-sided material for bullet trails.

Parameters: Color (vector, emissive) and Opacity (scalar). No logic; ShotEffects fades Opacity from C++.
Run in the editor's Python (e.g. through unreal-mcp). Rerunning replaces the asset.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
NAME = "M_ShotTrail"
PATH = f"{PACKAGE}/{NAME}"

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    unreal.EditorAssetLibrary.delete_asset(PATH)

material = assets.create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)

color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -400, 0)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

opacity = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -400, 200)
opacity.set_editor_property("parameter_name", "Opacity")
opacity.set_editor_property("default_value", 1.0)

lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
lib.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(PATH)

RESULT = f"{PATH} created"
RESULT
