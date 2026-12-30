"""Creates /Game/SweepSnipe/Effects/M_Globe, the turning Earth behind the matchmaking search, its map T_Globe, and M_GlobeDot,
the glowing dot for where the game is played.

The map is etc/art/globe/T_Globe.png, drawn by scripts/blender/create_globe_map.py. The material is for Slate and fills its
box with the globe, large and partly past the right edge, on a dark blue background. No logic: C++ (UI/SGlobe.cpp) sets the
parameters Aspect (the box's width by its height), Turn (how far the Earth has turned, in radians) and Scale, and fades it
with the vertex color. It puts the dots where this shader has their places, so it has the same numbers: change both.
Run in the editor's Python (e.g. through unreal-mcp). Rerunning rebuilds the assets in place.
"""
import os

import unreal

FOLDER = "/Game/SweepSnipe/Effects"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "globe", "T_Globe.png"))

CODE = """
// Heights of the box are the unit. The globe's center is off to the right.
const float Radius = 0.64 * Scale;
const float2 P = float2(UV.x * Aspect - (Aspect - 0.52), 0.38 - UV.y) / Radius;
const float Pixel = max(length(ddy(P)), 1e-5);
const float R = length(P);
const float Z = sqrt(saturate(1.0 - R * R));

// The axis leans to the left and toward the viewer.
float2 Lean, Tip;
sincos(radians(-20.0), Lean.x, Lean.y);
sincos(radians(22.0), Tip.x, Tip.y);
const float2 Q = float2(P.x * Lean.y - P.y * Lean.x, P.x * Lean.x + P.y * Lean.y);
const float3 N = float3(Q.x, Q.y * Tip.y + Z * Tip.x, Z * Tip.y - Q.y * Tip.x);
const float Latitude = asin(clamp(N.y, -1.0, 1.0));
const float Longitude = atan2(N.x, N.z) + Turn;
const float Around = max(cos(Latitude), 0.05);

// The level is worked out here: the longitude jumps at the back, which would show as a seam.
const float Level = log2(max(2048.0 / PI * Pixel / max(min(Z, Around), 0.1), 1.0));
const float3 Map = Texture2DSampleLevel(Earth, EarthSampler, float2(Longitude / (2.0 * PI) + 0.5, 0.5 - Latitude / PI), Level).rgb;

const float3 Haze = float3(0.05, 0.09, 0.30);
float3 Globe = lerp(float3(0.006, 0.010, 0.036), float3(0.045, 0.075, 0.24) * (2.3 * Map.r * Map.r), Map.b);
Globe += float3(0.088, 0.143, 0.396) * pow(saturate(Map.g), 1.5);

// Every 15 degrees. Those going north stop short of the poles, where they'd meet.
const float Step = radians(15.0);
const float2 Line = abs(frac(float2(Latitude, Longitude) / Step + 0.5) - 0.5) * Step * float2(1.0, Around);
const float2 Width = Pixel / max(Z, 0.15) * float2(0.6, 2.2);
const float2 Grid = 1.0 - smoothstep(Width.x, Width.y, Line);
Globe += float3(0.008, 0.013, 0.035) * max(Grid.x, Grid.y * smoothstep(0.1, 0.3, Around));

Globe *= 0.35 + 0.65 * saturate(dot(float3(P, Z), float3(-0.45, 0.55, 0.7)));
Globe += Haze * (0.5 * pow(1.0 - Z, 3.0));

const float3 Space = float3(0.010, 0.016, 0.055) * (1.4 - 0.9 * UV.y) + Haze * (0.42 * exp(-9.0 * max(R - 1.0, 0.0)));
const float3 Color = lerp(Globe, Space, smoothstep(1.0 - 1.5 * Pixel, 1.0 + 1.5 * Pixel, R));
// Grain too fine to see, against bands in the dark.
const float Grain = frac(52.9829189 * frac(dot(UV * float2(Aspect, 1.0) / (Pixel * Radius), float2(0.06711056, 0.00583715)))) - 0.5;
return max(Color + Grain * 0.0012, 0.0);
"""

DOT_CODE = """
const float R = 2.0 * length(UV - 0.5);
const float Core = 1.0 - smoothstep(0.10, 0.24, R);
return float4(lerp(Tint.rgb, 1.0, 0.75 * Core), saturate(Core + 0.75 * pow(saturate(1.0 - R), 2.2)));
"""

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

task = unreal.AssetImportTask()
task.set_editor_property("filename", SOURCE)
task.set_editor_property("destination_path", FOLDER)
task.set_editor_property("destination_name", "T_Globe")
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", True)
task.set_editor_property("save", False)
assets.import_asset_tasks([task])
texture = unreal.load_asset(f"{FOLDER}/T_Globe")
if not isinstance(texture, unreal.Texture2D):
    raise RuntimeError(f"Importing {SOURCE} made no texture")
texture.set_editor_property("srgb", False)
texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
texture.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
texture.set_editor_property("never_stream", True)  # Slate doesn't ask for the sizes it needs.
eal.save_asset(f"{FOLDER}/T_Globe")

path = f"{FOLDER}/M_Globe"
if eal.does_asset_exist(path):
    material = unreal.load_asset(path)
    lib.delete_all_material_expressions(material)
else:
    material = assets.create_asset("M_Globe", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

globe = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -400, 0)
globe.set_editor_property("code", CODE)
globe.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
inputs = []
for name in ("UV", "Earth", "Aspect", "Turn", "Scale"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
globe.set_editor_property("inputs", inputs)

uv = lib.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -800, -200)
earth = lib.create_material_expression(material, unreal.MaterialExpressionTextureObject, -800, 0)
earth.set_editor_property("texture", texture)
earth.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
connected = [
    lib.connect_material_expressions(uv, "", globe, "UV"),
    lib.connect_material_expressions(earth, "", globe, "Earth"),
]
for name, default, y in (("Aspect", 16.0 / 9.0, 200), ("Turn", 0.0, 300), ("Scale", 1.0, 400)):
    node = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -800, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    connected.append(lib.connect_material_expressions(node, "", globe, name))
vertex = lib.create_material_expression(material, unreal.MaterialExpressionVertexColor, -400, 300)
connected.append(lib.connect_material_property(globe, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
connected.append(lib.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_OPACITY))
if not all(connected):
    raise RuntimeError(f"Material wiring failed: {connected}")

lib.recompile_material(material)
eal.save_asset(path)

path = f"{FOLDER}/M_GlobeDot"
if eal.does_asset_exist(path):
    dot = unreal.load_asset(path)
    lib.delete_all_material_expressions(dot)
else:
    dot = assets.create_asset("M_GlobeDot", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
dot.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
dot.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
glow = lib.create_material_expression(dot, unreal.MaterialExpressionCustom, -700, 0)
glow.set_editor_property("code", DOT_CODE)
glow.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
inputs = []
for name in ("UV", "Tint"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
glow.set_editor_property("inputs", inputs)
uv = lib.create_material_expression(dot, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
tint = lib.create_material_expression(dot, unreal.MaterialExpressionVertexColor, -1000, 200)
color = lib.create_material_expression(dot, unreal.MaterialExpressionComponentMask, -450, 0)
alpha = lib.create_material_expression(dot, unreal.MaterialExpressionComponentMask, -450, 150)
for mask, channels in ((color, "rgb"), (alpha, "a")):
    for channel in "rgba":
        mask.set_editor_property(channel, channel in channels)
opacity = lib.create_material_expression(dot, unreal.MaterialExpressionMultiply, -250, 200)
connected = [
    lib.connect_material_expressions(uv, "", glow, "UV"),
    lib.connect_material_expressions(tint, "", glow, "Tint"),
    lib.connect_material_expressions(glow, "", color, ""),
    lib.connect_material_expressions(glow, "", alpha, ""),
    lib.connect_material_expressions(alpha, "", opacity, "A"),
    lib.connect_material_expressions(tint, "A", opacity, "B"),
    lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    lib.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY),
]
if not all(connected):
    raise RuntimeError(f"Material wiring failed: {connected}")
lib.recompile_material(dot)
eal.save_asset(path)

RESULT = "The globe's materials are created"
unreal.log(RESULT)
RESULT
