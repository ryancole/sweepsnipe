"""Import the Ropeway art and build its map (/Game/Maps/Ropeway) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_ropeway.py has written etc/art/ropeway, and with Farfield's
assets in place: it uses their stone, turf and steel textures. Re-running rebuilds everything; run place_pickups.py and
place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights, two player starts tagged Slot0
and Slot1, and the cable cars (ARopeway) with their path. Its World Settings select ASweepSnipeDuelGameMode, and a Kill Z
just below the lowest ground.

- /Game/SweepSnipe/Maps/Ropeway/SM_Ropeway_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. The cloud and what's out of reach stop neither, but
  the bodies of the fallen come to rest in the cloud.
- M_Ropeway, with an instance per surface (MI_Ropeway_*): tone, wear, roughness and normal from the shared textures.
- M_RopewayGround: gravel and dry grass, and banded sandstone wherever the ground is steep. M_RopewayCloud, M_RopewayFlag.

The layout comes from Ropeway.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Ropeway"
FOLDER = "/Game/SweepSnipe/Maps/Ropeway"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "ropeway"))
TEXTURES = "/Game/SweepSnipe/Maps/Farfield"  # Stone, turf and steel are the same everywhere.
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

# Surface: how much of the wear mask shows (lichen on stone, rust on steel).
WEAR = {"Masonry": 0.5, "MasonryDark": 0.3, "Timber": 0.2, "CarBlue": 0.8, "CarCream": 0.8}
# How much of the normal map shows: the stone one is cut for rock.
RELIEF = {"Masonry": 0.4, "MasonryDark": 0.4, "Timber": 0.3, "CarBlue": 0.5, "CarCream": 0.5}
LICHEN = (0.30, 0.27, 0.15)
RUST = (0.15, 0.06, 0.025)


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
    material = fresh_material("M_Ropeway")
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


def ground_material(turf, stone):
    """Dry gravel and grass where it's level, sandstone in level bands where it's steep."""
    material = fresh_material("M_RopewayGround")
    position = expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500)
    inputs = {"Turf": (sample(material, "TurfMask", turf["Mask"], 0.4, MASKS, 0), "RGB"),
              "TurfFar": (sample(material, "TurfMask", turf["Mask"], 0.043, MASKS, 250), "RGB"),
              "Stone": (sample(material, "StoneMask", stone["Mask"], 0.16, MASKS, 500), "RGB"),
              "StoneFar": (sample(material, "StoneMask", stone["Mask"], 0.021, MASKS, 750), "RGB"),
              "TurfBump": (sample(material, "TurfNormal", turf["Normal"], 0.4, NORMAL, 1000), "RGB"),
              "StoneBump": (sample(material, "StoneNormal", stone["Normal"], 0.16, NORMAL, 1250), "RGB"),
              "P": (position, ""),
              "Up": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), "")}
    blend = "float Rock = 1.0 - smoothstep(0.62, 0.82, Up.z + (Turf.r - 0.5) * 0.25);\n"
    return finish(material, (
        ("MP_BASE_COLOR", blend + """
float3 Gravel = float3(0.33, 0.235, 0.15) * lerp(0.6, 1.4, Turf.r);
float3 Grass = float3(0.20, 0.175, 0.075) * lerp(0.6, 1.4, Turf.r);
float3 Flat = lerp(Gravel, Grass, smoothstep(0.35, 0.75, TurfFar.r + (Turf.r - 0.5) * 0.5) * 0.55);
float H = P.z * 0.01 + (StoneFar.r - 0.5) * 2.2;
float Band = 0.5 + 0.28 * sin(H * 1.9) + 0.22 * sin(H * 0.63 + 1.7);
float3 Cliff = lerp(float3(0.30, 0.125, 0.06), float3(0.52, 0.32, 0.17), Band);
Cliff = lerp(Cliff, float3(0.58, 0.47, 0.34), smoothstep(0.93, 0.99, sin(H * 0.9 + 0.6)) * 0.6);
Cliff *= lerp(0.65, 1.35, Stone.r) * lerp(0.8, 1.2, StoneFar.r);
return lerp(Flat, Cliff, Rock);""", FLOAT3),
        ("MP_ROUGHNESS", blend + "return lerp(0.95, 0.75 + Stone.b * 0.2, Rock);", FLOAT1),
        ("MP_NORMAL", blend + "return normalize(lerp(TurfBump, StoneBump, Rock));", FLOAT3)), inputs)


def flag_material():
    material = fresh_material("M_RopewayFlag")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.1, 0.05, 1))
    return finish(material, (("MP_BASE_COLOR", "return Color.rgb;", FLOAT3), ("MP_SUBSURFACE_COLOR", "return Color.rgb * 0.5;", FLOAT3),
                             ("MP_ROUGHNESS", "return 0.85;", FLOAT1)), {"Color": (tint, "")})


def cloud_material():
    """The top of the cloud: white, and lit from within, as light goes through it."""
    material = fresh_material("M_RopewayCloud")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color", default_value=unreal.LinearColor(0.86, 0.88, 0.92, 1))
    return finish(material, (("MP_BASE_COLOR", "return Color.rgb;", FLOAT3), ("MP_SUBSURFACE_COLOR", "return Color.rgb;", FLOAT3), ("MP_OPACITY", "return 0.3;", FLOAT1),
                             ("MP_SPECULAR", "return 0.0;", FLOAT1), ("MP_ROUGHNESS", "return 1.0;", FLOAT1)), {"Color": (tint, "")})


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
    textures = {kind: {use: unreal.load_asset(f"{TEXTURES}/T_Farfield_{kind}_{use}") for use in ("Mask", "Normal")} for kind in ("Stone", "Turf", "Steel")}
    surface, flag = surface_material(textures["Stone"]), flag_material()
    result = {"Ground": ground_material(textures["Turf"], textures["Stone"]), "Cloud": cloud_material()}
    for slot, (tint, metallic, roughness, texture) in LAYOUT["surfaces"].items():
        if texture is None:
            result[slot] = instance(slot, flag, {"Color": tint}, {}, {})
        elif slot not in result:
            result[slot] = instance(slot, surface, {"Color": tint, "WornColor": RUST if texture == "Steel" else LICHEN},
                                    {"Metallic": metallic, "Roughness": roughness, "Wear": WEAR.get(slot, 1.0), "Relief": RELIEF.get(slot, 1.0)}, textures[texture])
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
        body = mesh.get_editor_property("body_setup")
        if name in LAYOUT["collision"]:
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Ropeway_{name}_Collision"])
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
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
        if name == "CloudSea":
            component.set_editor_property("cast_shadow", False)
            # Bodies come to rest in it. Shots, cameras and bots don't know it's there.
            component.set_collision_profile_name("Custom")
            component.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
            component.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
            component.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PHYSICS_BODY, unreal.CollisionResponseType.ECR_BLOCK)
            component.set_collision_enabled(unreal.CollisionEnabled.PHYSICS_ONLY)
            component.set_editor_property("can_ever_affect_navigation", False)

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
