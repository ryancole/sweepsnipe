"""Import the Spillway art and build its map (/Game/Maps/Spillway) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_spillway.py has written etc/art/spillway, and with Farfield's
assets in place: it uses their stone and steel textures. Re-running rebuilds everything; run place_pickups.py and
place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights, two player starts tagged Slot0
and Slot1, and the vents (ASurgeVent) with their targets. Its World Settings select ASweepSnipeDuelGameMode, and a Kill Z
just over the water.

- /Game/SweepSnipe/Maps/Spillway/SM_Spillway_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. The water stops neither, but the bodies of the fallen float in it.
- M_Spillway, with an instance per surface (MI_Spillway_*): tone, wear, roughness and normal from the shared textures.
- M_SpillwayRock: the cliffs, with moss where they're level. M_SpillwayWater, M_SpillwayFalls and M_SpillwayJet move.

The layout comes from Spillway.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Spillway"
FOLDER = "/Game/SweepSnipe/Maps/Spillway"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "spillway"))
TEXTURES = "/Game/SweepSnipe/Maps/Farfield"  # Stone and steel are the same everywhere.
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

# Surface: how much of the wear mask shows (moss on stone, rust on steel).
WEAR = {"Concrete": 0.45, "ConcreteDark": 0.3, "Brick": 0.25, "Slate": 0.2, "PaintPlum": 0.4, "PaintLime": 0.4}
# How much of the normal map shows: the stone one is cut for rock.
RELIEF = {"Concrete": 0.3, "ConcreteDark": 0.35, "Brick": 0.4, "Slate": 0.3}
MOSS = (0.10, 0.13, 0.05)
RUST = (0.16, 0.06, 0.025)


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


def sample(material, name, texture, tiling, sampler, y):
    uv = expression(material, unreal.MaterialExpressionTextureCoordinate, -1300, y, u_tiling=tiling, v_tiling=tiling)
    node = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler)
    connect(uv, "", node, "UVs")
    return node


def finish(material, outputs, inputs):
    for i, (name, code, kind) in enumerate(outputs):
        node = custom(material, 250 * i, code, inputs, kind)
        lib.connect_material_property(node, "", getattr(unreal.MaterialProperty, name))
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.recompile_material(material)
    eal.save_loaded_asset(material)
    return material


def surface_material(textures):
    material = fresh_material("M_Spillway")
    inputs = {"Near": (sample(material, "Mask", textures["Mask"], 0.3, MASKS, 0), "RGB"),
              "Far": (sample(material, "Mask", textures["Mask"], 0.037, MASKS, 300), "RGB"),
              "Bump": (sample(material, "Normal", textures["Normal"], 0.3, NORMAL, 600), "RGB")}
    for i, (name, default) in enumerate((("Color", (0.3, 0.3, 0.3)), ("WornColor", RUST))):
        inputs[name] = (expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 * i, parameter_name=name,
                                   default_value=unreal.LinearColor(*default, 1.0)), "")
    for i, (name, default) in enumerate((("Metallic", 0.0), ("Roughness", 0.5), ("Wear", 1.0), ("Relief", 1.0))):
        inputs[name] = (expression(material, unreal.MaterialExpressionScalarParameter, -700, 450 + 100 * i, parameter_name=name, default_value=default), "")
    worn = "float Worn = saturate(Near.g * Wear * smoothstep(0.3, 0.6, Far.r));\n"
    return finish(material, (
        ("MP_BASE_COLOR", worn + "return lerp(Color.rgb * lerp(0.6, 1.4, Near.r) * lerp(0.75, 1.25, Far.r), WornColor.rgb, Worn);", FLOAT3),
        ("MP_METALLIC", worn + "return Metallic * (1.0 - Worn);", FLOAT1),
        ("MP_ROUGHNESS", worn + "return lerp(saturate(Roughness + (Near.b - 0.5) * 0.35), 0.9, Worn);", FLOAT1),
        ("MP_NORMAL", "return normalize(lerp(float3(0.0, 0.0, 1.0), Bump, Relief));", FLOAT3)), inputs)


def moving(material):
    return {"P": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
            "T": (expression(material, unreal.MaterialExpressionTime, -700, 1700), "")}


def texture_object(material, name, texture, sampler, y):
    return expression(material, unreal.MaterialExpressionTextureObjectParameter, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler), ""


def rock_material(stone):
    """Wet grey-green rock, with moss where it's nearly level."""
    material = fresh_material("M_SpillwayRock")
    inputs = {"Stone": (sample(material, "StoneMask", stone["Mask"], 0.14, MASKS, 0), "RGB"),
              "Fine": (sample(material, "StoneMask", stone["Mask"], 0.55, MASKS, 750), "RGB"),
              "Far": (sample(material, "StoneMask", stone["Mask"], 0.019, MASKS, 250), "RGB"),
              "Bump": (sample(material, "StoneNormal", stone["Normal"], 0.14, NORMAL, 500), "RGB"),
              "Up": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), "")}
    moss = "float Moss = smoothstep(0.62, 0.8, Up.z + (Far.r - 0.5) * 0.35 + (Stone.r - 0.5) * 0.5 + (Fine.r - 0.5) * 0.3);\n"
    return finish(material, (
        ("MP_BASE_COLOR", moss + """
float3 Rock = lerp(float3(0.085, 0.10, 0.105), float3(0.23, 0.235, 0.22), saturate(Far.r * 0.4 + Stone.r * 0.6)) * lerp(0.6, 1.4, Fine.r);
return lerp(Rock, float3(0.075, 0.105, 0.035) * lerp(0.6, 1.5, Stone.r), Moss * 0.8);""", FLOAT3),
        ("MP_ROUGHNESS", moss + "return lerp(0.55 + Stone.b * 0.3, 0.95, Moss);", FLOAT1),
        ("MP_NORMAL", "return normalize(Bump);", FLOAT3)), inputs)


def water_material(stone):
    """Dark and nearly still: two sets of ripples crossing. White where it's about to go over a rim."""
    material = fresh_material("M_SpillwayWater")
    inputs = {**moving(material), "Ripples": texture_object(material, "Ripples", stone["Normal"], NORMAL, 0)}
    return finish(material, (
        ("MP_BASE_COLOR", "return float3(0.012, 0.035, 0.034);", FLOAT3),
        ("MP_ROUGHNESS", "return 0.12;", FLOAT1),
        ("MP_SPECULAR", "return 0.4;", FLOAT1),
        ("MP_NORMAL", """
float2 At = P.xy * 0.01;
float3 A = UnpackNormalMap(Texture2DSample(Ripples, RipplesSampler, At * 0.11 + T * float2(0.012, 0.007)));
float3 B = UnpackNormalMap(Texture2DSample(Ripples, RipplesSampler, At * 0.037 - T * float2(0.004, 0.006)));
return normalize(float3((A.xy + B.xy) * 0.16, 1.0));""", FLOAT3)), inputs)


def falls_material(stone):
    """Streaks of white water sliding over the rim and down the shaft, darker with depth."""
    material = fresh_material("M_SpillwayFalls")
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
float White = smoothstep(0.42, 0.95, Thin * 0.7 + Broad * 0.6) * smoothstep(12.4, 8.4, R);
"""
    return finish(material, (
        ("MP_BASE_COLOR", white + "return lerp(float3(0.012, 0.04, 0.038), float3(0.40, 0.53, 0.56), White) * exp(-Down * 0.07);", FLOAT3),
        ("MP_ROUGHNESS", white + "return lerp(0.15, 0.7, White);", FLOAT1)), inputs)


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
    textures = {kind: {use: unreal.load_asset(f"{TEXTURES}/T_Farfield_{kind}_{use}") for use in ("Mask", "Normal")} for kind in ("Stone", "Steel")}
    surface, stone = surface_material(textures["Stone"]), textures["Stone"]
    result = {"Rock": rock_material(stone), "Water": water_material(stone), "Falls": falls_material(stone), "Jet": jet_material(stone)}
    for slot, (tint, metallic, roughness, texture) in LAYOUT["surfaces"].items():
        if slot not in result:
            result[slot] = instance(slot, surface, {"Color": tint, "WornColor": RUST if texture == "Steel" else MOSS},
                                    {"Metallic": metallic, "Roughness": roughness, "Wear": WEAR.get(slot, 1.0), "Relief": RELIEF.get(slot, 1.0)}, textures[texture])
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
        if name == "Jet":  # Nanite draws nothing translucent.
            nanite = mesh.get_editor_property("nanite_settings")
            nanite.set_editor_property("enabled", False)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, nanite, True)
        meshes[name] = mesh
    for mesh in found.values():
        eal.save_loaded_asset(mesh)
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
        if name not in LAYOUT["collision"]:
            component.set_collision_profile_name("NoCollision")  # Just turning collision off is lost when the map loads.
        if name == "Water":
            component.set_editor_property("cast_shadow", False)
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
