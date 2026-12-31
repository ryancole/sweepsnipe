"""Import the Farfield art and build its map (/Game/Maps/Farfield) in the Unreal Editor.

Run inside the editor (Python), after scripts/blender/create_farfield.py has written etc/art/farfield. Re-running rebuilds
everything; run place_pickups.py and place_respawn_points.py after it. No logic is placed in the map: it holds geometry, lights and two
player starts tagged Slot0 and Slot1, and its World Settings select ASweepSnipeDuelGameMode.

Its props come from create_props.py, which has to run first, and so do the materials of rock and of what's built (M_Prop, M_PropRock).

- /Game/SweepSnipe/Maps/Farfield/SM_Farfield_*: the modules (Nanite). Each collides with its plain *_Collision version, for
  players and shots alike. The ground is one hidden mesh for that (Solid), and drawn in pieces. A *_Collision
  mesh alone won't do there: navigation overlooks it, and bots find no way across. Leaves and grass stop neither.
- M_FarfieldGround: turf, track and the floor under heather from the painted top-down texture, and bare rock wherever it's steep.
- M_FarfieldLeaf: two-sided needles, grass and heather, lit through by the sun.
- Grass, heather and pebbles are clumps, placed as instances: Farfield_Plants.json says where.

The layout comes from Farfield.json. Blender's +Y is Unreal's -Y.
"""

import json
import os

import unreal

MAP_PATH = "/Game/Maps/Farfield"
FOLDER = "/Game/SweepSnipe/Maps/Farfield"
SOURCE = os.path.normpath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "..", "..", "etc", "art", "farfield"))
PROPS = "/Game/SweepSnipe/Props"
DRYDOCK, SPILLWAY = "/Game/SweepSnipe/Maps/Drydock", "/Game/SweepSnipe/Maps/Spillway"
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
with open(os.path.join(SOURCE, "Farfield_Plants.json")) as plants_file:
    PLANTS = json.load(plants_file)

# Surface: how much of it is worn, wetness, streaks running down it, how much its pieces differ, contrast of its texture.
FINISH = {"Concrete": (0.45, 0.35, 0.5, 0.08, 0.45), "ConcreteDark": (0.45, 0.5, 0.5, 0.08, 0.45), "Board": (0.35, 0.0, 0.85, 0.09, 0.45),
          "PanelWhite": (0.93, 0.0, 0.6, 0.06, 0.22), "PanelGrey": (0.95, 0.0, 0.5, 0.08, 0.3), "SteelDark": (0.75, 0.0, 0.0, 0.12, 0.4),
          "SteelBare": (0.35, 0.0, 0.0, 0.15, 0.4), "Black": (0.0, 0.0, 0.0, 0.0, 0.2), "Marking": (0.8, 0.0, 0.3, 0.0, 0.3), "Bark": (0.3, 0.0, 0.0, 0.2, 0.8)}
PAINTED = (0.97, 0.0, 0.3, 0.06, 0.3)
LICHEN = (0.20, 0.185, 0.10)
RUST = (0.10, 0.045, 0.02)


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


def ground_material(textures, rock, paint):
    material = fresh_material("M_FarfieldGround")
    material.set_editor_property("tangent_space_normal", False)
    # The paint covers a square around the centre. Its bottom row is Blender's -Y, Unreal's +Y, as is the image's last row.
    inputs = {"World": (expression(material, unreal.MaterialExpressionWorldPosition, -1700, 1500), ""),
              "N": (expression(material, unreal.MaterialExpressionVertexNormalWS, -700, 1500), ""),
              "Paints": (expression(material, unreal.MaterialExpressionVertexColor, -700, 1300), ""),
              "Painted": texture_object(material, "Painted", paint, MASKS, 1800)}
    for i, (name, maps) in enumerate((("Turf", textures["Turf"]), ("Dirt", textures["Dirt"]), ("Rock", rock))):
        inputs[name] = texture_object(material, name, maps["Mask"], MASKS, 600 * i)
        inputs[name + "Bump"] = texture_object(material, name + "Bump", maps["Normal"], NORMAL, 600 * i + 300)
    facts = f"""
float3 P = World * 0.01;
float2 Across = P.xy, Turned = float2(P.x * 0.8 - P.y * 0.6, P.x * 0.6 + P.y * 0.8);
float Inside = 1.0 - smoothstep({LAYOUT['splat_half'] - 24:.1f}, {LAYOUT['splat_half'] - 2:.1f}, max(abs(P.x), abs(P.y)));  // Past the paint, noise takes over.
float3 Paint = Texture2DSampleLevel(Painted, PaintedSampler, saturate(P.xy / {2 * LAYOUT['splat_half']:.1f} + 0.5), 0).rgb;
""" + """
float3 G = Texture2DSample(Turf, TurfSampler, Across * 0.36).rgb;
float3 GMid = Texture2DSample(Turf, TurfSampler, Turned * 0.071).rgb;
float3 GFar = Texture2DSample(Dirt, DirtSampler, Across * 0.019).rgb;
float3 D = Texture2DSample(Dirt, DirtSampler, Turned * 0.34).rgb;
float3 W = pow(abs(N), 5.0);
W /= W.x + W.y + W.z;
float2 Ux = float2(P.y, -P.z), Uy = float2(P.x, -P.z);
float3 S = Texture2DSample(Rock, RockSampler, Ux * 0.27).rgb * W.x + Texture2DSample(Rock, RockSampler, Uy * 0.27).rgb * W.y + Texture2DSample(Rock, RockSampler, Across * 0.27).rgb * W.z;
float3 SFar = Texture2DSample(Rock, RockSampler, Ux * 0.017).rgb * W.x + Texture2DSample(Rock, RockSampler, Uy * 0.017).rgb * W.y + Texture2DSample(Rock, RockSampler, Across * 0.017).rgb * W.z;
float3 SMid = Texture2DSample(Rock, RockSampler, Ux * 0.058 + 0.3).rgb * W.x + Texture2DSample(Rock, RockSampler, Uy * 0.058 + 0.3).rgb * W.y + Texture2DSample(Rock, RockSampler, Turned * 0.058).rgb * W.z;
float High = smoothstep(35.0, 130.0, P.z);
float Bare = 1.0 - smoothstep(0.64, 0.80, N.z - High * 0.13 - (1.0 - Inside) * 0.10 + (GMid.r - 0.5) * 0.16 + (SFar.r - 0.58) * 0.9 + (SMid.r - 0.58) * 0.9 - Paints.r * 0.10);
float Scree = (1.0 - Bare) * smoothstep(0.44, 0.66, 1.0 - N.z + High * 0.34 + (SFar.r - 0.58) * 1.4 + (SMid.r - 0.58) * 1.2) * (1.0 - Inside);
float Track = smoothstep(0.32, 0.56, Paint.r + (D.r - 0.5) * 0.35 - (G.r - 0.4) * 0.45) * (1.0 - Bare) * Inside;
float Heath = smoothstep(0.25, 0.8, lerp(smoothstep(0.5, 0.7, GFar.r) * 0.7, Paint.g, Inside) + (G.r - 0.5) * 0.7) * (1.0 - Track);
"""
    return finish(material, (
        ("MP_BASE_COLOR", facts + """
float3 Grass = lerp(float3(0.125, 0.094, 0.036), float3(0.30, 0.205, 0.078), saturate(GMid.r * 1.0 + GFar.r * 0.9 - 0.40)) * lerp(0.22, 1.75, G.r);
Grass = lerp(Grass, float3(0.062, 0.072, 0.024) * lerp(0.4, 1.7, G.r), smoothstep(0.52, 0.7, GFar.b + (GMid.r - 0.5) * 0.4) * 0.35);  // Greener hollows.
float3 Floor = float3(0.078, 0.052, 0.040) * lerp(0.45, 1.6, G.r);
Grass = lerp(Grass, lerp(float3(0.115, 0.058, 0.080) * lerp(0.4, 1.6, G.r), Floor, Inside), Heath * 0.8);
float3 Earth = lerp(float3(0.150, 0.112, 0.076), float3(0.19, 0.175, 0.16), D.g) * lerp(0.5, 1.5, D.r) * lerp(0.8, 1.2, GMid.r);
float3 Cliff = lerp(float3(0.034, 0.035, 0.040), float3(0.160, 0.148, 0.138), saturate(0.20 + (S.r - 0.58) * 0.8 + (SMid.r - 0.58) * 2.6 + (SFar.r - 0.58) * 3.2 + (Paints.r - Paints.b) * 0.45));
Cliff = lerp(Cliff, float3(0.20, 0.18, 0.10), S.g * 0.4 * smoothstep(0.4, 0.6, SFar.r)) * lerp(1.0, 1.12, High) * lerp(1.0, 0.45, Paints.b);
float3 Loose = float3(0.090, 0.082, 0.074) * lerp(0.5, 1.5, D.r) * clamp(1.0 + (SMid.r - 0.58) * 3.0 + (SFar.r - 0.58) * 3.0 + Paints.r * 0.4, 0.45, 1.7) * lerp(1.0, 0.55, Paints.b);
return lerp(lerp(lerp(Grass, Loose, Scree), Earth, Track), Cliff, Bare) * lerp(1.0, Paint.b, 0.8 * Inside);""", FLOAT3),
        ("MP_ROUGHNESS", facts + "return lerp(lerp(0.96, 0.86, Track), 0.70 + S.b * 0.2, Bare);", FLOAT1),
        ("MP_NORMAL", facts + """
float2 T = UnpackNormalMap(Texture2DSample(TurfBump, TurfBumpSampler, Across * 0.36)).xy;
float2 E = UnpackNormalMap(Texture2DSample(DirtBump, DirtBumpSampler, Turned * 0.34)).xy;
E = float2(E.x * 0.8 + E.y * 0.6, -E.x * 0.6 + E.y * 0.8);
float2 Flat = lerp(T, E, max(Track, Scree));
float2 Bx = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Ux * 0.27)).xy + 1.3 * UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Ux * 0.045)).xy;
float2 By = UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uy * 0.27)).xy + 1.3 * UnpackNormalMap(Texture2DSample(RockBump, RockBumpSampler, Uy * 0.045)).xy;
float3 Stony = float3(0.0, Bx.x, -Bx.y) * W.x + float3(By.x, 0.0, -By.y) * W.y;
return normalize(N + lerp(float3(Flat, 0.0) * 1.6, Stony * 1.4, Bare));""", FLOAT3)), inputs)


def leaf_material():
    material = fresh_material("M_FarfieldLeaf")
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    material.set_editor_property("two_sided", True)
    tint = expression(material, unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.3, 0.05, 1))
    inputs = {"P": (expression(material, unreal.MaterialExpressionWorldPosition, -1000, 0), ""), "Color": (tint, ""),
              "Paint": (expression(material, unreal.MaterialExpressionVertexColor, -1000, 300), ""),
              "Side": (expression(material, unreal.MaterialExpressionTwoSidedSign, -1000, 600), "")}
    vary = "float V = saturate(0.5 + 0.2 * (sin(P.x * 0.0071 + P.y * 0.0043) + sin(P.y * 0.0031 - P.x * 0.0052)) + (Paint.g - 0.5) * 0.8);\n"
    return finish(material, (
        ("MP_BASE_COLOR", vary + "return Color.rgb * lerp(float3(0.52, 0.66, 0.70), float3(1.35, 1.15, 1.0), V);", FLOAT3),
        ("MP_SUBSURFACE_COLOR", vary + "return Color.rgb * lerp(0.35, 0.75, V);", FLOAT3),
        ("MP_ROUGHNESS", "return 0.85;", FLOAT1),
        ("MP_NORMAL", "return float3(0.0, 0.0, Side);", FLOAT3)), inputs)  # The meshes' own normals, whichever side is seen.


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
    masks, normals = unreal.TextureCompressionSettings.TC_MASKS, unreal.TextureCompressionSettings.TC_NORMALMAP
    textures = {kind: {"Mask": import_texture(f"T_Farfield_{kind}_Mask", masks, False), "Normal": import_texture(f"T_Farfield_{kind}_Normal", normals, True)}
                for kind in ("Stone", "Turf", "Dirt")}
    paint = import_texture("T_Farfield_Paint", masks, False)
    for kind, home in (("Concrete", DRYDOCK), ("Steel", DRYDOCK), ("Wood", DRYDOCK), ("Board", SPILLWAY)):
        textures[kind] = {use: unreal.load_asset(f"{home}/T_{home.split('/')[-1]}_{kind}_{use}") for use in ("Mask", "Normal")}
    basalt = {use: unreal.load_asset(f"{PROPS}/T_Prop_Basalt_{use}") for use in ("Mask", "Normal")}
    surface, lamp, leaf = (unreal.load_asset(f"{PROPS}/M_Prop"), unreal.load_asset(f"{PROPS}/M_PropLamp"), leaf_material())
    result = {"Ground": ground_material(textures, basalt, paint), "Basalt": unreal.load_asset(f"{PROPS}/MI_Prop_Basalt"),
              "Pebble": instance("Pebble", unreal.load_asset(f"{PROPS}/M_PropRock"), {"Dark": (0.07, 0.066, 0.062), "Light": (0.27, 0.255, 0.235)}, {"Rust": 1.0}, basalt)}
    for slot, (tint, metallic, roughness, texture, glow) in LAYOUT["surfaces"].items():
        if slot in result:
            continue
        if texture == "Leaf":
            result[slot] = instance(slot, leaf, {"Color": tint}, {}, {})
            continue
        if glow:
            result[slot] = instance(slot, lamp, {"Color": tint}, {"Brightness": float(glow)}, {})
            continue
        wear, wet, streaks, vary, contrast = FINISH.get(slot, PAINTED)
        steel = texture == "Steel"
        result[slot] = instance(slot, surface, {"Color": tint, "WornColor": RUST if steel else LICHEN, "EdgeColor": (0.28, 0.27, 0.26) if steel else [min(1.0, c * 1.4) for c in tint]},
                                {"Metallic": metallic, "Roughness": roughness, "Wear": wear, "Wet": wet, "Streaking": streaks, "Vary": vary, "Contrast": contrast,
                                 "Tile": 0.5 if texture == "Wood" else 0.25}, {**textures[texture], "Streaks": textures["Concrete"]["Mask"]})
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
        leafy, land = name.endswith("Needles") or name in PLANTS, name.startswith(("Ground", "Far", "Cliff", "Columns", "Scarp", "Station", "Gallery", "Bridge", "GreatDish"))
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
            mesh.set_editor_property("complex_collision_mesh", found[f"SM_Farfield_{name}_Collision"])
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
        if name not in LAYOUT["collision"] and name not in LAYOUT["props"]:
            component.set_collision_profile_name("NoCollision")  # Just turning collision off is lost when the map loads.

    ground = spawn(unreal.StaticMeshActor, (0, 0, 0), "Solid", "Geometry/Ground").static_mesh_component  # What one walks on. The pieces only show it.
    ground.set_static_mesh(meshes["Solid"])
    ground.set_visibility(False)
    for key in ("cast_shadow", "visible_in_ray_tracing", "affect_distance_field_lighting"):
        ground.set_editor_property(key, False)
    for name, rows in PLANTS.items():
        scatter(name, meshes[name], rows)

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
