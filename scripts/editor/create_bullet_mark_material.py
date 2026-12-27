"""Creates /Game/SweepSnipe/Effects/M_BulletMark: the decal a bullet leaves on a wall or the ground.

A dark hole, a chipped crater around it with a dented normal, and a soft scorch that fades out before the decal's edge.
All drawn from UV 0..1, no textures. Surfaces side-on to the decal are left out, or it would smear along them. No logic: C++ (Effects/BulletMark.cpp) places, sizes and turns it.
Parameters: HoleColor, ChipColor (vectors).
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the asset in place.
"""
import unreal

PACKAGE = "/Game/SweepSnipe/Effects"
NAME = "M_BulletMark"
PATH = f"{PACKAGE}/{NAME}"

# How far out a pixel is, 0 in the middle and 1 at the edge, with a jagged outline.
RADIUS = """
float2 P = UV * 2.0 - 1.0;
float D = length(P);
float A = atan2(P.y, P.x);
float Jag = sin(A * 3.0 + 1.3) * 0.40 + sin(A * 7.0 + 0.4) * 0.35 + sin(A * 13.0 + 2.1) * 0.25;
float Hole = 1.0 - smoothstep(0.20, 0.27, D * (1.0 + 0.08 * Jag));
float Chip = 1.0 - smoothstep(0.42, 0.50, D * (1.0 + 0.28 * Jag));
"""

# x: hole, y: chipped crater, z: opacity.
MASKS_HLSL = RADIUS + """
float Scorch = 0.45 * pow(saturate(1.0 - D), 1.5);
return float3(Hole, Chip, saturate(max(max(Hole, Chip * 0.9), Scorch)));
"""

# The crater's wall leans toward the middle, steepest halfway out. Flat outside it.
NORMAL_HLSL = RADIUS + """
float Slope = Chip * smoothstep(0.05, 0.30, D) * (0.8 + 0.3 * Jag);
return normalize(float3(-P / max(D, 0.001) * Slope, 1.0));
"""

# How squarely the surface drawn here faces the decal: 0 side-on, 1 from about 55 degrees. Position is relative to the camera.
FACING_HLSL = """
float3 N = cross(ddx(Position), ddy(Position));
return smoothstep(0.35, 0.55, abs(dot(N, Axis)) / max(length(N) * length(Axis), 1e-8));
"""

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    material = unreal.EditorAssetLibrary.load_asset(PATH)
    lib.delete_all_material_expressions(material)
else:
    material = assets.create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)


def expression(cls, x, y, **properties):
    node = lib.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def custom(code, description, y, names=("UV",), output=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    inputs = []
    for name in names:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    return expression(unreal.MaterialExpressionCustom, -900, y, code=code, description=description, output_type=output, inputs=inputs)


def channel(name, y):
    return expression(unreal.MaterialExpressionComponentMask, -650, y, r=name == "r", g=name == "g", b=name == "b", a=False)


uv = expression(unreal.MaterialExpressionTextureCoordinate, -1150, 100)
masks = custom(MASKS_HLSL, "Bullet mark masks", 0)
normal = custom(NORMAL_HLSL, "Bullet mark normal", 400)
hole, chip, opacity = channel("r", -100), channel("g", 0), channel("b", 100)

position = expression(unreal.MaterialExpressionWorldPosition, -1400, 650,
                      world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
# Decals project along their local X. Their tangent space isn't set up, so only the local one can be used here.
out = expression(unreal.MaterialExpressionConstant3Vector, -1400, 800, constant=unreal.LinearColor(1.0, 0.0, 0.0, 0.0))
axis = expression(unreal.MaterialExpressionTransform, -1150, 800,
                  transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
facing = custom(FACING_HLSL, "Facing the decal", 650, ("Position", "Axis"), unreal.CustomMaterialOutputType.CMOT_FLOAT1)
visible = expression(unreal.MaterialExpressionMultiply, -400, 100)

scorch_color = expression(unreal.MaterialExpressionConstant3Vector, -650, -500, constant=unreal.LinearColor(0.02, 0.018, 0.016, 1.0))
chip_color = expression(unreal.MaterialExpressionVectorParameter, -650, -400, parameter_name="ChipColor",
                        default_value=unreal.LinearColor(0.16, 0.15, 0.14, 1.0))
hole_color = expression(unreal.MaterialExpressionVectorParameter, -650, -250, parameter_name="HoleColor",
                        default_value=unreal.LinearColor(0.004, 0.004, 0.004, 1.0))
chipped = expression(unreal.MaterialExpressionLinearInterpolate, -400, -350)
color = expression(unreal.MaterialExpressionLinearInterpolate, -200, -250)
roughness = expression(unreal.MaterialExpressionConstant, -200, 200, r=0.95)

connected = [
    lib.connect_material_expressions(uv, "", masks, "UV"),
    lib.connect_material_expressions(uv, "", normal, "UV"),
    lib.connect_material_expressions(masks, "", hole, ""),
    lib.connect_material_expressions(masks, "", chip, ""),
    lib.connect_material_expressions(masks, "", opacity, ""),
    lib.connect_material_expressions(position, "", facing, "Position"),
    lib.connect_material_expressions(out, "", axis, ""),
    lib.connect_material_expressions(axis, "", facing, "Axis"),
    lib.connect_material_expressions(opacity, "", visible, "A"),
    lib.connect_material_expressions(facing, "", visible, "B"),
    lib.connect_material_expressions(scorch_color, "", chipped, "A"),
    lib.connect_material_expressions(chip_color, "", chipped, "B"),
    lib.connect_material_expressions(chip, "", chipped, "Alpha"),
    lib.connect_material_expressions(chipped, "", color, "A"),
    lib.connect_material_expressions(hole_color, "", color, "B"),
    lib.connect_material_expressions(hole, "", color, "Alpha"),
    lib.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR),
    lib.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS),
    lib.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL),
    lib.connect_material_property(visible, "", unreal.MaterialProperty.MP_OPACITY),
]
if not all(connected):
    raise RuntimeError(f"Material wiring failed: {connected}")

lib.recompile_material(material)
unreal.EditorAssetLibrary.save_asset(PATH)

RESULT = f"{PATH} created"
RESULT
