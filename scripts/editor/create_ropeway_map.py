"""Import the Ropeway art and build its map (/Game/Maps/Ropeway) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_ropeway.py has written etc/art/ropeway, and with Drydock's and Farfield's
assets in place: it uses their textures, and Farfield's leaves. Re-running rebuilds everything; run place_pickups.py,
place_local_fog.py and place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights, two player starts tagged Slot0
and Slot1, and the cable cars (ARopeway) with their path. Its World Settings select ASweepSnipeDuelGameMode, and a Kill Z
just below the lowest ground.

Its props come from create_props.py, which has to run first, and so do the materials of what's built (M_Prop, M_PropRock).

- /Game/SweepSnipe/Maps/Ropeway/SM_Ropeway_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. The mesas and the Stack are each one hidden mesh for that (*Solid), and drawn in pieces. The cloud and
  what's out of reach stop neither, but the bodies of the fallen come to rest in the cloud.
- M_RopewayRock: sandstone in level bands of colour, the same height everywhere, that fades into the cloud at its foot.
- M_RopewayGround: grit and dry earth, trodden tracks, and bare rock at the edges.
- M_RopewayCloud, which lights itself, so no hard shadows fall on it, and M_RopewayFlag.
- Grass, sage and pebbles are clumps, placed as instances: Ropeway_Plants.json says where.

The layout comes from Ropeway.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Ropeway"
FOLDER = "/Game/SweepSnipe/Maps/Ropeway"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "ropeway"))
PROPS = "/Game/SweepSnipe/Props"
DRYDOCK, FARFIELD = "/Game/SweepSnipe/Maps/Drydock", "/Game/SweepSnipe/Maps/Farfield"
M = 100.0  # cm per metre
KILL_Z = -8.0  # Below everything one can stand on: past it there's no way back. The cloud is 17 m or more further down.

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

with open(os.path.join(SOURCE, "Ropeway.json")) as layout_file:
    LAYOUT = json.load(layout_file)
with open(os.path.join(SOURCE, "Ropeway_Plants.json")) as plants_file:
    PLANTS = json.load(plants_file)

# Surface: how much of it is worn, wetness, streaks running down it, how much its pieces differ, contrast of its texture.
FINISH = {"Ashlar": (0.25, 0.0, 0.55, 0.20, 0.5), "AshlarDark": (0.25, 0.0, 0.3, 0.18, 0.5), "Mortar": (0.0, 0.0, 0.0, 0.0, 0.4), "Plaster": (0.55, 0.0, 0.45, 0.03, 0.22),
          "Concrete": (0.4, 0.0, 0.3, 0.12, 0.4), "Timber": (0.45, 0.0, 0.1, 0.30, 0.75), "TimberDark": (0.3, 0.0, 0.0, 0.2, 0.7), "Copper": (0.55, 0.0, 0.75, 0.12, 0.4),
          "SteelDark": (0.75, 0.0, 0.0, 0.12, 0.4), "SteelBare": (0.35, 0.0, 0.0, 0.15, 0.4), "Brass": (0.0, 0.0, 0.3, 0.05, 0.6), "Black": (0.0, 0.0, 0.0, 0.0, 0.2),
          "Marking": (0.8, 0.0, 0.3, 0.0, 0.3), "CarCream": (0.94, 0.0, 0.7, 0.04, 0.22)}
PAINTED = (0.97, 0.0, 0.4, 0.06, 0.3)
CRUST = (0.13, 0.085, 0.055)
RUST = (0.13, 0.052, 0.022)
VERDIGRIS = (0.16, 0.36, 0.28)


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


def import_meshes(file_name, nanite):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    mesh_pipeline = pipeline.get_editor_property("mesh_pipeline")
    mesh_pipeline.set_editor_property("combine_static_meshes_behavior", unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE)
    mesh_pipeline.set_editor_property("build_nanite", nanite)
    mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    mesh_pipeline.set_editor_property("collision", False)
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


# What both rock and ground know of the sandstone: triplanar texture, and bands of colour by height, bent a little.
SANDSTONE = """
float3 P = World * 0.01;
float3 W = pow(abs(N), 5.0);
W /= W.x + W.y + W.z;
float2 Ux = float2(P.y, -P.z), Uy = float2(P.x, -P.z), Uz = P.xy;
float3 Near = Texture2DSample(Rock, RockSampler, Ux * 0.30).rgb * W.x + Texture2DSample(Rock, RockSampler, Uy * 0.30).rgb * W.y + Texture2DSample(Rock, RockSampler, Uz * 0.30).rgb * W.z;
float3 Far = Texture2DSample(Rock, RockSampler, float2(P.x + P.y * 0.7, P.z * 0.9) * 0.019).rgb;
float H = P.z + P.x * 0.012 + P.y * 0.02 + (Far.r - 0.45) * 5.0 + (Near.r - 0.45) * 0.5;
float Broad = Texture2DSampleLevel(Rock, RockSampler, float2(0.31, H * 0.0107), 2).r;
float Thin = Texture2DSampleLevel(Rock, RockSampler, float2(0.77, H * 0.043), 2).r;
float Band = saturate((Broad - 0.45) * 5.0 + 0.45 + (Thin - 0.45) * 3.0);
float3 Stone = lerp(float3(0.34, 0.125, 0.060), float3(0.53, 0.250, 0.115), Band);
Stone = lerp(Stone, float3(0.62, 0.44, 0.275), smoothstep(0.54, 0.64, Thin + (Broad - 0.45) * 0.4) * 0.8);
"""


def sandstone_inputs(material, rock):
    return {"World": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
            "N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
            "Paint": (expression(material, unreal.MaterialExpressionVertexColor, -700, 1300), ""),
            "Rock": texture_object(material, "Rock", rock["Mask"], MASKS, 0), "RockBump": texture_object(material, "RockBump", rock["Normal"], NORMAL, 300)}


def rock_material(rock):
    """Vertex paint: red is what stands out, green a block's own tone, blue what lies back in a crack."""
    material = fresh_material("M_RopewayRock")
    material.set_editor_property("tangent_space_normal", False)
    facts = SANDSTONE + """
float2 Bx = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Ux * 0.30)).xy + 0.7 * UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Ux * 0.07 + 0.4)).xy;
float2 By = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uy * 0.30)).xy + 0.7 * UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uy * 0.07 + 0.4)).xy;
float2 Bz = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uz * 0.30)).xy;
float3 Way = normalize(N + 1.3 * (float3(0.0, Bx.x, -Bx.y) * W.x + float3(By.x, 0.0, -By.y) * W.y + float3(Bz.x, Bz.y, 0.0) * W.z));
float Dust = smoothstep(0.55, 0.88, N.z * 0.6 + Way.z * 0.4 + (Near.r - 0.45) * 0.3);
float Across = P.x * 0.8 + P.y;
float Drip = Texture2DSample(Rock, RockSampler, float2(Across * 0.055, P.z * 0.0045)).r * 0.65 + Texture2DSample(Rock, RockSampler, float2(Across * 0.21 + 0.3, P.z * 0.011)).r * 0.35;
float Varnish = smoothstep(0.50, 0.64, Drip) * (1.0 - smoothstep(0.35, 0.7, abs(N.z))) * (1.0 - Paint.r * 0.5);
float Wisp = Texture2DSampleLevel(Rock, RockSampler, float2(P.x + P.y * 0.7, P.z * 0.8) * 0.014 + 0.2, 6).r - 0.45;
float Mist = pow(smoothstep(-17.0, -30.5, P.z + Wisp * 22.0), 1.4);  // It stands in cloud.
"""
    return finish(material, (
        ("MP_BASE_COLOR", facts + """
float3 Color = Stone * lerp(0.62, 1.38, Near.r) * lerp(0.80, 1.20, Paint.g);
Color = lerp(Color, Color * float3(0.36, 0.33, 0.35) + float3(0.012, 0.008, 0.008), Varnish * 0.45);
Color = lerp(Color, Color * 0.45, Near.g * 0.35);
Color *= lerp(1.0, 1.28, Paint.r) * lerp(1.0, 0.42, Paint.b);
Color = lerp(Color, float3(0.42, 0.265, 0.15) * lerp(0.6, 1.35, Near.r), Dust * 0.7);
return Color * (1.0 - Mist);""", FLOAT3),
        ("MP_EMISSIVE_COLOR", facts + "return float3(1.02, 1.10, 1.24) * Mist;", FLOAT3),
        ("MP_ROUGHNESS", facts + "return lerp(0.72 + Near.b * 0.25, 0.58, Varnish * 0.6);", FLOAT1),
        ("MP_NORMAL", facts + "return Way;", FLOAT3)), sandstone_inputs(material, rock))


def ground_material(dirt, rock):
    """Vertex paint: red is trodden, green has grass on it, blue is bare rock."""
    material = fresh_material("M_RopewayGround")
    material.set_editor_property("tangent_space_normal", False)
    inputs = {**sandstone_inputs(material, rock), "Dirt": texture_object(material, "Dirt", dirt["Mask"], MASKS, 600), "DirtBump": texture_object(material, "DirtBump", dirt["Normal"], NORMAL, 900)}
    facts = SANDSTONE + """
float2 Turned = float2(P.x * 0.8 - P.y * 0.6, P.x * 0.6 + P.y * 0.8);
float3 D = Texture2DSample(Dirt, DirtSampler, Uz * 0.33).rgb;
float3 DFar = Texture2DSample(Dirt, DirtSampler, Turned * 0.047).rgb;
float Bare = smoothstep(0.38, 0.60, Paint.b + (Near.r - 0.45) * 0.55 - (D.r - 0.5) * 0.35 + (DFar.r - 0.5) * 0.5);
Bare = max(Bare, 1.0 - smoothstep(0.55, 0.75, N.z));
float Track = Paint.r * (1.0 - Bare);
float2 Ripple = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Turned * 0.11)).xy;
"""
    return finish(material, (
        ("MP_BASE_COLOR", facts + """
float3 Earth = lerp(float3(0.30, 0.160, 0.092), float3(0.42, 0.265, 0.165), saturate(DFar.r * 1.6 - 0.35)) * lerp(0.55, 1.45, D.r);
Earth = lerp(Earth, lerp(float3(0.30, 0.17, 0.10), float3(0.58, 0.45, 0.32), D.r), D.g * 0.7);
Earth = lerp(Earth, float3(0.27, 0.185, 0.085) * lerp(0.6, 1.4, D.r), smoothstep(0.2, 0.9, Paint.g + (DFar.r - 0.5)) * 0.55);
Earth = lerp(Earth, float3(0.49, 0.345, 0.23) * lerp(0.75, 1.2, D.r), Track * 0.65);
float3 Slab = lerp(float3(0.36, 0.175, 0.09), float3(0.58, 0.41, 0.27), saturate(Band * 0.5 + Far.r * 0.6)) * lerp(0.55, 1.4, Near.r);
Slab = lerp(Slab, Slab * 0.4, Near.g * 0.5);
return lerp(Earth, Slab, Bare);""", FLOAT3),
        ("MP_ROUGHNESS", facts + "return lerp(0.95 - D.g * 0.15, 0.72 + Near.b * 0.25, Bare);", FLOAT1),
        ("MP_NORMAL", facts + """
float2 E = UnpackNormalMap(Texture2DSample(DirtBump, DirtBumpSampler, Uz * 0.33)).xy * lerp(1.0, 0.6, Track) + 0.35 * Ripple;
float2 S = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uz * 0.30)).xy + 0.6 * Ripple;
return normalize(N + float3(lerp(E, S * 1.2, Bare), 0.0));""", FLOAT3)), inputs)


def flag_material():
    material = fresh_material("M_RopewayFlag")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.1, 0.05, 1))
    return finish(material, (("MP_BASE_COLOR", "return Color.rgb;", FLOAT3), ("MP_SUBSURFACE_COLOR", "return Color.rgb * 0.5;", FLOAT3),
                             ("MP_ROUGHNESS", "return 0.85;", FLOAT1)), {"Color": (tint, "")})


def cloud_material():
    """The top of the cloud. It lights itself, brighter toward the sun and in what stands high: light goes through a cloud, and leaves no
    hard shadows on it. Vertex paint: red is how far a head stands out of what's round it, green its height."""
    material = fresh_material("M_RopewayCloud")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    inputs = {"N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
              "Paint": (expression(material, unreal.MaterialExpressionVertexColor, -700, 1300), "")}
    return finish(material, (("MP_EMISSIVE_COLOR", """
float Sun = saturate(dot(N, normalize(float3(0.0, -0.82, 0.57))) * 0.5 + 0.5);
float Lit = saturate(Sun * Sun * 0.85 + (Paint.r - 0.5) * 0.75 + (Paint.g - 0.5) * 0.35);
float3 Color = lerp(float3(0.50, 0.62, 0.86), float3(1.62, 1.56, 1.46), smoothstep(0.12, 0.95, Lit));
return Color;""", FLOAT3),), inputs)


def instance(slot, parent, vectors, scalars, textures):
    path = f"{FOLDER}/MI_Ropeway_{slot}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Ropeway_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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
    load = lambda folder, name: {use: unreal.load_asset(f"{folder}/T_{name}_{use}") for use in ("Mask", "Normal")}
    textures = {"Concrete": load(DRYDOCK, "Drydock_Concrete"), "Steel": load(DRYDOCK, "Drydock_Steel"), "Wood": load(DRYDOCK, "Drydock_Wood"),
                "Dirt": load(FARFIELD, "Farfield_Dirt"), "Sandstone": load(PROPS, "Prop_Sandstone")}
    surface, lamp, leaf, flag = (unreal.load_asset(f"{PROPS}/M_Prop"), unreal.load_asset(f"{PROPS}/M_PropLamp"), unreal.load_asset(f"{FARFIELD}/M_FarfieldLeaf"), flag_material())
    result = {"Rock": rock_material(textures["Sandstone"]), "Ground": ground_material(textures["Dirt"], textures["Sandstone"]), "Cloud": cloud_material(),
              "Pebble": instance("Pebble", unreal.load_asset(f"{PROPS}/M_PropRock"), {"Dark": (0.19, 0.095, 0.05), "Light": (0.62, 0.42, 0.26)}, {"Rust": 0.5}, textures["Sandstone"])}
    for slot, (tint, metallic, roughness, texture, glow) in LAYOUT["surfaces"].items():
        if slot in result:
            continue
        if texture in ("Leaf", "Cloth"):
            result[slot] = instance(slot, leaf if texture == "Leaf" else flag, {"Color": tint}, {}, {})
            continue
        if glow:
            result[slot] = instance(slot, lamp, {"Color": tint}, {"Brightness": float(glow)}, {})
            continue
        wear, wet, streaks, vary, contrast = FINISH.get(slot, PAINTED)
        steel = texture == "Steel"
        worn = VERDIGRIS if slot == "Copper" else RUST if steel else CRUST if texture == "Sandstone" else [c * 0.45 for c in tint]
        edge = (0.17, 0.12, 0.08) if slot == "Copper" else (0.28, 0.27, 0.26) if steel else [min(1.0, c * 1.35) for c in tint]
        result[slot] = instance(slot, surface, {"Color": tint, "WornColor": worn, "EdgeColor": edge},
                                {"Metallic": metallic, "Roughness": roughness, "Wear": wear, "Wet": wet, "Streaking": streaks, "Vary": vary, "Contrast": contrast,
                                 "Tile": 0.5 if texture == "Wood" else 0.33 if texture == "Sandstone" else 0.25}, {**textures[texture], "Streaks": textures["Concrete"]["Mask"]})
    return result


# ---------------------------------------------------------------- The map
def build_meshes(materials):
    import_meshes("Ropeway.glb", True)
    import_meshes("Ropeway_Collision.glb", False)
    found = find_meshes()
    meshes = {}
    for name in LAYOUT["modules"]:
        mesh = found.get(f"SM_Ropeway_{name}")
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
        leafy, land = name.startswith(("Straw", "Sage")), name.startswith(("Mesa", "Stack", "Spire", "TerminalRock", "CloudSea", "House", "Walls", "Causeway", "Shelter", "Bridge"))
        if leafy or land:
            nanite = mesh.get_editor_property("nanite_settings")
            if leafy:  # Or the leaves thin out to nothing with distance.
                nanite.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
            else:  # Light is traced against a simpler copy: near enough to this one that it isn't found inside it.
                proxy = mesh.get_editor_property("ray_tracing_proxy_settings")
                proxy.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.RELATIVE_ERROR)
                proxy.set_editor_property("fallback_relative_error", 0.2)
                mesh.set_editor_property("ray_tracing_proxy_settings", proxy)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, nanite, True)
        body = mesh.get_editor_property("body_setup")
        if name in LAYOUT["collision"]:
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Ropeway_{name}_Collision"])
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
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


def scatter(name, mesh, rows):
    """Many copies of a small plant or stone in one component. They stop nothing, and cast no shadows beyond what the screen shows."""
    actor = spawn(unreal.Actor, (0, 0, 0), f"Plants_{name}", "Geometry/Plants")
    system = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    parent = system.k2_gather_subobject_data_for_instance(actor)[0]
    handle, problem = system.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=parent, new_class=unreal.InstancedStaticMeshComponent))
    if not problem.is_empty():
        raise RuntimeError(f"No component for {name}: {problem}")
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    component = library.get_object(library.get_data(handle))
    component.set_static_mesh(mesh)
    component.set_collision_profile_name("NoCollision")
    for key in ("cast_shadow", "visible_in_ray_tracing", "affect_distance_field_lighting", "affect_dynamic_indirect_lighting", "can_ever_affect_navigation"):
        component.set_editor_property(key, False)
    placed = []
    for x, y, z, turn, size, nx, ny in rows:
        up = unreal.Vector(nx, -ny, max(0.1, 1.0 - nx * nx - ny * ny) ** 0.5)
        forward = unreal.Rotator(roll=0, pitch=0, yaw=-turn).get_forward_vector()
        placed.append(unreal.Transform(location((x, y, z)), unreal.MathLibrary.make_rot_from_zx(up, forward), unreal.Vector(size, size, size)))
    component.add_instances(placed, False, True)


def build_map(meshes):
    for i, p in enumerate(LAYOUT["places"]):
        name = p["module"]
        actor = spawn(unreal.StaticMeshActor, p["at"], f"{name}_{i}", f"Geometry/{name}", unreal.Rotator(roll=0, pitch=0, yaw=-p["yaw"]))
        component = actor.static_mesh_component
        component.set_static_mesh(meshes[name])
        if name in LAYOUT["hidden"]:  # What one walks on. Pieces show it.
            component.set_visibility(False)
            for key in ("cast_shadow", "visible_in_ray_tracing", "affect_distance_field_lighting"):
                component.set_editor_property(key, False)
        if name not in LAYOUT["collision"] and name not in LAYOUT["props"]:
            component.set_collision_profile_name("NoCollision")  # Just turning collision off is lost when the map loads.
        if name == "CloudSea":
            component.set_editor_property("cast_shadow", False)
            # Bodies come to rest in it. Shots, cameras and bots don't know it's there.
            component.set_collision_profile_name("Custom")
            component.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
            component.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
            component.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PHYSICS_BODY, unreal.CollisionResponseType.ECR_BLOCK)
            component.set_collision_enabled(unreal.CollisionEnabled.PHYSICS_ONLY)
            component.set_editor_property("can_ever_affect_navigation", False)

    for name, rows in PLANTS.items():
        scatter(name, meshes[name], rows)

    ropeway = spawn(unreal.load_class(None, "/Script/SweepSnipe.Ropeway"), (0, 0, 0), "Ropeway", "Gameplay")
    ropeway.set_editor_property("path", [location(p) for p in LAYOUT["rope"]])
    ropeway.set_editor_property("car_mesh", meshes["Car"])

    for s in LAYOUT["starts"]:
        x, y, z = s["at"]
        start = spawn(unreal.PlayerStart, (x, y, z + 1), f"PlayerStart_Slot{s['slot']}", "Gameplay", unreal.Rotator(roll=0, pitch=0, yaw=-s["yaw"]))
        start.set_editor_property("player_start_tag", f"Slot{s['slot']}")

    for i, at in enumerate(LAYOUT["lights"]):  # The galleries and control rooms, so nobody inside is lost in the dark.
        light(spawn(unreal.PointLight, at, f"RoomLight_{i}", "Lighting"), unreal.PointLightComponent, intensity_units=unreal.LightUnits.CANDELAS,
              intensity=9.0, light_color=unreal.Color(r=255, g=214, b=165), attenuation_radius=900.0, source_radius=8.0)

    # A sun straight along the chasm, so neither side looks into it.
    sun = spawn(unreal.DirectionalLight, (0, 0, 60), "Sun", "Lighting", unreal.Vector(0.0, 0.82, -0.57).rotator())
    light(sun, unreal.DirectionalLightComponent, atmosphere_sun_light=True, intensity=8.0, light_color=unreal.Color(r=255, g=228, b=196),
          dynamic_shadow_distance_movable_light=25000.0)
    light(spawn(unreal.SkyLight, (0, 0, 60), "Sky", "Lighting"), unreal.SkyLightComponent, real_time_capture=True, intensity=1.8)
    spawn(unreal.SkyAtmosphere, (0, 0, 0), "Atmosphere", "Lighting")
    # Haze over the cloud. It begins past the far mesa, so a player over there stays clear.
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, -33), "Haze", "Lighting").get_component_by_class(unreal.ExponentialHeightFogComponent)
    for key, value in (("fog_density", 0.12), ("fog_height_falloff", 0.35), ("start_distance", 12500.0),
                       ("fog_inscattering_luminance", unreal.LinearColor(1.6, 1.7, 1.9, 1.0))):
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
RESULT = f"Ropeway map built: {MAP_PATH}, {len(LAYOUT['places'])} pieces from {len(MESHES)} meshes"
unreal.log(RESULT)
RESULT
