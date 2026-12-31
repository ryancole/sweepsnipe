"""Import the Drydock art and build its map (/Game/Maps/Drydock) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_drydock.py has written etc/art/drydock. Re-running rebuilds
everything; run place_pickups.py and place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights and two
player starts tagged Slot0 and Slot1, and its World Settings select ASweepSnipeDuelGameMode. Its props come from create_props.py,
which has to run first.

- /Game/SweepSnipe/Maps/Drydock/SM_Drydock_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike, so chamfers and ribs never catch either.
- M_Drydock, with an instance per surface (MI_Drydock_*): tone, wear, roughness and normal from the shared textures, in
  metres of UV, with a second, much larger sample so the tiling doesn't show. The meshes' vertex colours say which faces
  are edges, where paint goes first (red), and give each piece a tone of its own (green). Streaks run down walls, grime
  gathers near the floor, and Wet darkens and polishes the low patches.
- M_DrydockLamp: the unlit lamp faces.

The layout comes from Drydock.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Drydock"
FOLDER = "/Game/SweepSnipe/Maps/Drydock"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "drydock"))
PROPS = "/Game/SweepSnipe/Props"
M = 100.0  # cm per metre

assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

with open(os.path.join(SOURCE, "Drydock.json")) as layout_file:
    LAYOUT = json.load(layout_file)

# Surface: how much of it is worn, wetness, streaks running down it, how much its pieces differ, contrast of its texture.
FINISH = {"Concrete": (0.5, 0.75, 0.35, 0.10, 0.45), "ConcreteDark": (0.5, 1.0, 0.5, 0.10, 0.45), "Plaster": (0.45, 0.0, 0.45, 0.0, 0.35),
          "Marking": (0.95, 0.3, 0.0, 0.0, 0.3), "HazardPaint": (0.95, 0.2, 0.0, 0.05, 0.3), "Rubber": (0.2, 0.0, 0.0, 0.1, 0.5),
          "Wood": (0.55, 0.0, 0.1, 0.32, 0.75), "Cladding": (0.55, 0.0, 0.7, 0.05, 0.3),
          "SteelBare": (0.35, 0.0, 0.0, 0.15, 0.4), "SteelDark": (0.75, 0.0, 0.0, 0.12, 0.4), "Bronze": (0.0, 0.0, 0.0, 0.05, 0.6),
          "HullRed": (0.97, 0.0, 0.5, 0.06, 0.3), "HullWhite": (0.92, 0.0, 0.5, 0.04, 0.2), "Glass": (0.0, 0.0, 0.0, 0.0, 0.2)}
PAINTED = (0.97, 0.0, 0.3, 0.06, 0.3)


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


def surface_material(mask, normal):
    material = fresh_material("M_Drydock")
    masks = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    world = expression(material, unreal.MaterialExpressionWorldPosition, -1700, 500)
    up = expression(material, unreal.MaterialExpressionVertexNormalWS, -1700, 700)
    paint = expression(material, unreal.MaterialExpressionVertexColor, -700, 1100)

    def scalar(name, default, x, y):
        return expression(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)

    def sample(name, texture, sampler, uv, y):
        node = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -1050, y, parameter_name=name, texture=texture, sampler_type=sampler)
        connect(uv, "", node, "UVs")
        return node

    # The piece's own UVs, in metres. Far and Streak come from where it is in the hall instead, so they run on across pieces.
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
    inputs = {"Near": (near, "RGB"), "Far": (far, "RGB"), "Drip": (streak, "RGB"), "Paint": (paint, ""), "World": (world, ""), "Up": (up, "")}
    for i, (name, default) in enumerate((("Color", (0.3, 0.3, 0.3)), ("WornColor", (0.10, 0.045, 0.02)), ("EdgeColor", (0.3, 0.29, 0.28)))):
        inputs[name] = (expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 * i, parameter_name=name,
                                   default_value=unreal.LinearColor(*default, 1.0)), "")
    for i, (name, default) in enumerate((("Metallic", 0.0), ("Roughness", 0.5), ("Wear", 1.0), ("Wet", 0.0), ("Streaking", 0.0), ("Vary", 0.1), ("Contrast", 0.6))):
        inputs[name] = (scalar(name, default, -700, 650 + 60 * i), "")
    # Worn: chipped through, sooner on edges and in some areas than others. Halo: the stain round a chip.
    # Pool: wet patches. Grime: what the floor kicks up onto whatever stands on it.
    facts = """
float Edge = Paint.r;
float Ready = Near.g + (Far.r - 0.5) * 0.35 + Edge * 0.3;
float Limit = lerp(1.25, 0.76, saturate(Wear));
float Worn = smoothstep(Limit, Limit + 0.03, Ready);
float Halo = smoothstep(Limit - 0.10, Limit + 0.02, Ready) * (1.0 - Edge * 0.6);
float Pool = Wet * step(0.9, Up.z) * smoothstep(0.56, 0.72, Far.r * 0.75 + (1.0 - Near.r) * 0.25);
float Height = World.z * 0.01;
Height = Height < -0.05 ? Height + 2.5 : Height;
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


def lamp_material():
    material = fresh_material("M_DrydockLamp")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -600, 0, parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1))
    glow = expression(material, unreal.MaterialExpressionScalarParameter, -600, 250, parameter_name="Brightness", default_value=12.0)
    product = expression(material, unreal.MaterialExpressionMultiply, -300, 0)
    connect(tint, "", product, "A")
    connect(glow, "", product, "B")
    lib.connect_material_property(product, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_NANITE)
    lib.recompile_material(material)
    eal.save_loaded_asset(material)
    return material


def instance(slot, parent, vectors, scalars, textures):
    path = f"{FOLDER}/MI_Drydock_{slot}"
    result = unreal.load_asset(path) if eal.does_asset_exist(path) else assets.create_asset(
        f"MI_Drydock_{slot}", FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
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
    for kind in ("Concrete", "Steel", "Wood"):
        textures[kind] = {
            "Mask": import_texture(f"T_Drydock_{kind}_Mask", unreal.TextureCompressionSettings.TC_MASKS, False),
            "Normal": import_texture(f"T_Drydock_{kind}_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, True)}
    surface, lamp = surface_material(**{k.lower(): v for k, v in textures["Steel"].items()}), lamp_material()
    result = {}
    for slot, (tint, metallic, roughness, texture, glow) in LAYOUT["surfaces"].items():
        if glow:
            result[slot] = instance(slot, lamp, {"Color": tint}, {"Brightness": float(glow)}, {})
        else:
            wear, wet, streaks, vary, contrast = FINISH.get(slot, PAINTED)
            worn = [c * 0.4 for c in tint] if texture != "Steel" else (0.10, 0.045, 0.02)
            edge = [min(1.0, c * 1.45) for c in tint] if texture != "Steel" else (0.28, 0.27, 0.26)
            result[slot] = instance(slot, surface, {"Color": tint, "WornColor": worn, "EdgeColor": edge},
                                    {"Metallic": metallic, "Roughness": roughness, "Wear": wear, "Wet": wet, "Streaking": streaks, "Vary": vary,
                                     "Contrast": contrast, "Tile": 0.5 if texture == "Wood" else 0.25},
                                    {**textures[texture], "Streaks": textures["Concrete"]["Mask"]})
    return result


# ---------------------------------------------------------------- The map
def build_meshes(materials):
    import_meshes("Drydock.glb", True)
    import_meshes("Drydock_Collision.glb", False)
    found = find_meshes()
    meshes = {}
    for name in LAYOUT["size"]:
        mesh = found.get(f"SM_Drydock_{name}")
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
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Drydock_{name}_Collision"])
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


def build_map(meshes):
    for i, p in enumerate(LAYOUT["places"]):
        name = p["module"]
        actor = spawn(unreal.StaticMeshActor, p["at"], f"{name}_{i}", f"Geometry/{name}", unreal.Rotator(roll=0, pitch=0, yaw=-p["yaw"]))
        component = actor.static_mesh_component
        component.set_static_mesh(meshes[name])
        if name not in LAYOUT["collision"] and name not in LAYOUT["props"]:
            component.set_collision_profile_name("NoCollision")  # Just turning collision off is lost when the map loads.
        if p["lift"]:
            component.set_default_custom_primitive_data_float(0, p["lift"])
        if p["paint"]:
            for index, slot in enumerate(meshes[name].get_editor_property("static_materials")):
                if str(slot.get_editor_property("material_slot_name")) == "SteelTeal":
                    component.set_material(index, unreal.load_asset(f"{PROPS}/MI_Prop_{p['paint']}"))

    for s in LAYOUT["starts"]:
        x, y, z = s["at"]
        start = spawn(unreal.PlayerStart, (x, y, z + 1), f"PlayerStart_Slot{s['slot']}", "Gameplay", unreal.Rotator(roll=0, pitch=0, yaw=-s["yaw"]))
        start.set_editor_property("player_start_tag", f"Slot{s['slot']}")

    candelas = unreal.LightUnits.CANDELAS
    for i, l in enumerate(LAYOUT["lights"]):
        if l["kind"] == "spot":
            light(spawn(unreal.SpotLight, l["at"], f"Lamp_{i}", "Lighting", unreal.Rotator(roll=0, pitch=-90, yaw=0)), unreal.SpotLightComponent,
                  intensity_units=candelas, intensity=260.0, light_color=unreal.Color(r=255, g=196, b=130), attenuation_radius=1900.0,
                  outer_cone_angle=58.0, inner_cone_angle=20.0, source_radius=35.0, volumetric_scattering_intensity=0.6)
        elif l["kind"] == "strip":
            light(spawn(unreal.RectLight, l["at"], f"Strip_{i}", "Lighting", unreal.Rotator(roll=0, pitch=-90, yaw=90)), unreal.RectLightComponent,
                  intensity_units=candelas, intensity=22.0, light_color=unreal.Color(r=196, g=226, b=255), attenuation_radius=1300.0,
                  source_width=180.0, source_height=25.0)
        else:
            light(spawn(unreal.PointLight, l["at"], f"WorkLight_{i}", "Lighting"), unreal.PointLightComponent,
                  intensity_units=candelas, intensity=9.0, light_color=unreal.Color(r=255, g=184, b=116), attenuation_radius=1100.0, source_radius=8.0)

    # Late sun through the open skylights, with enough haze to show the shafts.
    sun = spawn(unreal.DirectionalLight, (0, 0, 25), "Sun", "Lighting", unreal.Vector(0.42, 0.50, -0.85).rotator())
    light(sun, unreal.DirectionalLightComponent, atmosphere_sun_light=True, intensity=11.0, light_color=unreal.Color(r=255, g=232, b=204),
          volumetric_scattering_intensity=1.6)
    light(spawn(unreal.SkyLight, (0, 0, 25), "Sky", "Lighting"), unreal.SkyLightComponent, real_time_capture=True, intensity=3.2)
    spawn(unreal.SkyAtmosphere, (0, 0, 0), "Atmosphere", "Lighting")
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), "Haze", "Lighting").get_component_by_class(unreal.ExponentialHeightFogComponent)
    for key, value in (("fog_density", 0.012), ("enable_volumetric_fog", True), ("volumetric_fog_distance", 12000.0),
                       ("volumetric_fog_scattering_distribution", 0.45)):
        fog.set_editor_property(key, value)

    # Exposure held in a narrow range, so an opponent in shadow is as visible from the sun as from the shade.
    volume = spawn(unreal.PostProcessVolume, (0, 0, 8), "Look", "Lighting")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for key, value in (("auto_exposure_min_brightness", 0.0), ("auto_exposure_max_brightness", 1.0), ("auto_exposure_bias", 0.7),
                       ("local_exposure_shadow_contrast_scale", 0.65), ("local_exposure_highlight_contrast_scale", 0.75),
                       ("motion_blur_amount", 0.0), ("vignette_intensity", 0.2), ("bloom_intensity", 0.5)):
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
RESULT = f"Drydock map built: {MAP_PATH}, {len(LAYOUT['places'])} pieces from {len(MESHES)} meshes"
unreal.log(RESULT)
RESULT
