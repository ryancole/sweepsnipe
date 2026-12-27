"""Import the sticky grenade: its mesh, its materials and the material of its smoke.

Run inside the editor (Python), after scripts/blender/create_grenade.py has written etc/art/grenade. Re-running rebuilds
everything in place. No logic: C++ (Weapons/StickyGrenade.cpp, Effects/PlasmaSmoke.cpp) drives the parameters.

- /Game/SweepSnipe/Weapons/SM_Grenade: 12 cm across, real scale. Slots: Shell, Metal and Core.
- /Game/SweepSnipe/Weapons/M_Grenade, with MI_GrenadeShell (blue lacquer) and MI_GrenadeMetal: the solid surfaces.
- /Game/SweepSnipe/Effects/M_GrenadeGlow: the core, churning light. Parameters Color and Brightness.
- /Game/SweepSnipe/Effects/M_PlasmaSmoke: one soft billow per sprite. Vertex colour is the smoke's colour and opacity;
  the whole part of the UV picks a different billow and the fraction 0.25..0.75 is the sprite.
"""

import os

import unreal

WEAPONS = "/Game/SweepSnipe/Weapons"
EFFECTS = "/Game/SweepSnipe/Effects"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "grenade"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

# Smooth noise, as a struct because a Custom node's code is a function body.
NOISE = """
struct FNoise
{
	float Hash(float3 P) { return frac(sin(dot(P, float3(127.1, 311.7, 74.7))) * 43758.5453); }
	float Value(float3 P)
	{
		float3 I = floor(P);
		float3 F = frac(P);
		F = F * F * (3.0 - 2.0 * F);
		float2 Z = float2(0.0, 1.0);
		float4 Low = float4(Hash(I + Z.xxx), Hash(I + Z.yxx), Hash(I + Z.xyx), Hash(I + Z.yyx));
		float4 High = float4(Hash(I + Z.xxy), Hash(I + Z.yxy), Hash(I + Z.xyy), Hash(I + Z.yyy));
		float4 Mid = lerp(Low, High, F.z);
		return lerp(lerp(Mid.x, Mid.y, F.x), lerp(Mid.z, Mid.w, F.x), F.y);
	}
	float Cloud(float3 P) { return 0.55 * Value(P) + 0.3 * Value(P * 2.1 + 5.2) + 0.15 * Value(P * 4.3 + 1.7); }
} Noise;
"""


def fresh_material(folder, name):
    """An empty material: the existing asset cleared (so whatever uses it keeps its reference), or a new one."""
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
        return material, path
    return assets.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew()), path


def expression(material, cls, x, y, **properties):
    node = lib.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def scalar(material, name, default, x, y):
    return expression(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)


def color(material, name, default, x, y):
    return expression(material, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*default, 1.0))


def connect(source, output, target, name):
    if not lib.connect_material_expressions(source, output, target, name):
        raise RuntimeError(f"Couldn't connect {name}")


def custom(material, x, y, code, inputs, output_type):
    """A Custom node. inputs: {name: (source node, output name)}."""
    names = []
    for name in inputs:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        names.append(item)
    node = expression(material, unreal.MaterialExpressionCustom, x, y, code=code, output_type=output_type, inputs=names)
    for name, (source, output) in inputs.items():
        connect(source, output, node, name)
    return node


def output(node, name, material_property):
    if not lib.connect_material_property(node, name, material_property):
        raise RuntimeError(f"Couldn't connect {material_property}")


def finish(material, path):
    lib.recompile_material(material)
    eal.save_asset(path)
    return material


def surface_material():
    material, path = fresh_material(WEAPONS, "M_Grenade")
    base = color(material, "Color", (0.05, 0.05, 0.05), -900, -200)
    rim = color(material, "RimColor", (0.1, 0.1, 0.1), -900, 0)
    fresnel = expression(material, unreal.MaterialExpressionFresnel, -900, 200, exponent=3.0, base_reflect_fraction=0.0)
    # Lacquer shifts lighter where it's seen edge-on, which also keeps the outline readable against dark ground.
    tint = expression(material, unreal.MaterialExpressionLinearInterpolate, -500, -100)
    connect(base, "", tint, "A")
    connect(rim, "", tint, "B")
    connect(fresnel, "", tint, "Alpha")
    output(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    output(scalar(material, "Metallic", 1.0, -500, 100), "", unreal.MaterialProperty.MP_METALLIC)
    output(scalar(material, "Roughness", 0.4, -500, 200), "", unreal.MaterialProperty.MP_ROUGHNESS)
    return finish(material, path)


def surface_instance(parent, slot, colors, scalars):
    path = f"{WEAPONS}/MI_Grenade{slot}"
    instance = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Grenade{slot}", WEAPONS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(instance, parent)
    for key, value in colors.items():
        lib.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value, 1.0))
    for key, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(instance, key, value)
    lib.update_material_instance(instance)
    eal.save_asset(path)
    return instance


def glow_material():
    material, path = fresh_material(EFFECTS, "M_GrenadeGlow")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    normal = expression(material, unreal.MaterialExpressionVertexNormalWS, -1000, 200)
    local = expression(material, unreal.MaterialExpressionTransform, -800, 200,
                       transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                       transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    connect(normal, "", local, "")
    code = NOISE + "\n".join([
        "float3 P = normalize(Direction) * 2.6;",
        "float Churn = Noise.Cloud(P + float3(0.0, 0.0, Time * 1.3));",
        "float Vein = 1.0 - abs(2.0 * Noise.Cloud(P * 1.7 - float3(Time * 0.9, 0.0, 0.0)) - 1.0);",
        "return Color.rgb * Brightness * (0.35 + 0.9 * Churn + 0.9 * pow(Vein, 6.0));",
    ])
    node = custom(material, -400, 0, code, {
        "Direction": (local, ""),
        "Time": (expression(material, unreal.MaterialExpressionTime, -800, 350), ""),
        "Color": (color(material, "Color", (0.02, 0.14, 1.0), -800, -200), ""),
        "Brightness": (scalar(material, "Brightness", 2.5, -800, 0), ""),
    }, FLOAT3)
    output(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return finish(material, path)


def smoke_material():
    material, path = fresh_material(EFFECTS, "M_PlasmaSmoke")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    uv = expression(material, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    vertex = expression(material, unreal.MaterialExpressionVertexColor, -900, 200)
    shape = NOISE + "\n".join([
        "float2 P = (frac(UV) - 0.25) * 4.0 - 1.0;",
        "float Cloud = Noise.Cloud(float3(P * 1.7 + 20.0, floor(UV.x) * 3.7 + 0.5));",
    ])
    density = custom(material, -500, 200, shape + "\n".join([
        "float Edge = saturate(1.0 - dot(P, P));",
        "return smoothstep(0.12, 0.75, Edge * (0.25 + 1.4 * Cloud)) * smoothstep(0.0, 0.25, Edge) * Opacity;",
    ]), {"UV": (uv, ""), "Opacity": (vertex, "A")}, FLOAT1)
    # Thicker parts of the billow are darker, so it has folds.
    tint = custom(material, -500, 0, shape + "return Color * Brightness * lerp(1.4, 0.35, smoothstep(0.3, 0.7, Cloud));", {
        "UV": (uv, ""), "Color": (vertex, ""), "Brightness": (scalar(material, "Brightness", 1.6, -900, 400), ""),
    }, FLOAT3)
    soft = expression(material, unreal.MaterialExpressionDepthFade, -200, 200, fade_distance_default=30.0)
    connect(density, "", soft, "Opacity")
    output(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(soft, "", unreal.MaterialProperty.MP_OPACITY)
    return finish(material, path)


surface = surface_material()
materials = {
    "Shell": surface_instance(surface, "Shell", {"Color": (0.012, 0.045, 0.36), "RimColor": (0.08, 0.28, 0.9)}, {"Metallic": 0.85, "Roughness": 0.24}),
    "Metal": surface_instance(surface, "Metal", {"Color": (0.085, 0.09, 0.105), "RimColor": (0.2, 0.22, 0.26)}, {"Metallic": 1.0, "Roughness": 0.38}),
    "Core": glow_material(),
}
smoke_material()

# The mesh. Its materials come from above, not from the file.
pipeline = unreal.InterchangeGenericAssetsPipeline()
pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
mesh_pipeline.set_editor_property("build_nanite", False)
mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
mesh_pipeline.set_editor_property("collision", False)
mesh_path = f"{WEAPONS}/SM_Grenade"
if eal.does_asset_exist(mesh_path):
    eal.delete_asset(mesh_path)
task = unreal.AssetImportTask()
for key, value in (("filename", os.path.join(SOURCE, "SM_Grenade.glb")), ("destination_path", WEAPONS), ("destination_name", "SM_Grenade"),
                   ("automated", True), ("replace_existing", True), ("save", False)):
    task.set_editor_property(key, value)
override = unreal.InterchangePipelineStackOverride()
override.add_pipeline(pipeline)
task.set_editor_property("options", override)
assets.import_asset_tasks([task])
mesh = unreal.load_asset(mesh_path)
if not mesh:
    raise RuntimeError("Importing SM_Grenade.glb made no mesh")

slots = []
for old in mesh.get_editor_property("static_materials"):
    name = str(old.get_editor_property("material_slot_name"))  # Code finds the Core slot by name.
    slot = unreal.StaticMaterial()
    slot.set_editor_property("material_interface", materials[name])
    slot.set_editor_property("material_slot_name", name)
    slots.append(slot)
if len(slots) != len(materials):
    raise RuntimeError(f"Expected the slots {list(materials)}, got {len(slots)}")
mesh.set_editor_property("static_materials", slots)

reduction = unreal.StaticMeshReductionOptions()
reduction.set_editor_property("auto_compute_lod_screen_size", False)
levels = []
for triangles, screen_size in ((1.0, 1.0), (0.3, 0.15), (0.08, 0.05), (0.02, 0.015)):
    level = unreal.StaticMeshReductionSettings()
    level.set_editor_property("percent_triangles", triangles)
    level.set_editor_property("screen_size", screen_size)
    levels.append(level)
reduction.set_editor_property("reduction_settings", levels)
mesh_editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mesh_editor.set_lods(mesh, reduction)
# For pickups, which are physics bodies. It has flat sides, so it rolls to a stop.
mesh_editor.remove_collisions(mesh)
mesh_editor.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
eal.save_asset(mesh_path)

bounds = mesh.get_bounding_box()
RESULT = f"{mesh_path}: {mesh.get_num_triangles(0)} triangles, bounds {bounds.min} .. {bounds.max}"
unreal.log(RESULT)
RESULT
