"""Creates /Game/SweepSnipe/Effects/M_ShotTrail: the unlit, translucent sprite material of bullet trails.

Draws one soft-edged white smoke sprite across UV 0..1. The trail is a ribbon that stays at V 0.5, where the sprite is
solid along its length. No logic: C++ (Effects/ShotTrail.cpp) sets opacity in vertex colour A and edge softness in
vertex colour R.
Parameters: Color (vector) and Brightness (scalar; a little over 1 so fresh smoke catches some bloom).
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the asset in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
NAME = "M_ShotTrail"
PATH = f"{PACKAGE}/{NAME}"

# Across the sprite: a soft-edged streak. Along it: solid in the middle, feathered ends that overlap the neighbours'.
# Higher softness feathers more of both, which is what makes a distant trail look dotted.
SPRITE_HLSL = """
float2 P = abs(UV * 2.0 - 1.0);
float Across = pow(saturate(1.0 - P.x * P.x), lerp(1.0, 2.0, Softness));
float Along = 1.0 - smoothstep(lerp(0.35, 0.0, Softness), lerp(1.0, 0.7, Softness), P.y);
return Across * Along;
"""

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    material = unreal.EditorAssetLibrary.load_asset(PATH)
    lib.delete_all_material_expressions(material)
else:
    material = assets.create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)


def expression(cls, x, y, **properties):
    node = lib.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def custom_input(name):
    item = unreal.CustomInput()
    item.set_editor_property("input_name", name)
    return item


color = expression(unreal.MaterialExpressionVectorParameter, -600, -200, parameter_name="Color",
                   default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
brightness = expression(unreal.MaterialExpressionScalarParameter, -600, 0, parameter_name="Brightness", default_value=1.5)
emissive = expression(unreal.MaterialExpressionMultiply, -300, -100)
lib.connect_material_expressions(color, "", emissive, "A")
lib.connect_material_expressions(brightness, "", emissive, "B")

uv = expression(unreal.MaterialExpressionTextureCoordinate, -900, 200)
vertex = expression(unreal.MaterialExpressionVertexColor, -900, 350)
sprite = expression(unreal.MaterialExpressionCustom, -600, 200, code=SPRITE_HLSL, description="Smoke sprite",
                    output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                    inputs=[custom_input("UV"), custom_input("Softness")])
opacity = expression(unreal.MaterialExpressionMultiply, -300, 250)

connected = [
    lib.connect_material_expressions(uv, "", sprite, "UV"),
    lib.connect_material_expressions(vertex, "R", sprite, "Softness"),
    lib.connect_material_expressions(sprite, "", opacity, "A"),
    lib.connect_material_expressions(vertex, "A", opacity, "B"),
    lib.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY),
]
if not all(connected):
    raise RuntimeError(f"Material wiring failed: {connected}")

lib.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(PATH)

RESULT = f"{PATH} created"
RESULT
