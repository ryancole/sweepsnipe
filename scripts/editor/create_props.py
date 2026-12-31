"""Import the props that maps share (etc/art/props) into /Game/SweepSnipe/Props.

Run inside the editor (Python), after a script in scripts/blender/props has written a prop, and with Drydock's and Spillway's textures in
place. Maps that have the prop show the new one without being built again. If its collision has changed, run place_pickups.py and
place_respawn_points.py for those maps. To import some only, set ONLY to their names.

- SM_Prop_*: the props (Nanite). Each collides with its plain *_Collision version, for players and shots alike.
- M_Prop, with an instance per surface (MI_Prop_*): as Drydock's (see create_drydock_map.py), but grime gathers near the prop's own foot.
  A map can give a prop its height above the floor in metres, as custom primitive data 0: none gathers on what's out of reach.
- M_PropRock, with an instance per kind of rock, and M_PropLamp: lamp faces. Maps use the textures of basalt and sandstone (T_Prop_*) too.
"""

import glob
import json
import os

import unreal

FOLDER = "/Game/SweepSnipe/Props"
TEXTURES = {"Concrete": "Drydock", "Steel": "Drydock", "Wood": "Drydock", "Board": "Spillway", "Rock": "Spillway"}  # Whose they are.
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "props"))

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

PROPS = {}
for path in sorted(glob.glob(os.path.join(SOURCE, "*.json"))):
    with open(path) as prop_file:
        PROPS[os.path.splitext(os.path.basename(path))[0]] = json.load(prop_file)

# Surface: how much of it is worn, wetness, streaks running down it, how much its pieces differ, contrast of its texture.
FINISH = {"Concrete": (0.5, 0.75, 0.35, 0.10, 0.45), "MossyConcrete": (0.45, 0.7, 0.5, 0.08, 0.45), "MossyConcreteDark": (0.45, 0.9, 0.5, 0.08, 0.45),
          "Board": (0.35, 0.0, 0.85, 0.09, 0.45), "Marking": (0.95, 0.3, 0.0, 0.0, 0.3), "HazardPaint": (0.95, 0.2, 0.0, 0.05, 0.3),
          "Rubber": (0.2, 0.0, 0.0, 0.1, 0.5), "Black": (0.0, 0.0, 0.0, 0.0, 0.2), "Wood": (0.55, 0.0, 0.1, 0.32, 0.75), "WoodDark": (0.3, 0.0, 0.0, 0.2, 0.7),
          "Timber": (0.5, 0.0, 0.0, 0.3, 0.75), "SteelBare": (0.35, 0.0, 0.0, 0.15, 0.4), "SteelDark": (0.75, 0.0, 0.0, 0.12, 0.4),
          "Bronze": (0.0, 0.0, 0.0, 0.05, 0.6), "Brass": (0.0, 0.0, 0.3, 0.05, 0.6), "HullRed": (0.97, 0.0, 0.5, 0.06, 0.3),
          "HullWhite": (0.92, 0.0, 0.5, 0.04, 0.2), "PaintWhite": (0.94, 0.0, 0.5, 0.04, 0.2), "PanelWhite": (0.94, 0.0, 0.6, 0.05, 0.22)}
PAINTED = (0.97, 0.0, 0.3, 0.06, 0.3)
MOSSY = ("MossyConcrete", "MossyConcreteDark", "Board")  # Moss grows on these, rather than their wearing through.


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


def surface_material(mask, normal):
    material = fresh_material("M_Prop")
    masks = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    world = expression(material, unreal.MaterialExpressionWorldPosition, -1700, 500)
    up = expression(material, unreal.MaterialExpressionVertexNormalWS, -1700, 700)
    local = expression(material, unreal.MaterialExpressionLocalPosition, -1700, 900)
    paint = expression(material, unreal.MaterialExpressionVertexColor, -700, 1100)

    def scalar(name, default, x, y):
        return expression(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)

    def sample(name, texture, sampler, uv, y):
        node = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler)
        connect(uv, "", node, "UVs")
        return node

    # The piece's own UVs, in metres. Far and Streak come from where it is on the map instead, so that no two look quite alike.
    uv = expression(material, unreal.MaterialExpressionMultiply, -1300, 0)
    connect(expression(material, unreal.MaterialExpressionTextureCoordinate, -1500, 0), "", uv, "A")
    connect(scalar("Tile", 0.25, -1500, 150), "", uv, "B")
    place = {"World": (world, ""), "Up": (up, "")}
    float2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
    side = "float3 P = World * 0.01; float Across = abs(Up.x) > abs(Up.y) ? P.y : P.x + 7.3; "
    far_uv = custom(material, 400, side + "return (abs(Up.z) > 0.7 ? P.xy : float2(Across, P.z)) * 0.031;", place, float2)
    streak_uv = custom(material, 600, side + "return float2(Across * 0.21, P.z * 0.011);", place, float2)
    near = sample("Mask", mask, masks, uv, 0)
    far = sample("Mask", mask, masks, far_uv, 300)
    streak = sample("Streaks", mask, masks, streak_uv, 450)
    bumps = sample("Normal", normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv, 600)
    inputs = {"Near": (near, "RGB"), "Far": (far, "RGB"), "Drip": (streak, "RGB"), "Paint": (paint, ""), "Local": (local, ""), "Up": (up, ""),
              "Lift": (expression(material, unreal.MaterialExpressionScalarParameter, -700, 1250, parameter_name="Lift", use_custom_primitive_data=True, primitive_data_index=0), "")}
    for i, (name, default) in enumerate((("Color", (0.3, 0.3, 0.3)), ("WornColor", (0.10, 0.045, 0.02)), ("EdgeColor", (0.3, 0.29, 0.28)))):
        inputs[name] = (expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 * i, parameter_name=name,
                                   default_value=unreal.LinearColor(*default, 1.0)), "")
    for i, (name, default) in enumerate((("Metallic", 0.0), ("Roughness", 0.5), ("Wear", 1.0), ("Wet", 0.0), ("Streaking", 0.0), ("Vary", 0.1), ("Contrast", 0.6))):
        inputs[name] = (scalar(name, default, -700, 650 + 60 * i), "")
    # Worn: chipped through, sooner on edges and in some areas than others. Halo: the stain round a chip.
    # Pool: wet patches. Grime: what the floor kicks up onto it. A prop's origin is on the floor.
    facts = """
float Edge = Paint.r;
float Ready = Near.g + (Far.r - 0.5) * 0.35 + Edge * 0.3;
float Limit = lerp(1.25, 0.76, saturate(Wear));
float Worn = smoothstep(Limit, Limit + 0.03, Ready);
float Halo = smoothstep(Limit - 0.10, Limit + 0.02, Ready) * (1.0 - Edge * 0.6);
float Pool = Wet * step(0.9, Up.z) * smoothstep(0.56, 0.72, Far.r * 0.75 + (1.0 - Near.r) * 0.25);
float Height = Local.z * 0.01 + Lift;
float Side = 1.0 - smoothstep(0.3, 0.7, abs(Up.z));
float Grime = Side * saturate(1.0 - Height / 0.9) * (0.35 + 0.65 * Near.r) * step(0.0, Height);
float Run = Side * Streaking * smoothstep(0.52, 0.80, Drip.r) * (0.4 + 0.6 * Far.r);
"""
    outputs = (
        ("MP_BASE_COLOR", facts + """
float3 Base = Color.rgb * lerp(1.0 - Contrast, 1.0 + Contrast, Near.r) * lerp(0.8, 1.2, Far.r) * lerp(1.0 - Vary, 1.0 + Vary, Paint.g);
Base = lerp(Base, Base * 0.55 + WornColor.rgb * 0.35, Halo * 0.75);
Base = lerp(Base, Base * 0.5 + WornColor.rgb * 0.25, Run);
Base = lerp(Base, lerp(WornColor.rgb, EdgeColor.rgb, Edge) * lerp(0.7, 1.3, Near.r), Worn);
return Base * lerp(1.0, 0.5, Grime * 0.8) * lerp(1.0, 0.55, Pool);""", FLOAT3),
        ("MP_METALLIC", facts + "return lerp(Metallic, Edge * step(0.05, Metallic) * 0.8, Worn) * (1.0 - Grime * 0.5);", FLOAT1),
        ("MP_ROUGHNESS", facts + "return lerp(lerp(saturate(Roughness + (Near.b - 0.5) * 0.35 + (Run + Grime) * 0.2), lerp(0.85, 0.5, Edge), Worn), 0.08, Pool);", FLOAT1),
    )
    for i, (name, code, kind) in enumerate(outputs):
        node = custom(material, 250 * i, code, inputs, kind)
        lib.connect_material_property(node, "", getattr(unreal.MaterialProperty, name))
    flatten = custom(material, 800, facts + "return normalize(lerp(Bump, float3(0.0, 0.0, 1.0), Pool * 0.9));", {**inputs, "Bump": (bumps, "RGB")}, FLOAT3)
    lib.connect_material_property(flatten, "", unreal.MaterialProperty.MP_NORMAL)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.recompile_material(material)
    eal.save_loaded_asset(material)
    return material


def texture_object(material, name, texture, sampler, y):
    return expression(material, unreal.MaterialExpressionTextureObjectParameter, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler), ""


def finish(material, outputs, inputs):
    for i, (name, code, kind) in enumerate(outputs):
        node = custom(material, 250 * i, code, inputs, kind)
        lib.connect_material_property(node, "", getattr(unreal.MaterialProperty, name))
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)  # Or instances turn grey, in the game only.
    lib.recompile_material(material)
    eal.save_loaded_asset(material)
    return material


def rock_material(rock):
    """As Spillway's cliffs (see create_spillway_map.py), but damp near its own foot, and with lichen where the mask's green is."""
    material = fresh_material("M_PropRock")
    material.set_editor_property("tangent_space_normal", False)
    inputs = {"World": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
              "Local": (expression(material, unreal.MaterialExpressionLocalPosition, -1700, 1700), ""),
              "N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
              "Paint": (expression(material, unreal.MaterialExpressionVertexColor, -700, 1300), "")}
    for i, (name, texture, sampler) in enumerate((("Mask", rock["Mask"], MASKS), ("Normal", rock["Normal"], NORMAL))):
        inputs[name] = texture_object(material, name, texture, sampler, 300 * i)
    for i, name in enumerate(("Dark", "Light", "Moss", "LichenColor")):
        inputs[name] = (expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 * i, parameter_name=name), "")
    for i, name in enumerate(("Rust", "Mossy", "Lichen", "Dampness")):
        inputs[name] = (expression(material, unreal.MaterialExpressionScalarParameter, -700, 800 + 60 * i, parameter_name=name, default_value=0.0), "")
    facts = """
float3 P = World * 0.01;
float3 W = pow(abs(N), 5.0);
W /= W.x + W.y + W.z;
float2 Ux = float2(P.y, -P.z), Uy = float2(P.x, -P.z), Uz = P.xy;
float3 Near = Texture2DSample(Mask, MaskSampler, Ux * 0.34).rgb * W.x + Texture2DSample(Mask, MaskSampler, Uy * 0.34).rgb * W.y + Texture2DSample(Mask, MaskSampler, Uz * 0.34).rgb * W.z;
float3 Far = Texture2DSample(Mask, MaskSampler, float2(P.y + P.x * 0.7, P.z * 1.3) * 0.021).rgb;
float2 Bx = UnpackNormalMap(Texture2DSample(Normal, NormalSampler, Ux * 0.34)).xy + 0.6 * UnpackNormalMap(Texture2DSample(Normal, NormalSampler, Ux * 0.083 + 0.4)).xy;
float2 By = UnpackNormalMap(Texture2DSample(Normal, NormalSampler, Uy * 0.34)).xy;
float2 Bz = UnpackNormalMap(Texture2DSample(Normal, NormalSampler, Uz * 0.34)).xy;
float3 Way = normalize(N + 1.5 * (float3(0.0, Bx.x, -Bx.y) * W.x + float3(By.x, 0.0, -By.y) * W.y + float3(Bz.x, Bz.y, 0.0) * W.z));
float Grown = Mossy * smoothstep(0.62, 0.92, N.z * 0.5 + Way.z * 0.5 + (Far.r - 0.5) * 0.7 + (Near.r - 0.5) * 0.35 + Paint.b * 0.12);
float Damp = Dampness * saturate(1.0 - Local.z * 0.01 / (0.5 + Far.r * 1.6));
float Spots = Lichen * Near.g * smoothstep(0.35, 0.6, Far.r + (Paint.g - 0.5) * 0.4) * (0.5 + 0.5 * saturate(Way.z + 0.4));
"""
    return finish(material, (
        ("MP_BASE_COLOR", facts + """
float Tone = saturate(Near.r * 0.62 + Far.r * 0.22 + (Paint.g - 0.5) * 0.30 + 0.06);
float3 Rock = lerp(Dark.rgb, Light.rgb, Tone);
Rock = lerp(Rock, Rock * float3(1.15, 0.99, 0.80), Rust * smoothstep(0.54, 0.78, Far.r + (Paint.g - 0.5) * 0.25));
Rock *= lerp(1.0, 1.35, Paint.r) * lerp(1.0, 0.45, Paint.b) * lerp(1.0, 0.55, Damp);
Rock = lerp(Rock, LichenColor.rgb * lerp(0.6, 1.3, Near.r), Spots);
return lerp(Rock, Moss.rgb * lerp(0.5, 1.6, Near.r), Grown * 0.85);""", FLOAT3),
        ("MP_ROUGHNESS", facts + "return lerp(lerp(0.62 + Near.b * 0.3, 0.95, Grown), 0.38, Damp * 0.7);", FLOAT1),
        ("MP_NORMAL", facts + "return Way;", FLOAT3)), inputs)


ROCKS = {"Rock": ({"Dark": (0.055, 0.062, 0.064), "Light": (0.235, 0.245, 0.235), "Moss": (0.06, 0.082, 0.026)}, {"Rust": 0.7, "Mossy": 1.0, "Lichen": 0.0, "Dampness": 1.0}),
         "Basalt": ({"Dark": (0.030, 0.031, 0.036), "Light": (0.165, 0.160, 0.160), "Moss": (0.085, 0.078, 0.024), "LichenColor": (0.27, 0.25, 0.14)},
                    {"Rust": 0.8, "Mossy": 0.55, "Lichen": 0.85, "Dampness": 0.8}),
         "Sandstone": ({"Dark": (0.075, 0.028, 0.014), "Light": (0.62, 0.36, 0.215), "Moss": (0.33, 0.21, 0.125), "LichenColor": (0.075, 0.047, 0.036)},
                       {"Rust": 0.5, "Mossy": 0.35, "Lichen": 0.8, "Dampness": 0.35})}


def lamp_material():
    material = fresh_material("M_PropLamp")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    inputs = {"Color": (expression(material, unreal.MaterialExpressionVectorParameter, -600, 0, parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1)), ""),
              "Brightness": (expression(material, unreal.MaterialExpressionScalarParameter, -600, 250, parameter_name="Brightness", default_value=10.0), "")}
    return finish(material, (("MP_EMISSIVE_COLOR", "return Color.rgb * Brightness;", FLOAT3),), inputs)


def instance(slot, parent, vectors, scalars, textures):
    path = f"{FOLDER}/MI_Prop_{slot}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Prop_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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


def import_texture(name, normal):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(SOURCE, f"{name}.png")), ("destination_path", FOLDER), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    assets.import_asset_tasks([task])
    texture = unreal.load_asset(f"{FOLDER}/{name}")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("flip_green_channel", normal)  # Blender writes +Y up.
    eal.save_loaded_asset(texture)
    return texture


def build_materials():
    textures = {kind: {use: unreal.load_asset(f"/Game/SweepSnipe/Maps/{home}/T_{home}_{kind}_{use}") for use in ("Mask", "Normal")} for kind, home in TEXTURES.items()}
    for kind in ("Basalt", "Sandstone"):
        textures[kind] = {use: import_texture(f"T_Prop_{kind}_{use}", use == "Normal") for use in ("Mask", "Normal")}
    surface, lamp = surface_material(textures["Steel"]["Mask"], textures["Steel"]["Normal"]), lamp_material()
    rock = rock_material(textures["Rock"])
    result = {slot: instance(slot, rock, *look, textures[slot]) for slot, look in ROCKS.items()}
    for prop in PROPS.values():
        for slot, (tint, metallic, roughness, texture, glow) in {**prop["surfaces"], **prop["paints"]}.items():
            if slot in result:
                continue
            if glow:
                result[slot] = instance(slot, lamp, {"Color": tint}, {"Brightness": float(glow)}, {})
                continue
            wear, wet, streaks, vary, contrast = FINISH.get(slot, PAINTED)
            steel = texture == "Steel"
            worn = (0.10, 0.13, 0.05) if slot in MOSSY else (0.10, 0.045, 0.02) if steel else [c * 0.4 for c in tint]
            edge = (0.28, 0.27, 0.26) if steel else [min(1.0, c * 1.45) for c in tint]
            result[slot] = instance(slot, surface, {"Color": tint, "WornColor": worn, "EdgeColor": edge},
                                    {"Metallic": metallic, "Roughness": roughness, "Wear": wear, "Wet": wet, "Streaking": streaks, "Vary": vary,
                                     "Contrast": contrast, "Tile": 0.5 if texture == "Wood" else 0.25},
                                    {**textures[texture], "Streaks": textures["Concrete"]["Mask"]})
    return result


# ---------------------------------------------------------------- Meshes
def import_mesh(file_name, nanite):
    """Imports over the mesh of the same name if there is one, so that maps keep it."""
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
    mesh_pipeline.set_editor_property("combine_static_meshes_behavior", unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE)
    mesh_pipeline.set_editor_property("build_nanite", nanite)
    mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    mesh_pipeline.set_editor_property("collision", False)
    pipeline.get_editor_property("common_meshes_properties").set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    asset_name = f"SM_Prop_{os.path.splitext(file_name)[0]}"
    override = unreal.InterchangePipelineStackOverride()
    override.add_pipeline(pipeline)
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(SOURCE, file_name)), ("destination_path", FOLDER), ("destination_name", asset_name),
                       ("automated", True), ("replace_existing", True), ("save", False), ("options", override)):
        task.set_editor_property(key, value)
    assets.import_asset_tasks([task])
    mesh = unreal.load_asset(f"{FOLDER}/{asset_name}")
    if not mesh:
        raise RuntimeError(f"No mesh came from {file_name}")
    return mesh


def build_prop(name, prop, materials):
    mesh = import_mesh(f"{name}.glb", True)
    slots = list(mesh.get_editor_property("static_materials"))  # A surface the prop no longer has keeps its slot, unused.
    for slot in slots:
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        if slot_name in prop["surfaces"]:
            slot.set_editor_property("material_interface", materials[slot_name])
            slot.set_editor_property("material_slot_name", slot_name)
    found = {str(slot.get_editor_property("imported_material_slot_name")) for slot in slots}
    if not found.issuperset(prop["surfaces"]):
        raise RuntimeError(f"{name} has slots {sorted(found)}, not {list(prop['surfaces'])}")
    mesh.set_editor_property("static_materials", slots)
    if prop["collides"]:
        solid = import_mesh(f"{name}_Collision.glb", False)
        eal.save_loaded_asset(solid)
        mesh.set_editor_property("complex_collision_mesh", solid)
        mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    eal.save_loaded_asset(mesh)


MATERIALS = build_materials()
for prop_name, prop_facts in PROPS.items():
    if prop_name not in globals().get("ONLY", PROPS):
        continue
    build_prop(prop_name, prop_facts, MATERIALS)
RESULT = f"Props imported: {', '.join(PROPS)}"
unreal.log(RESULT)
RESULT
