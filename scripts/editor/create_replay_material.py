"""Creates /Game/SweepSnipe/Effects/M_ReplayShot: the unlit, translucent, two-sided material of what a replay draws for a shot.

No logic: C++ (Replay/ReplayShot.cpp) sets the color and opacity of every corner in its vertex color.
Parameter: Brightness (scalar).
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the asset in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
NAME = "M_ReplayShot"
PATH = f"{PACKAGE}/{NAME}"

lib = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    material = unreal.EditorAssetLibrary.load_asset(PATH)
    lib.delete_all_material_expressions(material)
else:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)

vertex = lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -600, 0)
brightness = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -600, 200)
brightness.set_editor_property("parameter_name", "Brightness")
brightness.set_editor_property("default_value", 1.5)
emissive = lib.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)

connected = [
    lib.connect_material_expressions(vertex, "", emissive, "A"),
    lib.connect_material_expressions(brightness, "", emissive, "B"),
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    lib.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_OPACITY),
]
if not all(connected):
    raise RuntimeError(f"Material wiring failed: {connected}")

lib.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(PATH)

RESULT = f"{PATH} created"
RESULT
