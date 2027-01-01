"""Import the Spillway art and build its map (/Game/Maps/Spillway) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_spillway.py has written etc/art/spillway, and with Drydock's and
Farfield's assets in place: concrete and steel look the same everywhere, and the water moves Farfield's
stone. Its props come from create_props.py, which has to run first. Re-running rebuilds everything; run place_pickups.py,
place_local_fog.py and place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights, two player starts tagged Slot0
and Slot1, and the vents (ASurgeVent) with their targets. Its World Settings select ASweepSnipeDuelGameMode, and a Kill Z
just over the water.

- /Game/SweepSnipe/Maps/Spillway/SM_Spillway_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. The water stops neither, but the bodies of the fallen float in it.
- M_Spillway, with an instance per surface (MI_Spillway_*): as Drydock's (see create_drydock_map.py), with moss for wear on stone,
  and algae up to where the water reaches.
- M_SpillwayRock: the cliffs and rubble, textured from three sides, so that nothing stretches. Moss grows where they're level, and
  the meshes' vertex colours say what juts out (red), what lies deep (blue) and each block's own tone (green).
- M_SpillwayWater foams where T_Spillway_Foam says something stands in it. M_SpillwayFalls and M_SpillwayJet move, and
  M_SpillwayPool, where the falls land, moves its mesh up and down as well. NS_DrainFroth is over that (create_effects.py).
- M_SpillwayLamp: the unlit lamp faces.

The layout comes from Spillway.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Spillway"
FOLDER = "/Game/SweepSnipe/Maps/Spillway"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "spillway"))
FARFIELD, DRYDOCK = "/Game/SweepSnipe/Maps/Farfield", "/Game/SweepSnipe/Maps/Drydock"
PROPS = "/Game/SweepSnipe/Props"
M = 100.0  # cm per metre
KILL_Z = -7.0  # Below everything one can stand on, as the feet reach the water.

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

with open(os.path.join(SOURCE, "Spillway.json")) as layout_file:
    LAYOUT = json.load(layout_file)

# Surface: how much of it is worn, wetness, streaks running down it, how much its pieces differ, contrast of its texture, relief.
FINISH = {"Concrete": (0.45, 0.7, 0.5, 0.08, 0.45, 1.0), "ConcreteDark": (0.45, 0.9, 0.5, 0.08, 0.45, 1.0), "Board": (0.35, 0.0, 0.85, 0.09, 0.45, 1.0),
          "BoardDark": (0.35, 0.0, 0.8, 0.08, 0.45, 1.0), "Asphalt": (0.2, 0.8, 0.0, 0.05, 0.5, 1.4), "Marking": (0.97, 0.3, 0.0, 0.0, 0.3, 1.0),
          "Brick": (1.0, 0.0, 0.45, 0.0, 0.6, 1.0), "Slate": (0.3, 0.6, 0.0, 0.1, 0.35, 0.5), "SteelBare": (0.35, 0.0, 0.0, 0.15, 0.4, 1.0),
          "SteelDark": (0.8, 0.3, 0.0, 0.12, 0.4, 1.0), "Brass": (0.0, 0.0, 0.3, 0.05, 0.6, 1.0), "PaintWhite": (0.94, 0.0, 0.5, 0.04, 0.2, 1.0),
          "Black": (0.0, 0.0, 0.0, 0.0, 0.2, 0.5)}
PAINTED = (0.97, 0.0, 0.3, 0.06, 0.3, 1.0)
TILES = {"Brick": 1 / 1.8}  # Repeats of a texture per metre, where it isn't 0.25.
MOSS = (0.10, 0.13, 0.05)
RUST = (0.10, 0.045, 0.02)
MORTAR = (0.27, 0.255, 0.23)


# ---------------------------------------------------------------- Import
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


def import_texture(name, compression, normal=False):
    import_file(f"{name}.png", name)
    texture = unreal.load_asset(f"{FOLDER}/{name}")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("flip_green_channel", normal)  # Blender writes +Y up.
    eal.save_loaded_asset(texture)
    return texture


def import_meshes(file_name, nanite):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
    mesh_pipeline.set_editor_property("combine_static_meshes_behavior", unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE)
    mesh_pipeline.set_editor_property("build_nanite", nanite)
    mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    mesh_pipeline.set_editor_property("collision", False)
    pipeline.get_editor_property("common_meshes_properties").set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    import_file(file_name, "", pipeline)


def find_meshes():
    found = {}
    for path in eal.list_assets(FOLDER, recursive=True):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.StaticMesh):
            found[asset.get_name()] = asset
    return found


# ---------------------------------------------------------------- Materials
def fresh_material(name):
    """An empty material: the existing asset cleared (so whatever uses it keeps its reference), or a new one."""
    path = f"{FOLDER}/{name}"
    if eal.does_asset_exist(path):
        material = unreal.load_asset(path)
        lib.delete_all_material_expressions(material)
        return material
    return assets.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def expression(material, cls, x, y, **properties):
    node = lib.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def connect(source, output, target, name):
    if not lib.connect_material_expressions(source, output, target, name):
        raise RuntimeError(f"Couldn't connect {name}")


def custom(material, y, code, inputs, output_type):
    names = []
    for name in inputs:
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        names.append(item)
    node = expression(material, unreal.MaterialExpressionCustom, -300, y, code=code, output_type=output_type, inputs=names)
    for name, (source, output) in inputs.items():
        connect(source, output, node, name)
    return node


def finish(material, outputs, inputs, done=True):
    for i, (name, code, kind) in enumerate(outputs):
        node = custom(material, 250 * i, code, inputs, kind)
        lib.connect_material_property(node, "", getattr(unreal.MaterialProperty, name))
    if not done:
        return material
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.recompile_material(material)
    eal.save_loaded_asset(material)
    return material


def scalar(material, name, default, x, y):
    return expression(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)


def surface_material(textures):
    material = fresh_material("M_Spillway")
    world = expression(material, unreal.MaterialExpressionWorldPosition, -1700, 500)
    up = expression(material, unreal.MaterialExpressionVertexNormalWS, -1700, 700)
    paint = expression(material, unreal.MaterialExpressionVertexColor, -700, 1300)

    def sample(name, texture, sampler, uv, y):
        node = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler)
        connect(uv, "", node, "UVs")
        return node

    # The piece's own UVs, in metres. Far and Streaks come from where it is on the map instead, so they run on across pieces.
    uv = expression(material, unreal.MaterialExpressionMultiply, -1300, 0)
    connect(expression(material, unreal.MaterialExpressionTextureCoordinate, -1500, 0), "", uv, "A")
    connect(scalar(material, "Tile", 0.25, -1500, 150), "", uv, "B")
    place = {"World": (world, ""), "Up": (up, "")}
    float2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
    side = "float3 P = World * 0.01; float Across = abs(Up.x) > abs(Up.y) ? P.y : P.x + 7.3; "
    far_uv = custom(material, 400, side + "return (abs(Up.z) > 0.7 ? P.xy : float2(Across, P.z)) * 0.031;", place, float2)
    streak_uv = custom(material, 600, side + "return float2(Across * 0.21, P.z * 0.011);", place, float2)
    inputs = {"Near": (sample("Mask", textures["Steel"]["Mask"], MASKS, uv, 0), "RGB"),
              "Far": (sample("Broad", textures["Concrete"]["Mask"], MASKS, far_uv, 300), "RGB"),
              "Drip": (sample("Broad", textures["Concrete"]["Mask"], MASKS, streak_uv, 450), "RGB"),
              "Paint": (paint, ""), **place}
    for i, (name, default) in enumerate((("Color", (0.3, 0.3, 0.3)), ("WornColor", RUST), ("EdgeColor", (0.28, 0.27, 0.26)))):
        inputs[name] = (expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 * i, parameter_name=name,
                                   default_value=unreal.LinearColor(*default, 1.0)), "")
    for i, (name, default) in enumerate((("Metallic", 0.0), ("Roughness", 0.5), ("Wear", 1.0), ("Wet", 0.0), ("Streaking", 0.0), ("Vary", 0.1), ("Contrast", 0.6), ("Relief", 1.0))):
        inputs[name] = (scalar(material, name, default, -700, 650 + 60 * i), "")
    # Worn: chipped through, sooner on edges and in some areas than others. Halo: the stain round a chip. Pool: wet patches.
    # Grime: what the floor kicks up onto whatever stands on it. Slime: algae, up to where the water reaches.
    x, y = LAYOUT["drain"]
    facts = f"""
float Edge = Paint.r;
float Ready = Near.g + (Far.r - 0.5) * 0.35 + Edge * 0.3;
float Limit = lerp(1.25, 0.76, saturate(Wear));
float Worn = smoothstep(Limit, Limit + 0.03, Ready);
float Halo = smoothstep(Limit - 0.10, Limit + 0.02, Ready) * (1.0 - Edge * 0.6);
float Pool = Wet * step(0.9, Up.z) * smoothstep(0.56, 0.72, Far.r * 0.75 + (1.0 - Near.r) * 0.25);
float3 At = World * 0.01;
float2 Drain = At.x < 0.0 ? float2({x}, {-y}) : float2({-x}, {y});
bool Low = At.z < -0.05 && (length(At.xy) < 11.5 || length(At.xy - Drain) < 12.6);
bool Raised = At.z > 2.95 && abs(At.x) < 20.5 && abs(At.y) > 17.5;
float Height = At.z - (Low ? {-4.0} : Raised ? 3.0 : 0.0);
float Side = 1.0 - smoothstep(0.3, 0.7, abs(Up.z));
float Grime = Side * saturate(1.0 - Height / 0.9) * (0.35 + 0.65 * Near.r) * step(0.0, Height);
float Run = Side * Streaking * smoothstep(0.52, 0.80, Drip.r) * (0.4 + 0.6 * Far.r);
float Reach = At.z + 8.2 - Far.r * 1.1 - Drip.r * 0.9;
float Slime = 1.0 - smoothstep(0.0, 1.0, Reach);
"""
    finish(material, (
        ("MP_BASE_COLOR", facts + """
float3 Base = Color.rgb * lerp(1.0 - Contrast, 1.0 + Contrast, Near.r) * lerp(0.8, 1.2, Far.r) * lerp(1.0 - Vary, 1.0 + Vary, Paint.g);
Base = lerp(Base, Base * 0.55 + WornColor.rgb * 0.35, Halo * 0.75);
Base = lerp(Base, Base * 0.5 + WornColor.rgb * 0.22, Run);
Base = lerp(Base, lerp(WornColor.rgb, EdgeColor.rgb, Edge) * lerp(0.7, 1.3, Near.r), Worn);
Base = lerp(Base, float3(0.035, 0.05, 0.022) * lerp(0.6, 1.5, Near.r), Slime * 0.85);
return Base * lerp(1.0, 0.5, Grime * 0.8) * lerp(1.0, 0.55, Pool);""", FLOAT3),
        ("MP_METALLIC", facts + "return lerp(Metallic, Edge * step(0.05, Metallic) * 0.8, Worn) * (1.0 - Grime * 0.5) * (1.0 - Slime);", FLOAT1),
        ("MP_ROUGHNESS", facts + "return lerp(lerp(lerp(saturate(Roughness + (Near.b - 0.5) * 0.35 + (Run + Grime) * 0.2), lerp(0.85, 0.5, Edge), Worn), 0.4, Slime), 0.1, Pool);", FLOAT1),
    ), inputs, False)
    bumps = sample("Normal", textures["Steel"]["Normal"], NORMAL, uv, 900)
    node = custom(material, 800, facts + "return normalize(float3(Bump.xy * Relief * (1.0 - Pool * 0.9), max(Bump.z, 0.05)));", {**inputs, "Bump": (bumps, "RGB")}, FLOAT3)
    lib.connect_material_property(node, "", unreal.MaterialProperty.MP_NORMAL)
    return finish(material, (), {})


def lamp_material():
    material = fresh_material("M_SpillwayLamp")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    inputs = {"Color": (expression(material, unreal.MaterialExpressionVectorParameter, -600, 0, parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1)), ""),
              "Brightness": (scalar(material, "Brightness", 10.0, -600, 250), "")}
    return finish(material, (("MP_EMISSIVE_COLOR", "return Color.rgb * Brightness;", FLOAT3),), inputs)


def moving(material):
    return {"P": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
            "T": (expression(material, unreal.MaterialExpressionTime, -700, 1700), "")}


def texture_object(material, name, texture, sampler, y):
    return expression(material, unreal.MaterialExpressionTextureObjectParameter, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler), ""


def rock_material(rock):
    """Wet grey-green rock in blocks, with moss where it's nearly level."""
    material = fresh_material("M_SpillwayRock")
    material.set_editor_property("tangent_space_normal", False)
    inputs = {"World": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
              "N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
              "Paint": (expression(material, unreal.MaterialExpressionVertexColor, -700, 1300), ""),
              "Mask": texture_object(material, "Mask", rock["Mask"], MASKS, 0), "Bump": texture_object(material, "Bump", rock["Normal"], NORMAL, 300)}
    facts = """
float3 P = World * 0.01;
float3 W = pow(abs(N), 5.0);
W /= W.x + W.y + W.z;
float2 Ux = float2(P.y, -P.z), Uy = float2(P.x, -P.z), Uz = P.xy;
float3 Near = Texture2DSample(Mask, MaskSampler, Ux * 0.34).rgb * W.x + Texture2DSample(Mask, MaskSampler, Uy * 0.34).rgb * W.y + Texture2DSample(Mask, MaskSampler, Uz * 0.34).rgb * W.z;
float3 Far = Texture2DSample(Mask, MaskSampler, float2(P.y + P.x * 0.7, P.z * 1.3) * 0.021).rgb;
float2 Bx = UnpackNormalMap(Texture2DSample(Bump, BumpSampler, Ux * 0.34)).xy + 0.6 * UnpackNormalMap(Texture2DSample(Bump, BumpSampler, Ux * 0.083 + 0.4)).xy;
float2 By = UnpackNormalMap(Texture2DSample(Bump, BumpSampler, Uy * 0.34)).xy;
float2 Bz = UnpackNormalMap(Texture2DSample(Bump, BumpSampler, Uz * 0.34)).xy;
float3 Way = normalize(N + 1.5 * (float3(0.0, Bx.x, -Bx.y) * W.x + float3(By.x, 0.0, -By.y) * W.y + float3(Bz.x, Bz.y, 0.0) * W.z));
float Moss = smoothstep(0.62, 0.92, N.z * 0.5 + Way.z * 0.5 + (Far.r - 0.5) * 0.7 + (Near.r - 0.5) * 0.35 + Paint.b * 0.12);
float Slime = 1.0 - smoothstep(0.0, 1.2, P.z + 8.2 - Far.r * 1.6 - Near.r * 0.5);
float Damp = abs(P.y) < 27.0 ? saturate(1.0 - P.z / (0.5 + Far.r * 1.6)) : 0.0;
"""
    return finish(material, (
        ("MP_BASE_COLOR", facts + """
float Tone = saturate(Near.r * 0.62 + Far.r * 0.22 + (Paint.g - 0.5) * 0.30 + 0.06);
float3 Rock = lerp(float3(0.055, 0.062, 0.064), float3(0.235, 0.245, 0.235), Tone);
Rock = lerp(Rock, Rock * float3(1.15, 0.99, 0.80), smoothstep(0.54, 0.78, Far.r + (Paint.g - 0.5) * 0.25) * 0.7);
Rock *= lerp(1.0, 1.35, Paint.r) * lerp(1.0, 0.45, Paint.b) * lerp(1.0, 0.55, Damp);
Rock = lerp(Rock, float3(0.06, 0.082, 0.026) * lerp(0.5, 1.6, Near.r), Moss * 0.85);
return lerp(Rock, float3(0.03, 0.042, 0.02) * lerp(0.6, 1.5, Near.r), Slime * 0.9);""", FLOAT3),
        ("MP_ROUGHNESS", facts + "return lerp(lerp(0.62 + Near.b * 0.3, 0.95, Moss), 0.38, max(Slime, Damp * 0.7));", FLOAT1),
        ("MP_NORMAL", facts + "return Way;", FLOAT3)), inputs)


def water_material(stone, foam):
    """Dark and nearly still: two sets of ripples crossing. Foam laps at whatever stands in it."""
    material = fresh_material("M_SpillwayWater")
    inputs = {**moving(material), "Ripples": texture_object(material, "Ripples", stone["Normal"], NORMAL, 0),
              "Froth": texture_object(material, "Froth", stone["Mask"], MASKS, 300), "Close": texture_object(material, "Close", foam, MASKS, 600)}
    white = """
float2 Here = P.xy * 0.01;
float Edge = Texture2DSampleLevel(Close, CloseSampler, saturate(float2(Here.x + 64.0, Here.y + 32.0) / float2(128.0, 64.0)), 0).r;
float Lap = Texture2DSample(Froth, FrothSampler, Here * 0.31 + T * float2(0.010, 0.016)).r * 0.6 + Texture2DSample(Froth, FrothSampler, Here * 0.13 - T * float2(0.012, 0.005)).r * 0.6;
float White = smoothstep(1.0, 1.42, Edge + Lap * 0.75) * 0.75;
"""
    return finish(material, (
        ("MP_BASE_COLOR", white + "return lerp(float3(0.012, 0.035, 0.034), float3(0.42, 0.50, 0.50), White);", FLOAT3),
        ("MP_ROUGHNESS", white + "return lerp(0.12, 0.7, White);", FLOAT1),
        ("MP_SPECULAR", "return 0.4;", FLOAT1),
        ("MP_NORMAL", """
float2 At = P.xy * 0.01;
float3 A = UnpackNormalMap(Texture2DSample(Ripples, RipplesSampler, At * 0.11 + T * float2(0.012, 0.007)));
float3 B = UnpackNormalMap(Texture2DSample(Ripples, RipplesSampler, At * 0.037 - T * float2(0.004, 0.006)));
return normalize(float3((A.xy + B.xy) * 0.16, 1.0));""", FLOAT3)), inputs)


def falls_material(stone):
    """Streaks of white water sliding over the rim and down the shaft, darker with depth."""
    material = fresh_material("M_SpillwayFalls")
    material.set_editor_property("two_sided", True)  # Or the sun shines in through the back of the shaft, onto the pool.
    x, y = LAYOUT["drain"]
    inputs = {**moving(material), "Streaks": texture_object(material, "Streaks", stone["Mask"], MASKS, 0)}
    white = f"""
float2 Off = P.xy - (P.x < 0.0 ? float2({x * M:.1f}, {-y * M:.1f}) : float2({-x * M:.1f}, {y * M:.1f}));
float R = length(Off) * 0.01;
float Turn = atan2(Off.y, Off.x) / 6.2831853;
float Down = max(0.0, -8.4 - P.z * 0.01);
float Along = R * 0.12 - Down * 0.05;
float Thin = Texture2DSampleLevel(Streaks, StreaksSampler, float2(Turn * 46.0, Along * 0.5 + T * 0.30), 1).r;
float Broad = Texture2DSampleLevel(Streaks, StreaksSampler, float2(Turn * 13.0, Along * 0.3 + T * 0.17), 1).r;
float White = smoothstep(0.42, 0.95, Thin * 0.7 + Broad * 0.6 + smoothstep(7.0, 0.0, P.z * 0.01 - ({LAYOUT["pool"]:.1f})) * 0.3) * smoothstep(12.4, 8.4, R);
// As white as the pool where it goes into it, with a ragged edge.
float Foot = smoothstep(3.2, 0.6, P.z * 0.01 - ({LAYOUT["pool"]:.1f}) + (Thin - 0.5) * 3.0 + (Broad - 0.5) * 2.0);
"""
    return finish(material, (
        ("MP_BASE_COLOR", white + "return lerp(lerp(float3(0.012, 0.04, 0.038), float3(0.40, 0.53, 0.56), White) * exp(-Down * 0.04), float3(0.46, 0.58, 0.60), Foot * 0.85);", FLOAT3),
        ("MP_ROUGHNESS", white + "return lerp(0.15, 0.7, White);", FLOAT1)), inputs)


def pool_material(stone):
    """Water churning white where the falls land: it heaves as much as a metre, most at the edge, with dark water between the froth."""
    material = fresh_material("M_SpillwayPool")
    material.set_editor_property("tangent_space_normal", False)
    x, y = LAYOUT["drain"]
    inputs = {**moving(material), "Froth": texture_object(material, "Froth", stone["Mask"], MASKS, 0)}
    shape = f"""
struct FPool
{{

	float Time;
	float Noise(Texture2D Tex, SamplerState Sampler, float2 Q) {{ return Tex.SampleLevel(Sampler, Q, 1).r; }}
	// How high the water stands (m), Q being metres from the middle.
	float Height(Texture2D Tex, SamplerState Sampler, float2 Q)
	{{
		float Slow = Noise(Tex, Sampler, Q * 0.075 + Time * float2(0.055, 0.035));
		float Quick = Noise(Tex, Sampler, Q * 0.16 - Time * float2(0.085, -0.06));
		float Chop = Noise(Tex, Sampler, Q * 0.37 + Time * float2(-0.13, 0.15));
		return (Slow * 0.5 + Quick * 0.33 + Chop * 0.17 - 0.45) * lerp(1.1, 2.4, smoothstep(2.0, 5.6, length(Q)));
	}}
}} Pool;
Pool.Time = T;
float2 Q = (P.xy - (P.x < 0.0 ? float2({x * M:.1f}, {-y * M:.1f}) : float2({-x * M:.1f}, {y * M:.1f}))) * 0.01;
float R = length(Q);
"""
    white = shape + """
// Foam comes from the edge and is drawn to the middle, swirling: two copies take turns, each starting over while it can't be seen.
float2 Bend = float2(Pool.Noise(Froth, FrothSampler, Q * 0.11 + T * 0.03), Pool.Noise(Froth, FrothSampler, Q * 0.11 + 0.5 - T * 0.025)) - 0.5;
float Foam = 0.0;
for (int i = 0; i < 2; i++)
{
	float Turn = T * 0.45 + i * 0.5, Age = frac(Turn);
	float2 At = Q + Bend * 2.2 + (Q / max(R, 0.5) * 1.5 + float2(-Q.y, Q.x) * 0.16) * (Age - 0.5) * 1.6 + floor(Turn) * float2(3.7, 5.3);
	Foam += (Pool.Noise(Froth, FrothSampler, At * 0.17) * 0.62 + Pool.Noise(Froth, FrothSampler, At * 0.6) * 0.38) * (1.0 - abs(Age * 2.0 - 1.0));
}
float White = smoothstep(0.47, 0.68, Foam + Pool.Height(Froth, FrothSampler, Q) * 0.12 + smoothstep(2.5, 6.4, R) * 0.13);
"""
    return finish(material, (
        ("MP_BASE_COLOR", white + "return lerp(float3(0.008, 0.05, 0.052), float3(0.46, 0.58, 0.60), White);", FLOAT3),
        ("MP_ROUGHNESS", white + "return lerp(0.15, 0.85, White);", FLOAT1),
        ("MP_NORMAL", shape + """
float2 D = float2(0.3, 0.0);
return normalize(float3(Pool.Height(Froth, FrothSampler, Q - D.xy) - Pool.Height(Froth, FrothSampler, Q + D.xy),
	Pool.Height(Froth, FrothSampler, Q - D.yx) - Pool.Height(Froth, FrothSampler, Q + D.yx), 2.0 * D.x));""", FLOAT3),
        ("MP_WORLD_POSITION_OFFSET", shape + "return float3(0.0, 0.0, Pool.Height(Froth, FrothSampler, Q) * 100.0);", FLOAT3)), inputs)


def jet_material(stone):
    """Spray over a vent: thin enough to see someone through."""
    material = fresh_material("M_SpillwayJet")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    uv = expression(material, unreal.MaterialExpressionTextureCoordinate, -1300, 300)
    inputs = {**moving(material), "Puffs": texture_object(material, "Puffs", stone["Mask"], MASKS, 0), "UV": (uv, ""),
              "N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
              "V": (expression(material, unreal.MaterialExpressionCameraVectorWS, -700, 1900), "")}
    return finish(material, (
        ("MP_EMISSIVE_COLOR", "return float3(0.75, 0.82, 0.82);", FLOAT3),
        ("MP_OPACITY", """
float Height = saturate((P.z * 0.01 + 4.0) / 4.0);
float2 At = float2((P.x + P.y) * 0.004, P.z * 0.0022 - T * 1.1);
float Puff = Texture2DSample(Puffs, PuffsSampler, At).r * Texture2DSample(Puffs, PuffsSampler, At * 0.43 + 0.3).r * 3.0;
return saturate(Puff) * pow(1.0 - Height, 1.6) * pow(abs(dot(N, V)), 1.5) * 0.35;""", FLOAT1)), inputs)


def instance(slot, parent, vectors, scalars, textures):
    path = f"{FOLDER}/MI_Spillway_{slot}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Spillway_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(result, parent)
    for key, value in vectors.items():
        lib.set_material_instance_vector_parameter_value(result, key, unreal.LinearColor(*value, 1.0))
    for key, value in scalars.items():
        lib.set_material_instance_scalar_parameter_value(result, key, value)
    for key, value in textures.items():
        lib.set_material_instance_texture_parameter_value(result, key, value)
    lib.update_material_instance(result)
    eal.save_loaded_asset(result)
    return result


def build_materials():
    masks, normals = unreal.TextureCompressionSettings.TC_MASKS, unreal.TextureCompressionSettings.TC_NORMALMAP
    textures = {kind: {use: unreal.load_asset(f"{DRYDOCK}/T_Drydock_{kind}_{use}") for use in ("Mask", "Normal")} for kind in ("Concrete", "Steel")}
    for kind in ("Board", "Brick", "Rock"):
        textures[kind] = {"Mask": import_texture(f"T_Spillway_{kind}_Mask", masks), "Normal": import_texture(f"T_Spillway_{kind}_Normal", normals, True)}
    foam = import_texture("T_Spillway_Foam", masks)
    stone = {use: unreal.load_asset(f"{FARFIELD}/T_Farfield_Stone_{use}") for use in ("Mask", "Normal")}
    surface, lamp = surface_material(textures), lamp_material()
    result = {"Rock": rock_material(textures["Rock"]), "Water": water_material(stone, foam), "Falls": falls_material(stone), "Pool": pool_material(stone), "Jet": jet_material(stone)}
    for slot, (tint, metallic, roughness, texture, glow) in LAYOUT["surfaces"].items():
        if slot in result:
            continue
        if glow:
            result[slot] = instance(slot, lamp, {"Color": tint}, {"Brightness": float(glow)}, {})
            continue
        wear, wet, streaks, vary, contrast, relief = FINISH.get(slot, PAINTED)
        worn = {"Steel": RUST, "Brick": MORTAR}.get(texture, MOSS)
        edge = (0.28, 0.27, 0.26) if texture == "Steel" else [min(1.0, c * 1.4) for c in tint]
        result[slot] = instance(slot, surface, {"Color": tint, "WornColor": worn, "EdgeColor": edge},
                                {"Metallic": metallic, "Roughness": roughness, "Wear": wear, "Wet": wet, "Streaking": streaks, "Vary": vary, "Contrast": contrast,
                                 "Relief": relief, "Tile": TILES.get(texture, 0.25)}, textures[texture])
    return result


# ---------------------------------------------------------------- The map
def build_meshes(materials):
    import_meshes("Spillway.glb", True)
    import_meshes("Spillway_Collision.glb", False)
    found = find_meshes()
    meshes = {}
    for name in LAYOUT["modules"]:
        mesh = found.get(f"SM_Spillway_{name}")
        if not mesh:
            raise RuntimeError(f"No mesh for {name}; found {sorted(found)}")
        slots = []
        for old in mesh.get_editor_property("static_materials"):
            slot_name = str(old.get_editor_property("imported_material_slot_name"))
            slot = unreal.StaticMaterial()
            slot.set_editor_property("material_interface", materials[slot_name])
            slot.set_editor_property("material_slot_name", slot_name)
            slots.append(slot)
        mesh.set_editor_property("static_materials", slots)
        body = mesh.get_editor_property("body_setup")
        if name in LAYOUT["collision"]:
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Spillway_{name}_Collision"])
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        if name.startswith("Cliff"):  # Light is traced against a simpler copy: near enough to this one that it isn't found inside it.
            nanite = mesh.get_editor_property("nanite_settings")
            nanite.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.RELATIVE_ERROR)
            nanite.set_editor_property("fallback_relative_error", 0.1)
            proxy = mesh.get_editor_property("ray_tracing_proxy_settings")
            proxy.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.RELATIVE_ERROR)
            proxy.set_editor_property("fallback_relative_error", 0.2)
            mesh.set_editor_property("ray_tracing_proxy_settings", proxy)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, nanite, True)
        if name in ("Jet", "Pool"):  # Nanite draws nothing translucent, and the pool's points have to stay for its material to move.
            nanite = mesh.get_editor_property("nanite_settings")
            nanite.set_editor_property("enabled", False)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, nanite, True)
        meshes[name] = mesh
    for mesh in found.values():
        eal.save_loaded_asset(mesh)
    for name in LAYOUT["props"]:
        meshes[name] = unreal.load_asset(f"{PROPS}/SM_Prop_{name}")
    return meshes


def location(at):
    return unreal.Vector(at[0] * M, -at[1] * M, at[2] * M)


def spawn(cls, at, label, folder, rotation=None):
    actor = actors.spawn_actor_from_class(cls, location(at), rotation or unreal.Rotator(0, 0, 0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def light(actor, component_class, **settings):
    component = actor.get_component_by_class(component_class)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    for key, value in settings.items():
        component.set_editor_property(key, value)
    return component


def open_empty_map():
    """Opens the map with nothing in it, so the old meshes can go: reimporting over them would lose their slot names."""
    for name in LAYOUT["props"]:
        if not eal.does_asset_exist(f"{PROPS}/SM_Prop_{name}"):
            raise RuntimeError(f"No prop {name}: run create_props.py")
    if eal.does_asset_exist(MAP_PATH):
        level_editor.load_level(MAP_PATH)
        for actor in actors.get_all_level_actors():
            actors.destroy_actor(actor)
    else:
        level_editor.new_level(MAP_PATH, False)
    for mesh in find_meshes().values():
        eal.delete_loaded_asset(mesh)


def build_map(meshes):
    for i, p in enumerate(LAYOUT["places"]):
        name = p["module"]
        actor = spawn(unreal.StaticMeshActor, p["at"], f"{name}_{i}", f"Geometry/{name}", unreal.Rotator(roll=0, pitch=0, yaw=-p["yaw"]))
        component = actor.static_mesh_component
        component.set_static_mesh(meshes[name])
        if name not in LAYOUT["collision"] and name not in LAYOUT["props"]:
            component.set_collision_profile_name("NoCollision")  # Just turning collision off is lost when the map loads.
        if name in ("Water", "Pool"):
            component.set_editor_property("cast_shadow", False)
        if name == "Water":
            # Bodies float in it. Shots, cameras and bots don't know it's there.
            component.set_collision_profile_name("Custom")
            component.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
            component.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
            component.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PHYSICS_BODY, unreal.CollisionResponseType.ECR_BLOCK)
            component.set_collision_enabled(unreal.CollisionEnabled.PHYSICS_ONLY)
            component.set_editor_property("can_ever_affect_navigation", False)

    vent_class = unreal.load_class(None, "/Script/SweepSnipe.SurgeVent")
    for i, v in enumerate(LAYOUT["vents"]):
        vent = spawn(vent_class, v["at"], f"Vent_{i}", "Gameplay/Vents")
        vent.set_editor_property("target", location(v["target"]) - location(v["at"]))
        for key, at in zip(("drop_from", "drop_to"), v["drop"]):
            vent.set_editor_property(key, location(at) - location(v["at"]))
        vent.set_editor_property("rise", v["rise"] * M)
        vent.set_editor_property("jet_mesh", meshes["Jet"])

    for s in LAYOUT["starts"]:
        x, y, z = s["at"]
        start = spawn(unreal.PlayerStart, (x, y, z + 1), f"PlayerStart_Slot{s['slot']}", "Gameplay", unreal.Rotator(roll=0, pitch=0, yaw=-s["yaw"]))
        start.set_editor_property("player_start_tag", f"Slot{s['slot']}")

    for i, at in enumerate(LAYOUT["lights"]):  # Rooms and the gallery under the tower, so nobody there is lost in the dark.
        light(spawn(unreal.PointLight, at, f"RoomLight_{i}", "Lighting"), unreal.PointLightComponent, intensity_units=unreal.LightUnits.CANDELAS,
              intensity=9.0, light_color=unreal.Color(r=255, g=214, b=165), attenuation_radius=900.0, source_radius=8.0)

    # A low sun straight along the gorge, so neither side looks into it.
    sun = spawn(unreal.DirectionalLight, (0, 0, 60), "Sun", "Lighting", unreal.Vector(0.0, -0.86, -0.51).rotator())
    light(sun, unreal.DirectionalLightComponent, atmosphere_sun_light=True, intensity=6.5, light_color=unreal.Color(r=255, g=245, b=236),
          dynamic_shadow_distance_movable_light=25000.0)
    light(spawn(unreal.SkyLight, (0, 0, 60), "Sky", "Lighting"), unreal.SkyLightComponent, real_time_capture=True, intensity=2.6)
    spawn(unreal.SkyAtmosphere, (0, 0, 0), "Atmosphere", "Lighting")
    # Morning mist far up the gorge. It begins past the far shore, so a player over there stays clear.
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, -8), "Mist", "Lighting").get_component_by_class(unreal.ExponentialHeightFogComponent)
    for key, value in (("fog_density", 0.05), ("fog_height_falloff", 0.08), ("start_distance", 13000.0),
                       ("fog_inscattering_luminance", unreal.LinearColor(0.55, 0.68, 0.74, 1.0))):
        fog.set_editor_property(key, value)

    # Exposure held in a narrow range, so an opponent in shadow is as visible from the sun as from the shade.
    volume = spawn(unreal.PostProcessVolume, (0, 0, 8), "Look", "Lighting")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for key, value in (("auto_exposure_min_brightness", 1.0), ("auto_exposure_max_brightness", 2.5), ("auto_exposure_bias", 0.5),
                       ("local_exposure_shadow_contrast_scale", 0.7), ("local_exposure_highlight_contrast_scale", 0.75),
                       ("motion_blur_amount", 0.0), ("vignette_intensity", 0.2), ("bloom_intensity", 0.4)):
        settings.set_editor_property(f"override_{key}", True)
        settings.set_editor_property(key, value)
    volume.set_editor_property("settings", settings)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("kill_z", KILL_Z * M)
    world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipeMatch.SweepSnipeDuelGameMode"))
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {MAP_PATH}")


open_empty_map()
MESHES = build_meshes(build_materials())
build_map(MESHES)
RESULT = f"Spillway map built: {MAP_PATH}, {len(LAYOUT['places'])} pieces from {len(MESHES)} meshes"
unreal.log(RESULT)
RESULT
