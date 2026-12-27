"""Import the Farfield art and build its map (/Game/Maps/Farfield) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_farfield.py has written etc/art/farfield. Re-running rebuilds
everything; run place_grenade_pickups.py and place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights and two
player starts tagged Slot0 and Slot1, and its World Settings select ASweepSnipeDuelGameMode.

- /Game/SweepSnipe/Maps/Farfield/SM_Farfield_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. Leaves and grass stop neither.
- M_Farfield, with an instance per surface (MI_Farfield_*): tone, wear, roughness and normal from the shared textures.
- M_FarfieldGround: turf, track and heather from the painted top-down texture, and bare rock wherever the ground is steep.
- M_FarfieldLeaf: two-sided needles and grass, lit through by the sun.

The layout comes from Farfield.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Farfield"
FOLDER = "/Game/SweepSnipe/Maps/Farfield"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "farfield"))
M = 100.0  # cm per metre

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
MASKS = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

with open(os.path.join(SOURCE, "Farfield.json")) as layout_file:
    LAYOUT = json.load(layout_file)

# Surface: how much of the wear mask shows (lichen on stone, rust on steel).
WEAR = {"Basalt": 0.55, "Concrete": 0.5, "ConcreteDark": 0.3, "PanelWhite": 0.45, "Bark": 0.3}
# How much of the normal map shows: the stone one is cut for rock.
RELIEF = {"Concrete": 0.35, "ConcreteDark": 0.35, "PanelWhite": 0.5, "PanelGrey": 0.5}
LICHEN = (0.23, 0.21, 0.12)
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


def import_texture(name, compression, normal):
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
    material = fresh_material("M_Farfield")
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


def ground_material(turf, stone, paint):
    material = fresh_material("M_FarfieldGround")
    # The paint covers a square around the centre. Its bottom row is Blender's -Y, Unreal's +Y, as is the image's last row.
    position = expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500)
    where = custom(material, 1500, f"return saturate(P.xy / {2 * LAYOUT['splat_half'] * M:.1f} + 0.5);", {"P": (position, "")},
                   unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    painted = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1050, 1500, parameter_name="Paint", texture=paint, sampler_type=MASKS)
    connect(where, "", painted, "UVs")
    inputs = {"Turf": (sample(material, "TurfMask", turf["Mask"], 0.4, MASKS, 0), "RGB"),
              "TurfFar": (sample(material, "TurfMask", turf["Mask"], 0.043, MASKS, 250), "RGB"),
              "Stone": (sample(material, "StoneMask", stone["Mask"], 0.16, MASKS, 500), "RGB"),
              "StoneFar": (sample(material, "StoneMask", stone["Mask"], 0.021, MASKS, 750), "RGB"),
              "TurfBump": (sample(material, "TurfNormal", turf["Normal"], 0.4, NORMAL, 1000), "RGB"),
              "StoneBump": (sample(material, "StoneNormal", stone["Normal"], 0.16, NORMAL, 1250), "RGB"),
              "Paint": (painted, "RGB"),
              "P": (position, ""),
              "Up": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), "")}
    blend = f"""
float Inside = step(max(abs(P.x), abs(P.y)), {LAYOUT['splat_half'] * M:.1f});  // Past the paint, the turf's own noise takes over.
""" + """
float Rock = 1.0 - smoothstep(0.66, 0.82, Up.z + (Turf.r - 0.5) * 0.25);
float Track = smoothstep(0.25, 0.65, Paint.r + (Turf.r - 0.5) * 0.7) * (1.0 - Rock) * Inside;
float Bloom = smoothstep(0.2, 0.9, lerp(TurfFar.g * 0.6, Paint.g, Inside) + (Turf.r - 0.5) * 0.9);
"""
    return finish(material, (
        ("MP_BASE_COLOR", blend + """
float3 Grass = lerp(float3(0.085, 0.08, 0.036), float3(0.20, 0.155, 0.07), saturate(TurfFar.r * 1.5 - 0.25));
Grass = lerp(Grass, float3(0.085, 0.05, 0.062), Bloom * 0.7) * lerp(0.55, 1.45, Turf.r);
float3 Dirt = float3(0.19, 0.145, 0.10) * lerp(0.65, 1.35, Turf.r);
float3 Cliff = lerp(float3(0.10, 0.10, 0.108) * lerp(0.6, 1.5, Stone.r) * lerp(0.65, 1.35, StoneFar.r), float3(0.20, 0.18, 0.10), Stone.g * 0.35);
return lerp(lerp(Grass, Dirt, Track), Cliff, Rock) * lerp(1.0, Paint.b, 0.8 * Inside);""", FLOAT3),
        ("MP_ROUGHNESS", blend + "return lerp(0.95, 0.72 + Stone.b * 0.2, Rock);", FLOAT1),
        ("MP_NORMAL", blend + "return normalize(lerp(TurfBump, StoneBump, Rock));", FLOAT3)), inputs)


def leaf_material():
    material = fresh_material("M_FarfieldLeaf")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    position = expression(material, unreal.MaterialExpressionWorldPosition, -1000, 0)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.3, 0.05, 1))
    vary = "float V = 0.5 + 0.25 * (sin(P.x * 0.0071 + P.y * 0.0043) + sin(P.y * 0.031 - P.x * 0.023 + P.z * 0.019));\n"
    return finish(material, (
        ("MP_BASE_COLOR", vary + "return Color.rgb * lerp(float3(0.62, 0.75, 0.9), float3(1.25, 1.1, 1.0), V);", FLOAT3),
        ("MP_SUBSURFACE_COLOR", "return Color.rgb * 0.6;", FLOAT3),
        ("MP_ROUGHNESS", "return 0.85;", FLOAT1)), {"P": (position, ""), "Color": (tint, "")})


def instance(slot, parent, vectors, scalars, textures):
    path = f"{FOLDER}/MI_Farfield_{slot}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Farfield_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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
    textures = {}
    for kind in ("Stone", "Turf", "Steel"):
        textures[kind] = {
            "Mask": import_texture(f"T_Farfield_{kind}_Mask", unreal.TextureCompressionSettings.TC_MASKS, False),
            "Normal": import_texture(f"T_Farfield_{kind}_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, True)}
    paint = import_texture("T_Farfield_Paint", unreal.TextureCompressionSettings.TC_MASKS, False)
    surface, leaf = surface_material(textures["Stone"]), leaf_material()
    result = {"Ground": ground_material(textures["Turf"], textures["Stone"], paint)}
    for slot, (tint, metallic, roughness, texture) in LAYOUT["surfaces"].items():
        if texture is None:
            result[slot] = instance(slot, leaf, {"Color": tint}, {}, {})
        elif slot != "Ground":
            result[slot] = instance(slot, surface, {"Color": tint, "WornColor": RUST if texture == "Steel" else LICHEN},
                                    {"Metallic": metallic, "Roughness": roughness, "Wear": WEAR.get(slot, 1.0), "Relief": RELIEF.get(slot, 1.0)}, textures[texture])
    return result


# ---------------------------------------------------------------- The map
def build_meshes(materials):
    import_meshes("Farfield.glb", True)
    import_meshes("Farfield_Collision.glb", False)
    found = find_meshes()
    meshes = {}
    for name in LAYOUT["modules"]:
        mesh = found.get(f"SM_Farfield_{name}")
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
        if name.startswith("Larch") or name == "Grass":  # Or the leaves thin out to nothing with distance.
            nanite = mesh.get_editor_property("nanite_settings")
            nanite.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, nanite, True)
        body = mesh.get_editor_property("body_setup")
        if name in LAYOUT["collision"]:
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Farfield_{name}_Collision"])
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
        if name == "Grass":
            component.set_editor_property("cast_shadow", False)

    for s in LAYOUT["starts"]:
        x, y, z = s["at"]
        start = spawn(unreal.PlayerStart, (x, y, z + 1), f"PlayerStart_Slot{s['slot']}", "Gameplay", unreal.Rotator(roll=0, pitch=0, yaw=-s["yaw"]))
        start.set_editor_property("player_start_tag", f"Slot{s['slot']}")

    for i, at in enumerate(LAYOUT["lights"]):  # The galleries and control rooms, so nobody inside is lost in the dark.
        light(spawn(unreal.PointLight, at, f"RoomLight_{i}", "Lighting"), unreal.PointLightComponent, intensity_units=unreal.LightUnits.CANDELAS,
              intensity=9.0, light_color=unreal.Color(r=255, g=214, b=165), attenuation_radius=1000.0, source_radius=8.0)

    # A low sun straight across the valley, so neither side looks into it.
    sun = spawn(unreal.DirectionalLight, (0, 0, 60), "Sun", "Lighting", unreal.Vector(0.0, 0.80, -0.60).rotator())
    light(sun, unreal.DirectionalLightComponent, atmosphere_sun_light=True, intensity=9.0, light_color=unreal.Color(r=255, g=234, b=210),
          dynamic_shadow_distance_movable_light=30000.0)
    light(spawn(unreal.SkyLight, (0, 0, 60), "Sky", "Lighting"), unreal.SkyLightComponent, real_time_capture=True, intensity=2.2)
    spawn(unreal.SkyAtmosphere, (0, 0, 0), "Atmosphere", "Lighting")
    clouds = spawn(unreal.VolumetricCloud, (0, 0, 0), "Clouds", "Lighting").get_component_by_class(unreal.VolumetricCloudComponent)
    clouds.set_editor_property("material", unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst"))
    # Mist beyond the cliffs, thin enough inside them that a player at the far station stays clear.
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), "Mist", "Lighting").get_component_by_class(unreal.ExponentialHeightFogComponent)
    for key, value in (("fog_density", 0.012), ("fog_height_falloff", 0.05), ("start_distance", 15000.0)):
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
    world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Script/SweepSnipeMatch.SweepSnipeDuelGameMode"))
    if not level_editor.save_current_level():
        raise RuntimeError(f"Couldn't save {MAP_PATH}")


open_empty_map()
MESHES = build_meshes(build_materials())
build_map(MESHES)
RESULT = f"Farfield map built: {MAP_PATH}, {len(LAYOUT['places'])} pieces from {len(MESHES)} meshes"
unreal.log(RESULT)
RESULT
